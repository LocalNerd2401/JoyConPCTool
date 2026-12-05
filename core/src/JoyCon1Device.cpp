// Joy-Con 1 / Pro Controller 1 over Bluetooth HID.
//
// Protocol references:
//   dekuNukem/Nintendo_Switch_Reverse_Engineering (bluetooth_hid_notes, spi_flash_notes, imu_sensor_notes)
//   JibbSmart/JoyShockLibrary (axis convention, calibration constants)
#include "JoyCon1Device.h"

#include "JoyConCore/Log.h"

#include "GamepadMotion.hpp"
#include <hidapi.h>

#include <algorithm>
#include <cstring>

namespace JoyConCore
{
	namespace
	{
		constexpr int OutputReportSize = 49;
		constexpr float ImuSampleSeconds = 0.005f; // 3 samples per 15 ms report
		constexpr auto RumbleResendInterval = std::chrono::milliseconds(50);
		constexpr auto InputSilenceTimeout = std::chrono::seconds(3);

		int16_t ReadInt16(const uint8_t* P)
		{
			return static_cast<int16_t>(static_cast<uint16_t>(P[0]) | (static_cast<uint16_t>(P[1]) << 8));
		}
	}

	JoyCon1Device::JoyCon1Device(std::string InPath, EControllerType InType, uint8_t InPlayerLights)
		: Path(std::move(InPath))
		, Type(InType)
		, Motion(std::make_unique<GamepadMotion>())
	{
		State.Type = Type;
		PendingLights = InPlayerLights;
		bLightsDirty = false; // sent during init
	}

	JoyCon1Device::~JoyCon1Device()
	{
		Stop();
	}

	void JoyCon1Device::Start()
	{
		Thread = std::thread([this] { Run(); });
	}

	void JoyCon1Device::Stop()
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

	EDeviceStatus JoyCon1Device::GetStatus() const
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		return Status;
	}

	std::string JoyCon1Device::GetStatusDetail() const
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		return StatusDetail;
	}

	JoyState JoyCon1Device::GetState() const
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		return State;
	}

	void JoyCon1Device::SetRumble(const RumbleParams& Params)
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		PendingRumble = Params;
		bRumbleDirty = true;
	}

	void JoyCon1Device::SetPlayerLights(uint8_t Mask)
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		PendingLights = Mask & 0x0F;
		bLightsDirty = true;
	}

	void JoyCon1Device::ResetMotion()
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		bResetMotionRequested = true;
	}

	void JoyCon1Device::SetAutoCalibration(bool bEnabled)
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		bAutoCalibration = bEnabled;
		bAutoCalibrationDirty = true;
	}

	void JoyCon1Device::SetStatus(EDeviceStatus NewStatus, const std::string& Detail)
	{
		LogEvent(std::string(ToString(Type)) + ": " + ToString(NewStatus) + (Detail.empty() ? "" : " - " + Detail));
		std::lock_guard<std::mutex> Lock(Mutex);
		Status = NewStatus;
		StatusDetail = Detail;
		State.bConnected = (NewStatus == EDeviceStatus::Running);
	}

	// ------------------------------------------------------------------------------------------
	// I/O thread
	// ------------------------------------------------------------------------------------------

	void JoyCon1Device::Run()
	{
		SetStatus(EDeviceStatus::Connecting, "Opening");

		Handle = hid_open_path(Path.c_str());
		if (!Handle)
		{
			SetStatus(EDeviceStatus::Failed, "Could not open the HID device (another app may be using it)");
			return;
		}

		std::string Error;
		if (!Initialize(Error))
		{
			hid_close(Handle);
			Handle = nullptr;
			SetStatus(EDeviceStatus::Failed, Error);
			return;
		}

		SetStatus(EDeviceStatus::Running, "");

		uint8_t Buf[362];
		auto LastPacket = std::chrono::steady_clock::now();

		while (!bStopRequested)
		{
			const int Read = hid_read_timeout(Handle, Buf, sizeof(Buf), 8);
			const auto Now = std::chrono::steady_clock::now();

			if (Read < 0)
			{
				SetStatus(EDeviceStatus::Disconnected, "Read error (controller turned off or out of range)");
				break;
			}
			if (Read > 0)
			{
				LogGap(ToString(Type), Now - LastPacket);
				LastPacket = Now;
				if (Buf[0] == 0x30 && Read >= 49)
				{
					ParseFullReport(Buf);
				}
				// 0x21 subcommand replies (e.g. to LED changes) are ignored while running.
			}
			else if (Now - LastPacket > InputSilenceTimeout)
			{
				SetStatus(EDeviceStatus::Disconnected, "No input for 3 seconds");
				break;
			}

			ApplyPendingRequests();
		}

		// Leave the controller quiet.
		static const uint8_t Neutral[8] = { 0x00, 0x01, 0x40, 0x40, 0x00, 0x01, 0x40, 0x40 };
		std::memcpy(CurrentRumbleBytes, Neutral, 8);
		WriteOutputReport(0x10, 0, nullptr, 0);

		hid_close(Handle);
		Handle = nullptr;

		if (GetStatus() == EDeviceStatus::Running)
		{
			SetStatus(EDeviceStatus::Disconnected, "Stopped");
		}
	}

	bool JoyCon1Device::Initialize(std::string& OutError)
	{
		// --- Calibration from SPI flash ---
		uint8_t FactoryStick[18] = {};
		uint8_t UserStick[22] = {};
		uint8_t FactoryImu[24] = {};
		uint8_t UserImu[26] = {};

		if (!ReadSpi(0x603D, 18, FactoryStick))
		{
			OutError = "Could not read stick calibration (no reply to SPI read)";
			return false;
		}
		const bool bHaveUserStick = ReadSpi(0x8010, 22, UserStick);

		if (!ReadSpi(0x6020, 24, FactoryImu))
		{
			OutError = "Could not read IMU calibration (no reply to SPI read)";
			return false;
		}
		const bool bHaveUserImu = ReadSpi(0x8026, 26, UserImu);

		// Sticks: factory layout is left (max, center, min) then right (center, min, max).
		LeftCal = DecodeStickCalibration(FactoryStick, true);
		RightCal = DecodeStickCalibration(FactoryStick + 9, false);
		if (bHaveUserStick)
		{
			if (UserStick[0] == 0xB2 && UserStick[1] == 0xA1)
			{
				LeftCal = DecodeStickCalibration(UserStick + 2, true);
			}
			if (UserStick[11] == 0xB2 && UserStick[12] == 0xA1)
			{
				RightCal = DecodeStickCalibration(UserStick + 13, false);
			}
		}

		// IMU: accel origin [0..5], gyro origin [12..17]. User data has a 2-byte magic first.
		const uint8_t* Imu = FactoryImu;
		if (bHaveUserImu && UserImu[0] == 0xB2 && UserImu[1] == 0xA1)
		{
			Imu = UserImu + 2;
		}
		for (int Axis = 0; Axis < 3; ++Axis)
		{
			const int16_t AccelOrigin = ReadInt16(Imu + Axis * 2);
			GyroOrigin[Axis] = ReadInt16(Imu + 12 + Axis * 2);
			AccelCoeff[Axis] = 4.f / static_cast<float>(16384 - AccelOrigin);
			GyroCoeff[Axis] = 936.f / static_cast<float>(13371 - GyroOrigin[Axis]);
		}

		// --- Colors: body, buttons, left grip, right grip (cosmetic, so a failed read is fine) ---
		uint8_t Rgb[12] = {};
		if (ReadSpi(0x6050, 12, Rgb))
		{
			ControllerColors Colors;
			Colors.Body = { Rgb[0], Rgb[1], Rgb[2] };
			Colors.Buttons = { Rgb[3], Rgb[4], Rgb[5] };
			Colors.Accent = Colors.Body;
			auto GripOrBody = [&](const uint8_t* C) // FF FF FF = no grip color stored
			{
				return (C[0] & C[1] & C[2]) == 0xFF ? Colors.Body : Color3{ C[0], C[1], C[2] };
			};
			Colors.LeftGrip = GripOrBody(Rgb + 6);
			Colors.RightGrip = GripOrBody(Rgb + 9);
			Colors.bValid = std::any_of(Rgb, Rgb + 6, [](uint8_t B) { return B != 0xFF; }); // FF = never programmed
			std::lock_guard<std::mutex> Lock(Mutex);
			State.Colors = Colors;
		}

		// --- Enable features ---
		const uint8_t On = 0x01;
		if (!SendSubcommandAndWait(0x40, &On, 1, nullptr, 500))
		{
			OutError = "IMU enable was not acknowledged";
			return false;
		}
		if (!SendSubcommandAndWait(0x48, &On, 1, nullptr, 500))
		{
			OutError = "Vibration enable was not acknowledged";
			return false;
		}
		const uint8_t FullMode = 0x30;
		if (!SendSubcommandAndWait(0x03, &FullMode, 1, nullptr, 500))
		{
			OutError = "Switching to full input report mode was not acknowledged";
			return false;
		}

		uint8_t Lights;
		{
			std::lock_guard<std::mutex> Lock(Mutex);
			Lights = PendingLights;
		}
		SendSubcommandAndWait(0x30, &Lights, 1, nullptr, 300); // cosmetic, don't fail on it

		return true;
	}

	bool JoyCon1Device::WriteOutputReport(uint8_t ReportId, uint8_t SubcommandId, const uint8_t* Args, size_t ArgLen)
	{
		uint8_t Buf[OutputReportSize] = {};
		Buf[0] = ReportId;
		Buf[1] = PacketCounter;
		PacketCounter = static_cast<uint8_t>((PacketCounter + 1) & 0x0F);
		std::memcpy(Buf + 2, CurrentRumbleBytes, 8);

		if (ReportId == 0x01)
		{
			Buf[10] = SubcommandId;
			if (Args && ArgLen > 0)
			{
				std::memcpy(Buf + 11, Args, std::min(ArgLen, static_cast<size_t>(OutputReportSize - 11)));
			}
		}

		return hid_write(Handle, Buf, OutputReportSize) >= 0;
	}

	bool JoyCon1Device::SendSubcommandAndWait(uint8_t Id, const uint8_t* Args, size_t ArgLen, uint8_t* OutReply, int TimeoutMs)
	{
		constexpr int Attempts = 3;
		uint8_t Buf[362];

		for (int Attempt = 0; Attempt < Attempts; ++Attempt)
		{
			if (!WriteOutputReport(0x01, Id, Args, ArgLen))
			{
				return false;
			}

			const auto Deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(TimeoutMs);
			while (std::chrono::steady_clock::now() < Deadline)
			{
				const int Remaining = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(
					Deadline - std::chrono::steady_clock::now()).count());
				const int Read = hid_read_timeout(Handle, Buf, sizeof(Buf), std::max(Remaining, 1));
				if (Read < 0)
				{
					return false;
				}
				// Reply layout: [0]=0x21 ... [13]=ACK (bit 7 set) [14]=subcommand id [15..]=data
				if (Read >= 15 && Buf[0] == 0x21 && Buf[14] == Id)
				{
					if (OutReply)
					{
						std::memcpy(OutReply, Buf, std::min(Read, 64));
					}
					return (Buf[13] & 0x80) != 0;
				}
			}
		}
		return false;
	}

	bool JoyCon1Device::ReadSpi(uint32_t Address, uint8_t Size, uint8_t* Out)
	{
		const uint8_t Args[5] = {
			static_cast<uint8_t>(Address & 0xFF),
			static_cast<uint8_t>((Address >> 8) & 0xFF),
			static_cast<uint8_t>((Address >> 16) & 0xFF),
			static_cast<uint8_t>((Address >> 24) & 0xFF),
			Size
		};

		uint8_t Reply[64] = {};
		for (int Attempt = 0; Attempt < 3; ++Attempt)
		{
			if (!SendSubcommandAndWait(0x10, Args, sizeof(Args), Reply, 600))
			{
				continue;
			}
			// Reply echoes address at [15..18] and size at [19]; data starts at [20].
			if (std::memcmp(Reply + 15, Args, 4) == 0)
			{
				std::memcpy(Out, Reply + 20, Size);
				return true;
			}
		}
		return false;
	}

	JoyCon1Device::StickCalibration JoyCon1Device::DecodeStickCalibration(const uint8_t* D, bool bLeftLayout)
	{
		uint16_t V[6];
		V[0] = static_cast<uint16_t>(((D[1] << 8) & 0xF00) | D[0]);
		V[1] = static_cast<uint16_t>((D[2] << 4) | (D[1] >> 4));
		V[2] = static_cast<uint16_t>(((D[4] << 8) & 0xF00) | D[3]);
		V[3] = static_cast<uint16_t>((D[5] << 4) | (D[4] >> 4));
		V[4] = static_cast<uint16_t>(((D[7] << 8) & 0xF00) | D[6]);
		V[5] = static_cast<uint16_t>((D[8] << 4) | (D[7] >> 4));

		StickCalibration Cal;
		if (bLeftLayout) // above, center, below
		{
			Cal.AboveX = V[0]; Cal.AboveY = V[1];
			Cal.CenterX = V[2]; Cal.CenterY = V[3];
			Cal.BelowX = V[4]; Cal.BelowY = V[5];
		}
		else // center, below, above
		{
			Cal.CenterX = V[0]; Cal.CenterY = V[1];
			Cal.BelowX = V[2]; Cal.BelowY = V[3];
			Cal.AboveX = V[4]; Cal.AboveY = V[5];
		}

		// Guard against blank flash (0xFFF / 0) so we never divide by zero.
		auto Sane = [](uint16_t& Range) { if (Range < 200 || Range > 2047) Range = 1400; };
		Sane(Cal.AboveX); Sane(Cal.AboveY); Sane(Cal.BelowX); Sane(Cal.BelowY);
		if (Cal.CenterX < 500 || Cal.CenterX > 3600) Cal.CenterX = 2048;
		if (Cal.CenterY < 500 || Cal.CenterY > 3600) Cal.CenterY = 2048;
		return Cal;
	}

	float JoyCon1Device::NormalizeAxis(uint16_t Raw, uint16_t Center, uint16_t Above, uint16_t Below)
	{
		const float Delta = static_cast<float>(Raw) - static_cast<float>(Center);
		const float Value = Delta > 0.f ? Delta / Above : Delta / Below;
		return std::clamp(Value, -1.f, 1.f);
	}

	void JoyCon1Device::ParseFullReport(const uint8_t* Buf)
	{
		// --- Buttons ---
		const uint8_t Right = Buf[3];
		const uint8_t Shared = Buf[4];
		const uint8_t Left = Buf[5];

		uint32_t Down = 0;
		if (Right & 0x01) Down |= Buttons::Y;
		if (Right & 0x02) Down |= Buttons::X;
		if (Right & 0x04) Down |= Buttons::B;
		if (Right & 0x08) Down |= Buttons::A;
		if (Right & 0x40) Down |= Buttons::R;
		if (Right & 0x80) Down |= Buttons::ZR;
		if (Shared & 0x01) Down |= Buttons::Minus;
		if (Shared & 0x02) Down |= Buttons::Plus;
		if (Shared & 0x04) Down |= Buttons::RStick;
		if (Shared & 0x08) Down |= Buttons::LStick;
		if (Shared & 0x10) Down |= Buttons::Home;
		if (Shared & 0x20) Down |= Buttons::Capture;
		if (Left & 0x01) Down |= Buttons::DDown;
		if (Left & 0x02) Down |= Buttons::DUp;
		if (Left & 0x04) Down |= Buttons::DRight;
		if (Left & 0x08) Down |= Buttons::DLeft;
		if (Left & 0x40) Down |= Buttons::L;
		if (Left & 0x80) Down |= Buttons::ZL;

		if (Type == EControllerType::JoyCon1Right)
		{
			if (Right & 0x20) Down |= Buttons::SL;
			if (Right & 0x10) Down |= Buttons::SR;
		}
		else if (Type == EControllerType::JoyCon1Left)
		{
			if (Left & 0x20) Down |= Buttons::SL;
			if (Left & 0x10) Down |= Buttons::SR;
		}

		// --- Sticks (12-bit packed) ---
		StickState LeftStick;
		LeftStick.RawX = static_cast<uint16_t>(Buf[6] | ((Buf[7] & 0x0F) << 8));
		LeftStick.RawY = static_cast<uint16_t>((Buf[7] >> 4) | (Buf[8] << 4));
		LeftStick.X = NormalizeAxis(LeftStick.RawX, LeftCal.CenterX, LeftCal.AboveX, LeftCal.BelowX);
		LeftStick.Y = NormalizeAxis(LeftStick.RawY, LeftCal.CenterY, LeftCal.AboveY, LeftCal.BelowY);

		StickState RightStick;
		RightStick.RawX = static_cast<uint16_t>(Buf[9] | ((Buf[10] & 0x0F) << 8));
		RightStick.RawY = static_cast<uint16_t>((Buf[10] >> 4) | (Buf[11] << 4));
		RightStick.X = NormalizeAxis(RightStick.RawX, RightCal.CenterX, RightCal.AboveX, RightCal.BelowX);
		RightStick.Y = NormalizeAxis(RightStick.RawY, RightCal.CenterY, RightCal.AboveY, RightCal.BelowY);

		if (!HasLeftStick(Type)) LeftStick = {};
		if (!HasRightStick(Type)) RightStick = {};

		// --- IMU: three samples of (accel xyz, gyro xyz) starting at byte 13 ---
		Vec3 LastRawGyro;
		Vec3 LastAccel;
		for (int Sample = 0; Sample < 3; ++Sample)
		{
			const uint8_t* P = Buf + 13 + Sample * 12;

			float A[3];
			float G[3];
			for (int Axis = 0; Axis < 3; ++Axis)
			{
				A[Axis] = ReadInt16(P + Axis * 2) * AccelCoeff[Axis];
				G[Axis] = (ReadInt16(P + 6 + Axis * 2) - GyroOrigin[Axis]) * GyroCoeff[Axis];
			}

			// Sensor axes -> GamepadMotionHelpers frame (same remap as JoyShockLibrary).
			float AccelX = -A[1];
			float AccelY = A[2];
			float AccelZ = -A[0];
			float GyroX = -G[1];
			float GyroY = G[2];
			float GyroZ = G[0];

			if (Type == EControllerType::JoyCon1Left || Type == EControllerType::ProController1)
			{
				GyroZ = -GyroZ;
			}
			else if (Type == EControllerType::JoyCon1Right)
			{
				GyroX = -GyroX;
				GyroY = -GyroY;
				GyroZ = -GyroZ;
				AccelX = -AccelX;
				AccelY = -AccelY;
			}

			Motion->ProcessMotion(GyroX, GyroY, GyroZ, AccelX, AccelY, AccelZ, ImuSampleSeconds);
			LastRawGyro = { GyroX, GyroY, GyroZ };
			LastAccel = { AccelX, AccelY, AccelZ };
		}

		Vec3 Gyro, Gravity, Linear;
		Quat Orientation;
		Motion->GetCalibratedGyro(Gyro.X, Gyro.Y, Gyro.Z);
		Motion->GetGravity(Gravity.X, Gravity.Y, Gravity.Z);
		Motion->GetProcessedAcceleration(Linear.X, Linear.Y, Linear.Z);
		Motion->GetOrientation(Orientation.W, Orientation.X, Orientation.Y, Orientation.Z);
		const float Confidence = Motion->GetAutoCalibrationConfidence();
		const bool bSteady = Motion->GetAutoCalibrationIsSteady();

		// --- Battery: high nibble of byte 2 = level (bits 1-3) + charging (bit 0) ---
		const uint8_t BatteryNibble = Buf[2] >> 4;

		std::lock_guard<std::mutex> Lock(Mutex);
		State.ButtonsDown = Down;
		State.LeftStick = LeftStick;
		State.RightStick = RightStick;
		State.RawGyroDps = LastRawGyro;
		State.GyroDps = Gyro;
		State.AccelG = LastAccel;
		State.Gravity = Gravity;
		State.LinearAccelG = Linear;
		State.Orientation = Orientation;
		State.CalibrationConfidence = Confidence;
		State.bSteady = bSteady;
		State.BatteryLevel = static_cast<uint8_t>(std::min(BatteryNibble >> 1, 4));
		State.bCharging = (BatteryNibble & 0x01) != 0;
		State.PacketCount += 1;
		State.ImuSampleCount += 3;
	}

	void JoyCon1Device::ApplyPendingRequests()
	{
		RumbleParams Rumble;
		bool bSendRumble = false;
		bool bSendLights = false;
		bool bReset = false;
		bool bCalDirty = false;
		bool bAutoCal = true;
		uint8_t Lights = 0;
		{
			std::lock_guard<std::mutex> Lock(Mutex);
			Rumble = PendingRumble;
			bSendRumble = bRumbleDirty;
			bRumbleDirty = false;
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
			bCalDirty = true; // Reset() doesn't touch the mode, but re-apply to be explicit
		}
		if (bCalDirty)
		{
			Motion->SetCalibrationMode(bAutoCal
				? (GamepadMotionHelpers::Stillness | GamepadMotionHelpers::SensorFusion)
				: GamepadMotionHelpers::Manual);
		}

		if (bSendLights)
		{
			WriteOutputReport(0x01, 0x30, &Lights, 1);
		}

		// Rumble: send on change, and keep re-sending while active so it doesn't time out.
		const auto Now = std::chrono::steady_clock::now();
		if (bSendRumble)
		{
			uint8_t Block[4];
			EncodeJoyCon1Rumble(Rumble, Block);
			std::memcpy(CurrentRumbleBytes, Block, 4);
			std::memcpy(CurrentRumbleBytes + 4, Block, 4);
		}
		const bool bActive = CurrentRumbleBytes[1] != 0x01 || CurrentRumbleBytes[3] != 0x40
			|| CurrentRumbleBytes[0] != 0x00 || CurrentRumbleBytes[2] != 0x40;
		if (bSendRumble || (bActive && Now - LastRumbleSend >= RumbleResendInterval))
		{
			WriteOutputReport(0x10, 0, nullptr, 0);
			LastRumbleSend = Now;
		}
	}
}
