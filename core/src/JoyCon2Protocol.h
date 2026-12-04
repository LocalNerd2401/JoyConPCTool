// JoyConCore - Switch 2 controller data formats (Joy-Con 2, Pro Controller 2).
// Pure decoding with no Bluetooth code, so it can be tested without a controller.
#pragma once

#include "JoyConCore/Types.h"

#include <cstddef>
#include <cstdint>

namespace JoyConCore
{
	namespace JoyCon2Protocol
	{
		// Product IDs (Nintendo vendor ID 0x057E).
		EControllerType TypeFromProductId(uint16_t ProductId);

		// Bluetooth advertisement, starting after the 2-byte company ID (0x0553).
		struct Advertisement
		{
			EControllerType Type = EControllerType::Unknown;
			// True while the controller is calling its own paired console (a button was pressed) instead
			// of being in pairing mode. Those must be left alone or we'd steal it from the console.
			bool bCallingConsole = false;
		};
		bool ParseAdvertisement(const uint8_t* Data, size_t Size, Advertisement& Out);

		struct AxisCalibration
		{
			uint16_t Center = 2048;
			uint16_t Above = 1400; // range above center
			uint16_t Below = 1400; // range below center

			float Normalize(uint16_t Raw) const; // -> -1..1
		};

		struct StickCalibration
		{
			AxisCalibration X;
			AxisCalibration Y;
		};

		// 9 packed bytes: center, range above, range below. Returns false for blank flash.
		bool ParseStickCalibration(const uint8_t* Nine, StickCalibration& Out);

		// The 0x40-byte flash block at 0x13000 (serial, IDs, colors).
		ControllerColors ParseColors(const uint8_t* FactoryBlock);

		// Input report 0x05, shared by every Switch 2 controller.
		struct InputReport
		{
			uint32_t ButtonsDown = 0;
			uint16_t LeftX = 0, LeftY = 0, RightX = 0, RightY = 0; // 12-bit raw
			uint16_t MouseX = 0, MouseY = 0;                       // absolute, wraps around
			uint16_t BatteryMillivolts = 0;
			uint8_t ChargeState = 0;
			uint32_t MotionTimestamp = 0;                          // usually microseconds
			bool bHasMotion = false;
			Vec3 AccelG;                                           // already in the shared motion frame
			Vec3 Gyro;                                             // same frame, as a fraction of full scale (-1..1)
		};
		bool ParseInputReport(const uint8_t* Data, size_t Size, EControllerType Type, InputReport& Out);

		uint8_t BatteryLevelFromMillivolts(uint16_t Millivolts); // 0..4
	}
}
