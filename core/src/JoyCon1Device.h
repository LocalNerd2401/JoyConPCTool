// JoyConCore - Joy-Con 1 / Pro Controller 1 backend (Bluetooth HID via hidapi).
// Private to the core library.
#pragma once

#include "JoyConCore/Device.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

struct hid_device_;
class GamepadMotion;

namespace JoyConCore
{
	class JoyCon1Device final : public Device
	{
	public:
		JoyCon1Device(std::string InPath, EControllerType InType, uint8_t InPlayerLights);
		~JoyCon1Device() override;

		void Start();

		// Device
		const std::string& GetId() const override { return Path; }
		EControllerType GetType() const override { return Type; }
		EDeviceStatus GetStatus() const override;
		std::string GetStatusDetail() const override;
		JoyState GetState() const override;
		void SetRumble(const RumbleParams& Params) override;
		void SetPlayerLights(uint8_t Mask) override;
		void ResetMotion() override;
		void SetAutoCalibration(bool bEnabled) override;
		void Stop() override;

	private:
		struct StickCalibration
		{
			uint16_t CenterX = 2048;
			uint16_t CenterY = 2048;
			uint16_t AboveX = 1400; // range above center
			uint16_t AboveY = 1400;
			uint16_t BelowX = 1400; // range below center
			uint16_t BelowY = 1400;
		};

		// I/O thread
		void Run();
		bool Initialize(std::string& OutError);
		bool SendSubcommandAndWait(uint8_t Id, const uint8_t* Args, size_t ArgLen, uint8_t* OutReply, int TimeoutMs);
		bool ReadSpi(uint32_t Address, uint8_t Size, uint8_t* Out);
		bool WriteOutputReport(uint8_t ReportId, uint8_t SubcommandId, const uint8_t* Args, size_t ArgLen);
		void ParseFullReport(const uint8_t* Buf);
		void ApplyPendingRequests();
		void SetStatus(EDeviceStatus NewStatus, const std::string& Detail);

		static StickCalibration DecodeStickCalibration(const uint8_t* Nine, bool bLeftLayout);
		static float NormalizeAxis(uint16_t Raw, uint16_t Center, uint16_t Above, uint16_t Below);

		const std::string Path;
		const EControllerType Type;

		std::thread Thread;
		std::atomic<bool> bStopRequested{ false };

		// --- Owned by the I/O thread only ---
		hid_device_* Handle = nullptr;
		uint8_t PacketCounter = 0;
		uint8_t CurrentRumbleBytes[8] = { 0x00, 0x01, 0x40, 0x40, 0x00, 0x01, 0x40, 0x40 };
		float AccelCoeff[3] = { 0.000244f, 0.000244f, 0.000244f };
		float GyroCoeff[3] = { 0.07f, 0.07f, 0.07f };
		int16_t GyroOrigin[3] = { 0, 0, 0 };
		StickCalibration LeftCal;
		StickCalibration RightCal;
		std::unique_ptr<GamepadMotion> Motion;
		std::chrono::steady_clock::time_point LastRumbleSend{};

		// --- Shared, guarded by Mutex ---
		mutable std::mutex Mutex;
		JoyState State;
		EDeviceStatus Status = EDeviceStatus::Connecting;
		std::string StatusDetail;
		RumbleParams PendingRumble;
		bool bRumbleDirty = false;
		uint8_t PendingLights = 0;
		bool bLightsDirty = false;
		bool bResetMotionRequested = false;
		bool bAutoCalibration = true;
		bool bAutoCalibrationDirty = true;
	};
}
