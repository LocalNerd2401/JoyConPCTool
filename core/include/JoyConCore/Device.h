// JoyConCore - abstract controller device.
// Each backend (Joy-Con 1 over HID, Joy-Con 2 over BLE) implements this. The device owns
// its I/O thread; all setters are thread-safe requests that the I/O thread applies.
#pragma once

#include "JoyConCore/Rumble.h"
#include "JoyConCore/Types.h"

#include <string>

namespace JoyConCore
{
	enum class EDeviceStatus : uint8_t
	{
		Connecting,   // opening + init handshake
		Running,      // streaming input
		Disconnected, // lost or closed - the manager will drop it
		Failed        // init failed - the manager retries later
	};

	const char* ToString(EDeviceStatus Status);

	class Device
	{
	public:
		virtual ~Device() = default;

		// Stable identifier (HID path or BLE address). Used to match rescans.
		virtual const std::string& GetId() const = 0;
		virtual EControllerType GetType() const = 0;
		virtual EDeviceStatus GetStatus() const = 0;
		virtual std::string GetStatusDetail() const = 0;

		// Copy of the latest state.
		virtual JoyState GetState() const = 0;

		// Requests (applied on the I/O thread).
		virtual void SetRumble(const RumbleParams& Params) = 0;
		virtual void SetPlayerLights(uint8_t Mask) = 0; // low 4 bits = LED 1..4 on
		virtual void ResetMotion() = 0;                 // clears orientation + calibration
		virtual void SetAutoCalibration(bool bEnabled) = 0;

		virtual void Stop() = 0;
	};
}
