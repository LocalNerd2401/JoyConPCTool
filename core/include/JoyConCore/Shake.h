// JoyConCore - shake detection (the Wii-style "spin" move).
#pragma once

#include "JoyConCore/Pointer.h"

namespace JoyConCore
{
	class ShakeDetector
	{
	public:
		static constexpr float HoldSeconds = 0.35f; // one swing back and forth counts as one shake

		// Call once per frame. Returns true on the frame a new shake starts.
		bool Update(const JoyState& State, float DeltaSeconds, float ThresholdG)
		{
			Remaining -= DeltaSeconds;
			if (Remaining > 0.f || Length(State.LinearAccelG) <= ThresholdG)
			{
				return false;
			}
			Remaining = HoldSeconds;
			return true;
		}

		bool IsShaking() const { return Remaining > 0.f; }

	private:
		float Remaining = 0.f;
	};
}
