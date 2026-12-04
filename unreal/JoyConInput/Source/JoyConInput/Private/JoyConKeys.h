// The extra keys this plugin adds to Unreal's input menus. Normal buttons and sticks use Unreal's gamepad keys.
#pragma once

#include "InputCoreTypes.h"

struct FJoyConHandKeys
{
	FKey PointerX, PointerY, Pointer;
	FKey GyroX, GyroY, Gyro;
	FKey TiltX, TiltY, Tilt;
	FKey MouseX, MouseY, Mouse;
	FKey Shake, SL, SR;
};

namespace JoyConKeys
{
	extern const FJoyConHandKeys Hands[2]; // index = EJoyConHand
	extern const FKey Home, Capture, C, GL, GR;

	void Register();
}
