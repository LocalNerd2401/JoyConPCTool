// JoyConCore - shared types.
// This library has NO dependency on Unreal, SDL or ImGui. The Joy Con HUB app and the
// future UE plugin both wrap it, so anything proven in the HUB carries over unchanged.
#pragma once

#include <cstdint>

namespace JoyConCore
{
	struct Vec3
	{
		float X = 0.f;
		float Y = 0.f;
		float Z = 0.f;
	};

	struct Quat
	{
		float W = 1.f;
		float X = 0.f;
		float Y = 0.f;
		float Z = 0.f;
	};

	enum class EControllerType : uint8_t
	{
		Unknown,
		JoyCon1Left,
		JoyCon1Right,
		ProController1,
		JoyCon2Left,
		JoyCon2Right,
		ProController2
	};

	const char* ToString(EControllerType Type);
	bool HasLeftStick(EControllerType Type);
	bool HasRightStick(EControllerType Type);
	bool HasMouseSensor(EControllerType Type);
	bool IsSwitch2Controller(EControllerType Type);

	struct Color3
	{
		uint8_t R = 0;
		uint8_t G = 0;
		uint8_t B = 0;
	};

	// The colors the factory stored in the controller's own flash memory. Only colors are stored:
	// printed artwork on special editions isn't.
	struct ControllerColors
	{
		bool bValid = false; // false = not read yet, or never programmed
		Color3 Body;
		Color3 Buttons;
		Color3 Accent;       // Switch 2 controllers: the colored ring/rail. Others: same as Body.
		Color3 LeftGrip;     // Pro Controllers: the handles. Same as Body if none are stored.
		Color3 RightGrip;
	};

	// Nintendo's name for a Joy-Con 1 body color ("Neon Red"), or nullptr if it isn't a known one.
	const char* BodyColorName(const Color3& Body);

	// Unified button bits. Every backend maps its native layout onto these,
	// so game code never needs to know which controller generation it is reading.
	namespace Buttons
	{
		enum : uint32_t
		{
			A        = 1u << 0,
			B        = 1u << 1,
			X        = 1u << 2,
			Y        = 1u << 3,
			DUp      = 1u << 4,
			DDown    = 1u << 5,
			DLeft    = 1u << 6,
			DRight   = 1u << 7,
			L        = 1u << 8,
			R        = 1u << 9,
			ZL       = 1u << 10,
			ZR       = 1u << 11,
			Minus    = 1u << 12,
			Plus     = 1u << 13,
			Home     = 1u << 14,
			Capture  = 1u << 15,
			LStick   = 1u << 16,
			RStick   = 1u << 17,
			SL       = 1u << 18, // SL of whichever single Joy-Con this is
			SR       = 1u << 19, // SR of whichever single Joy-Con this is
			C        = 1u << 20, // Joy-Con 2 (R) chat button
			GL       = 1u << 21, // Pro Controller 2 back paddle
			GR       = 1u << 22, // Pro Controller 2 back paddle
		};

		constexpr int Count = 23;
		const char* Name(int BitIndex);
	}

	struct StickState
	{
		float X = 0.f;      // calibrated, -1..1 (no deadzone applied - that's the consumer's call)
		float Y = 0.f;
		uint16_t RawX = 0;  // 12-bit raw, for debugging calibration
		uint16_t RawY = 0;
	};

	// Snapshot of one controller. The device's I/O thread is the single authority that writes
	// this; everyone else gets a copy through Device::GetState().
	//
	// Motion frame (same convention as GamepadMotionHelpers / JoyShockLibrary):
	//   X = right, Y = up (out of the face buttons), Z = toward the player.
	//   A single Joy-Con uses the frame it would have when attached to a grip, so a Joy-Con
	//   held upright like a Wii Remote points along -Z with +Y facing up.
	struct JoyState
	{
		bool bConnected = false;
		EControllerType Type = EControllerType::Unknown;
		ControllerColors Colors;

		uint32_t ButtonsDown = 0;
		StickState LeftStick;
		StickState RightStick;

		// Motion
		Vec3 RawGyroDps;          // factory-scaled, before bias removal
		Vec3 GyroDps;             // bias removed (auto calibration)
		Vec3 AccelG;              // raw accelerometer in g (includes gravity)
		Vec3 Gravity;             // gravity direction in controller space, ~(0,-1,0) when flat
		Vec3 LinearAccelG;        // acceleration with gravity removed - use for shake detection
		Quat Orientation;         // sensor-fusion orientation; yaw drifts, so always use relative to a recenter
		float CalibrationConfidence = 0.f; // 0..1
		bool bSteady = false;     // auto calibration thinks the controller is resting

		// Joy-Con 2 optical mouse sensor. Cumulative counts since connect -
		// consumers derive a delta from the difference between two snapshots, so no motion is lost
		// between reads.
		int64_t MouseX = 0;
		int64_t MouseY = 0;

		uint8_t BatteryLevel = 0; // 0 (empty) .. 4 (full)
		bool bCharging = false;

		uint64_t PacketCount = 0;    // input reports received
		uint64_t ImuSampleCount = 0; // IMU samples processed (3 per Joy-Con 1 report)
	};
}
