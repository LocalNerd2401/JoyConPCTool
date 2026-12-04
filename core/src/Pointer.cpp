#include "JoyConCore/Pointer.h"

#include "GamepadMotion.hpp"

#include <cmath>

namespace JoyConCore
{
	namespace
	{
		// Pointing axis for a controller held like a Wii Remote (see the frame notes in Types.h).
		constexpr Vec3 Forward{ 0.f, 0.f, -1.f };
		constexpr Vec3 Up{ 0.f, 1.f, 0.f };
		constexpr float MinForwardDot = 0.17f; // ~80 degrees
	}

	float Dot(const Vec3& A, const Vec3& B)
	{
		return A.X * B.X + A.Y * B.Y + A.Z * B.Z;
	}

	Vec3 Cross(const Vec3& A, const Vec3& B)
	{
		return { A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X };
	}

	float Length(const Vec3& V)
	{
		return std::sqrt(Dot(V, V));
	}

	Vec3 Normalize(const Vec3& V)
	{
		const float L = Length(V);
		return L > 1e-6f ? Vec3{ V.X / L, V.Y / L, V.Z / L } : Vec3{};
	}

	Vec3 Rotate(const Quat& Q, const Vec3& V)
	{
		// v' = v + 2w(q x v) + 2(q x (q x v))
		const Vec3 Qv{ Q.X, Q.Y, Q.Z };
		const Vec3 T = Cross(Qv, V);
		const Vec3 T2{ 2.f * T.X, 2.f * T.Y, 2.f * T.Z };
		const Vec3 C = Cross(Qv, T2);
		return { V.X + Q.W * T2.X + C.X, V.Y + Q.W * T2.Y + C.Y, V.Z + Q.W * T2.Z + C.Z };
	}

	PointerReference MakePointerReference(const JoyState& State)
	{
		PointerReference Ref;
		Ref.Orientation = State.Orientation;
		Ref.GravityLocal = Length(State.Gravity) > 0.5f ? State.Gravity : Vec3{ 0.f, -1.f, 0.f };
		Ref.bValid = true;
		return Ref;
	}

	bool ComputeAbsolutePointer(const PointerReference& Reference, const JoyState& State, float& OutX, float& OutY)
	{
		OutX = 0.f;
		OutY = 0.f;
		if (!Reference.bValid)
		{
			return false;
		}

		// Reference frame in world space: where we pointed, and world-up from gravity.
		const Vec3 RefForward = Normalize(Rotate(Reference.Orientation, Forward));
		const Vec3 GravityWorld = Rotate(Reference.Orientation, Reference.GravityLocal);
		Vec3 WorldUp = Normalize({ -GravityWorld.X, -GravityWorld.Y, -GravityWorld.Z });

		Vec3 Right = Cross(RefForward, WorldUp);
		if (Length(Right) < 0.05f)
		{
			// Pointing almost straight up/down at recenter: fall back to the controller's own up.
			WorldUp = Normalize(Rotate(Reference.Orientation, Up));
			Right = Cross(RefForward, WorldUp);
		}
		Right = Normalize(Right);
		const Vec3 RefUp = Normalize(Cross(Right, RefForward));

		const Vec3 Now = Normalize(Rotate(State.Orientation, Forward));
		const float Ahead = Dot(Now, RefForward);
		if (Ahead < MinForwardDot)
		{
			return false;
		}

		OutX = Dot(Now, Right) / Ahead;
		OutY = Dot(Now, RefUp) / Ahead;
		return true;
	}

	void ComputePlayerSpaceGyro(const JoyState& State, float& OutYawDps, float& OutPitchDps)
	{
		const Vec3 Grav = Normalize(State.Gravity);
		float PitchDps = 0.f;
		float YawDps = 0.f;
		GamepadMotion::CalculatePlayerSpaceGyro(PitchDps, YawDps,
			State.GyroDps.X, State.GyroDps.Y, State.GyroDps.Z,
			Grav.X, Grav.Y, Grav.Z);
		// GamepadMotionHelpers returns (x = pitch, y = yaw) around the controller's axes.
		OutYawDps = YawDps;
		OutPitchDps = PitchDps;
	}
}
