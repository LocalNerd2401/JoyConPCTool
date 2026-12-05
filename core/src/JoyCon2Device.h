// JoyConCore - Joy-Con 2 / Pro Controller 2 backend (Bluetooth LE).
// Private to the core library.
#pragma once

#include "JoyCon2Link.h"
#include "JoyCon2Protocol.h"
#include "JoyConCore/Device.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class GamepadMotion;

namespace JoyConCore
{
	class JoyCon2Device final : public Device
	{
	public:
		JoyCon2Device(uint64_t InAddress, EControllerType InType, uint8_t InPlayerLights);
		~JoyCon2Device() override;

		static std::string MakeId(uint64_t Address);

		void Start();

		// Device
		const std::string& GetId() const override { return Id; }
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
		using Clock = std::chrono::steady_clock;

		// I/O thread
		void Run();
		void Configure();
		void Stream();
		bool SendCommand(uint8_t Command, uint8_t Subcommand, const std::vector<uint8_t>& Data, std::vector<uint8_t>* OutReply = nullptr);
		bool ReadFlash(uint32_t FlashAddress, uint8_t Size, std::vector<uint8_t>& Out);
		void HandleReport(const std::vector<uint8_t>& Bytes, Clock::time_point Arrival);
		float MotionDeltaSeconds(uint32_t Timestamp, Clock::time_point Arrival);
		void ApplyPendingRequests();
		void SendRumbleReport(const RumbleParams& Params);
		std::string LogName() const;
		void SetStatus(EDeviceStatus NewStatus, const std::string& Detail);

		const uint64_t Address;
		const std::string Id;
		const EControllerType Type;

		std::thread Thread;
		std::atomic<bool> bStopRequested{ false };

		// --- Owned by the I/O thread only ---
		std::unique_ptr<JoyCon2Link> Link;
		std::unique_ptr<GamepadMotion> Motion;
		JoyCon2Protocol::StickCalibration LeftCal;
		JoyCon2Protocol::StickCalibration RightCal;

		RumbleParams CurrentRumble;
		bool bRumbleUnsent = false;
		uint8_t RumbleSequence = 0;
		Clock::time_point LastRumbleSend{};

		bool bHaveMouse = false;
		uint16_t LastMouseX = 0;
		uint16_t LastMouseY = 0;

		bool bHaveMotionTime = false;
		uint32_t FirstTimestamp = 0;
		uint32_t LastTimestamp = 0;
		Clock::time_point FirstArrival{};
		Clock::time_point LastArrival{};
		double SecondsPerTick = 0.0; // 0 = not measured yet
		float GyroFullScaleDps = 2000.f;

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
