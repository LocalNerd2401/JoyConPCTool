// Joy-Con 2 / Pro Controller 2 over Bluetooth LE.
//
// The controller must be in pairing mode (hold SYNC) and must NOT be paired in the system's Bluetooth
// settings: that makes it hang up. Nintendo's pairing step (command 0x15) is skipped on purpose. It isn't
// needed for input, and it would write this PC into the controller's memory next to its Switch 2.
//
// Protocol references:
//   ndeadly/switch2_controller_research (bluetooth_interface, commands, memory_layout)
//   TheFrano/joycon2cpp (setup commands)
//   SDL SDL_hidapi_switch2.c (rumble, motion timing)
#include "JoyCon2Device.h"

#include "JoyConCore/Log.h"

#include "GamepadMotion.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <stdexcept>

namespace JoyConCore
{
	namespace
	{
		constexpr auto ReplyTimeout = std::chrono::milliseconds(400);
		constexpr auto RumbleResendInterval = std::chrono::milliseconds(12); // one packet is only a short pulse
		constexpr auto InputSilenceTimeout = std::chrono::seconds(3);
	}

	JoyCon2Device::JoyCon2Device(uint64_t InAddress, EControllerType InType, uint8_t InPlayerLights)
		: Address(InAddress)
		, Id(MakeId(InAddress))
		, Type(InType)
		, Motion(std::make_unique<GamepadMotion>())
	{
		State.Type = Type;
		PendingLights = InPlayerLights;
		bLightsDirty = true; // sent as soon as it's running
	}

	JoyCon2Device::~JoyCon2Device()
	{
		Stop();
	}

	std::string JoyCon2Device::MakeId(uint64_t Address)
	{
		char Text[24];
		std::snprintf(Text, sizeof(Text), "BLE:%012llX", static_cast<unsigned long long>(Address));
		return Text;
	}

	std::string JoyCon2Device::LogName() const
	{
		return std::string(ToString(Type)) + " " + Id.substr(Id.size() - 4);
	}

	void JoyCon2Device::Start()
	{
		Thread = std::thread([this] { Run(); });
	}

	void JoyCon2Device::Stop()
	{
		bStopRequested = true;
		if (Thread.joinable() && Thread.get_id() != std::this_thread::get_id())
		{
			Thread.join();
		}
	}

	// ------------------------------------------------------------------------------------------
	// Public thread-safe accessors / requests
	// ------------------------------------------------------------------------------------------

	EDeviceStatus JoyCon2Device::GetStatus() const
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		return Status;
	}

	std::string JoyCon2Device::GetStatusDetail() const
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		return StatusDetail;
	}

	JoyState JoyCon2Device::GetState() const
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		return State;
	}

	void JoyCon2Device::SetRumble(const RumbleParams& Params)
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		PendingRumble = Params;
		bRumbleDirty = true;
	}

	void JoyCon2Device::SetPlayerLights(uint8_t Mask)
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		PendingLights = Mask & 0x0F;
		bLightsDirty = true;
	}

	void JoyCon2Device::ResetMotion()
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		bResetMotionRequested = true;
	}

	void JoyCon2Device::SetAutoCalibration(bool bEnabled)
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		bAutoCalibration = bEnabled;
		bAutoCalibrationDirty = true;
	}

	void JoyCon2Device::SetStatus(EDeviceStatus NewStatus, const std::string& Detail)
	{
		LogEvent(LogName() + ": " + ToString(NewStatus) + (Detail.empty() ? "" : " - " + Detail));
		std::lock_guard<std::mutex> Lock(Mutex);
		Status = NewStatus;
		StatusDetail = Detail;
		State.bConnected = (NewStatus == EDeviceStatus::Running);
	}

	// ------------------------------------------------------------------------------------------
	// I/O thread
	// ------------------------------------------------------------------------------------------

	void JoyCon2Device::Run()
	{
		try
		{
			SetStatus(EDeviceStatus::Connecting, "Opening Bluetooth connection");
			Link = std::make_unique<JoyCon2Link>(bStopRequested);
			Link->Connect(Address);
			Configure();
			SetStatus(EDeviceStatus::Running, "");
			Stream();
		}
		catch (const std::exception& Error)
		{
			SetStatus(GetStatus() == EDeviceStatus::Running ? EDeviceStatus::Disconnected : EDeviceStatus::Failed, Error.what());
		}
		Link.reset();
	}

	void JoyCon2Device::Configure()
	{
		SetStatus(EDeviceStatus::Connecting, "Setting up the controller");

		Link->EnableReplies();

		// Colors and stick calibration. If a read fails we keep the defaults, the controller still works.
		std::vector<uint8_t> Block;
		if (ReadFlash(0x13000, 0x40, Block))
		{
			const ControllerColors Colors = JoyCon2Protocol::ParseColors(Block.data());
			std::lock_guard<std::mutex> Lock(Mutex);
			State.Colors = Colors;
		}

		// A single Joy-Con 2 keeps its one stick in the first slot, also the right one.
		JoyCon2Protocol::StickCalibration& FirstStick = Type == EControllerType::JoyCon2Right ? RightCal : LeftCal;
		if (ReadFlash(0x13080, 0x40, Block))
		{
			JoyCon2Protocol::ParseStickCalibration(Block.data() + 0x28, FirstStick);
		}
		if (Type == EControllerType::ProController2 && ReadFlash(0x130C0, 0x40, Block))
		{
			JoyCon2Protocol::ParseStickCalibration(Block.data() + 0x28, RightCal);
		}
		if (ReadFlash(0x1FC040, 0x40, Block)) // the player's own calibration wins
		{
			if (Block[0] == 0xB2 && Block[1] == 0xA1)
			{
				JoyCon2Protocol::ParseStickCalibration(Block.data() + 2, FirstStick);
			}
			if (Type == EControllerType::ProController2 && Block[0x20] == 0xB2 && Block[0x21] == 0xA1)
			{
				JoyCon2Protocol::ParseStickCalibration(Block.data() + 0x22, RightCal);
			}
		}

		// Vibration setup, then switch every feature on (0xFF: without it the mouse sensor stays off).
		SendCommand(0x0A, 0x08, { 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x35, 0x00, 0x46, 0, 0, 0, 0, 0, 0, 0, 0 });
		SendCommand(0x0C, 0x02, { 0xFF, 0, 0, 0 });
		SendCommand(0x0C, 0x04, { 0xFF, 0, 0, 0 });
		SendCommand(0x0A, 0x02, { 0x03, 0, 0, 0 }); // the "connected" double click, like on the console

		Link->EnableInput();
	}

	void JoyCon2Device::Stream()
	{
		auto LastPacket = Clock::now();
		std::deque<JoyCon2Link::Report> Reports;

		while (!bStopRequested)
		{
			const bool bConnected = Link->WaitReports(std::chrono::milliseconds(4), Reports);
			for (const JoyCon2Link::Report& Report : Reports)
			{
				LogGap(LogName(), Report.Arrival - LastPacket);
				HandleReport(Report.Bytes, Report.Arrival);
				LastPacket = Report.Arrival;
			}
			if (!bConnected)
			{
				SetStatus(EDeviceStatus::Disconnected, "Controller turned off or out of range");
				return;
			}
			if (Clock::now() - LastPacket > InputSilenceTimeout)
			{
				SetStatus(EDeviceStatus::Disconnected, "No input for 3 seconds");
				return;
			}
			ApplyPendingRequests();
		}

		// Leave the controller quiet. Closing the link drops unsent packets, so wait for this one briefly.
		const auto Deadline = Clock::now() + std::chrono::milliseconds(200);
		auto WaitForWrite = [&]
		{
			while (Link->IsRumbleBusy() && Clock::now() < Deadline)
			{
				std::this_thread::sleep_for(std::chrono::milliseconds(2));
			}
		};
		WaitForWrite();
		SendRumbleReport(RumbleParams{});
		WaitForWrite();
		SetStatus(EDeviceStatus::Disconnected, "Stopped");
	}

	bool JoyCon2Device::SendCommand(uint8_t Command, uint8_t Subcommand, const std::vector<uint8_t>& Data, std::vector<uint8_t>* OutReply)
	{
		// Header: command, 0x91 = request, 0x01 = Bluetooth, subcommand, 0, data length, 0, 0
		std::vector<uint8_t> Packet = { Command, 0x91, 0x01, Subcommand, 0x00, static_cast<uint8_t>(Data.size()), 0x00, 0x00 };
		Packet.insert(Packet.end(), Data.begin(), Data.end());

		Link->SendCommand(Packet);

		const auto Deadline = Clock::now() + ReplyTimeout;
		std::vector<uint8_t> Reply;
		while (!bStopRequested && Link->WaitReply(Deadline, Reply))
		{
			if (Reply.size() >= 8 && Reply[0] == Command && Reply[1] == 0x01 && Reply[3] == Subcommand)
			{
				if (OutReply)
				{
					*OutReply = std::move(Reply);
				}
				return true;
			}
		}
		LogEvent(LogName() + ": no answer to command " + std::to_string(Command) + "/" + std::to_string(Subcommand));
		return false;
	}

	bool JoyCon2Device::ReadFlash(uint32_t FlashAddress, uint8_t Size, std::vector<uint8_t>& Out)
	{
		const std::vector<uint8_t> Request = {
			Size, 0x7E, 0x00, 0x00,
			static_cast<uint8_t>(FlashAddress), static_cast<uint8_t>(FlashAddress >> 8),
			static_cast<uint8_t>(FlashAddress >> 16), static_cast<uint8_t>(FlashAddress >> 24)
		};
		for (int Attempt = 0; Attempt < 2; ++Attempt)
		{
			// Reply: header (8), length + padding (4), the address again (4), data.
			std::vector<uint8_t> Reply;
			if (SendCommand(0x02, 0x04, Request, &Reply) && Reply.size() >= 16u + Size
				&& std::equal(Request.begin() + 4, Request.end(), Reply.begin() + 12))
			{
				Out.assign(Reply.begin() + 16, Reply.begin() + 16 + Size);
				return true;
			}
		}
		return false;
	}

	float JoyCon2Device::MotionDeltaSeconds(uint32_t Timestamp, Clock::time_point Arrival)
	{
		if (!bHaveMotionTime)
		{
			bHaveMotionTime = true;
			FirstTimestamp = LastTimestamp = Timestamp;
			FirstArrival = LastArrival = Arrival;
			return 0.f;
		}

		const uint32_t Ticks = Timestamp - LastTimestamp; // unsigned, so wrap-around is fine
		const double ArrivalDelta = std::chrono::duration<double>(Arrival - LastArrival).count();
		LastTimestamp = Timestamp;
		LastArrival = Arrival;

		// The controller's own clock is smoother than Bluetooth arrival times. It normally counts microseconds,
		// but some controllers use another unit, and SDL found those also have a different gyro scale.
		// So measure it once against the PC's clock.
		const double Elapsed = std::chrono::duration<double>(Arrival - FirstArrival).count();
		if (SecondsPerTick == 0.0 && Elapsed > 1.0 && Timestamp != FirstTimestamp)
		{
			SecondsPerTick = Elapsed / static_cast<double>(Timestamp - FirstTimestamp);
			if (std::abs(SecondsPerTick - 1e-6) < 1e-7)
			{
				SecondsPerTick = 1e-6;
			}
			else
			{
				GyroFullScaleDps = 2292.f;
			}
		}

		const double Delta = SecondsPerTick > 0.0 ? Ticks * SecondsPerTick : ArrivalDelta;
		return static_cast<float>(std::clamp(Delta, 0.0, 0.1));
	}

	void JoyCon2Device::HandleReport(const std::vector<uint8_t>& Bytes, Clock::time_point Arrival)
	{
		JoyCon2Protocol::InputReport Report;
		if (!JoyCon2Protocol::ParseInputReport(Bytes.data(), Bytes.size(), Type, Report))
		{
			return;
		}

		// --- Sticks ---
		StickState LeftStick;
		StickState RightStick;
		if (HasLeftStick(Type))
		{
			LeftStick = { LeftCal.X.Normalize(Report.LeftX), LeftCal.Y.Normalize(Report.LeftY), Report.LeftX, Report.LeftY };
		}
		if (HasRightStick(Type))
		{
			RightStick = { RightCal.X.Normalize(Report.RightX), RightCal.Y.Normalize(Report.RightY), Report.RightX, Report.RightY };
		}

		// --- Mouse: the 16-bit position wraps, so add up signed differences ---
		int16_t MouseDx = 0;
		int16_t MouseDy = 0;
		if (bHaveMouse)
		{
			MouseDx = static_cast<int16_t>(static_cast<uint16_t>(Report.MouseX - LastMouseX));
			MouseDy = static_cast<int16_t>(static_cast<uint16_t>(Report.MouseY - LastMouseY));
		}
		bHaveMouse = true;
		LastMouseX = Report.MouseX;
		LastMouseY = Report.MouseY;

		// --- Motion ---
		Vec3 RawGyro;
		if (Report.bHasMotion)
		{
			const float DeltaSeconds = MotionDeltaSeconds(Report.MotionTimestamp, Arrival);
			RawGyro = { Report.Gyro.X * GyroFullScaleDps, Report.Gyro.Y * GyroFullScaleDps, Report.Gyro.Z * GyroFullScaleDps };
			if (DeltaSeconds > 0.f)
			{
				Motion->ProcessMotion(RawGyro.X, RawGyro.Y, RawGyro.Z,
					Report.AccelG.X, Report.AccelG.Y, Report.AccelG.Z, DeltaSeconds);
			}
		}
		Vec3 Gyro, Gravity, Linear;
		Quat Orientation;
		Motion->GetCalibratedGyro(Gyro.X, Gyro.Y, Gyro.Z);
		Motion->GetGravity(Gravity.X, Gravity.Y, Gravity.Z);
		Motion->GetProcessedAcceleration(Linear.X, Linear.Y, Linear.Z);
		Motion->GetOrientation(Orientation.W, Orientation.X, Orientation.Y, Orientation.Z);
		const float Confidence = Motion->GetAutoCalibrationConfidence();
		const bool bSteady = Motion->GetAutoCalibrationIsSteady();

		std::lock_guard<std::mutex> Lock(Mutex);
		State.ButtonsDown = Report.ButtonsDown;
		State.LeftStick = LeftStick;
		State.RightStick = RightStick;
		State.MouseX += MouseDx;
		State.MouseY += MouseDy;
		State.RawGyroDps = RawGyro;
		State.GyroDps = Gyro;
		State.AccelG = Report.AccelG;
		State.Gravity = Gravity;
		State.LinearAccelG = Linear;
		State.Orientation = Orientation;
		State.CalibrationConfidence = Confidence;
		State.bSteady = bSteady;
		State.BatteryLevel = JoyCon2Protocol::BatteryLevelFromMillivolts(Report.BatteryMillivolts);
		State.bCharging = Report.ChargeState > 0x20; // 0x34 while charging, 0x20 when full
		State.PacketCount += 1;
		State.ImuSampleCount += Report.bHasMotion ? 1 : 0;
	}

	void JoyCon2Device::ApplyPendingRequests()
	{
		bool bSendLights = false;
		bool bReset = false;
		bool bCalDirty = false;
		bool bAutoCal = true;
		uint8_t Lights = 0;
		{
			std::lock_guard<std::mutex> Lock(Mutex);
			if (bRumbleDirty)
			{
				CurrentRumble = PendingRumble;
				bRumbleUnsent = true;
				bRumbleDirty = false;
			}
			bSendLights = bLightsDirty;
			bLightsDirty = false;
			Lights = PendingLights;
			bReset = bResetMotionRequested;
			bResetMotionRequested = false;
			bCalDirty = bAutoCalibrationDirty;
			bAutoCalibrationDirty = false;
			bAutoCal = bAutoCalibration;
		}

		if (bReset)
		{
			Motion->Reset();
			bCalDirty = true;
		}
		if (bCalDirty)
		{
			Motion->SetCalibrationMode(bAutoCal
				? (GamepadMotionHelpers::Stillness | GamepadMotionHelpers::SensorFusion)
				: GamepadMotionHelpers::Manual);
		}

		if (bSendLights)
		{
			// Not waiting for the acknowledgement keeps input flowing.
			Link->SendCommand({ 0x09, 0x91, 0x01, 0x07, 0x00, 0x08, 0x00, 0x00, Lights, 0, 0, 0, 0, 0, 0, 0 }, false);
		}

		// Rumble: send changes right away and keep re-sending while active. Never queue up a second packet
		// behind one that hasn't left yet, or the rumble would lag behind.
		const bool bResend = !CurrentRumble.IsSilent() && Clock::now() - LastRumbleSend >= RumbleResendInterval;
		if ((bRumbleUnsent || bResend) && !Link->IsRumbleBusy())
		{
			SendRumbleReport(CurrentRumble);
			bRumbleUnsent = false;
			LastRumbleSend = Clock::now();
		}
	}

	void JoyCon2Device::SendRumbleReport(const RumbleParams& Params)
	{
		// 0x00, then a 16-byte block per motor: 0x50 + sequence number, one 5-byte sample, padding.
		std::vector<uint8_t> Packet(42, 0x00);
		Packet[1] = static_cast<uint8_t>(0x50 | RumbleSequence);
		EncodeJoyCon2Rumble(Params, Packet.data() + 2);
		if (Type == EControllerType::ProController2)
		{
			std::copy_n(Packet.begin() + 1, 6, Packet.begin() + 0x11);
		}
		RumbleSequence = static_cast<uint8_t>((RumbleSequence + 1) & 0x0F);

		Link->SendRumble(Packet);
	}
}
