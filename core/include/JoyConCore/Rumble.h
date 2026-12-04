// JoyConCore - HD Rumble parameters and encoding.
#pragma once

#include <cstdint>

namespace JoyConCore
{
	// One linear resonant actuator has a high band and a low band. Each band has its own
	// frequency and amplitude; the controller mixes both.
	struct RumbleParams
	{
		float HighFreqHz = 320.f; // valid 81.75 .. 1252
		float HighAmp = 0.f;      // 0..1
		float LowFreqHz = 160.f;  // valid 40.875 .. 626.286
		float LowAmp = 0.f;       // 0..1

		bool IsSilent() const { return HighAmp <= 0.f && LowAmp <= 0.f; }
	};

	// Amplitudes above this are clamped. Sustained full amplitude is hard on the actuators.
	constexpr float MaxSafeRumbleAmp = 0.8f;

	// Encodes into the 4-byte Joy-Con 1 rumble block. Silent params produce the neutral
	// pattern 00 01 40 40.
	void EncodeJoyCon1Rumble(const RumbleParams& Params, uint8_t Out[4]);

	// Encodes into the 5-byte Switch 2 rumble sample (HD Rumble 2).
	void EncodeJoyCon2Rumble(const RumbleParams& Params, uint8_t Out[5]);
}
