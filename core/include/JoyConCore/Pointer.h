// JoyConCore - Wii-style pointer helpers. Lives in the core (not the app) because the UE plugin
// needs exactly the same math.
#pragma once

#include "JoyConCore/Types.h"

namespace JoyConCore
{
	// What the controller was doing at the moment of recenter.
	struct PointerReference
	{
		Quat Orientation;
		Vec3 GravityLocal{ 0.f, -1.f, 0.f };
		bool bValid = false;
	};

	PointerReference MakePointerReference(const JoyState& State);

	// ABSOLUTE pointer: derived fresh each frame from orientation vs. the reference - nothing is
	// accumulated, so it can't drift away from where the controller physically points (only the
	// sensor-fusion yaw itself drifts slowly; recenter fixes that).
	// Output is the tangent-plane position: X right, Y up, where 1.0 = 45 degrees off-center.
	// Uses world-up from gravity, so twisting (roll) the controller doesn't move the pointer.
	// Returns false if the controller points more than ~80 degrees away from the reference.
	bool ComputeAbsolutePointer(const PointerReference& Reference, const JoyState& State, float& OutX, float& OutY);

	// RELATIVE pointer input: "player space" angular velocity (GyroWiki / GamepadMotionHelpers).
	// Yaw is taken around gravity, so it works however the controller is held. Degrees per second.
	void ComputePlayerSpaceGyro(const JoyState& State, float& OutYawDps, float& OutPitchDps);

	// Small vector / quaternion helpers.
	Vec3 Rotate(const Quat& Q, const Vec3& V);
	float Dot(const Vec3& A, const Vec3& B);
	Vec3 Cross(const Vec3& A, const Vec3& B);
	Vec3 Normalize(const Vec3& V);
	float Length(const Vec3& V);
}
