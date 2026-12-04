#include "JoyConCore/Device.h"
#include "JoyConCore/Types.h"

namespace JoyConCore
{
	const char* ToString(EControllerType Type)
	{
		switch (Type)
		{
		case EControllerType::JoyCon1Left:    return "Joy-Con (L)";
		case EControllerType::JoyCon1Right:   return "Joy-Con (R)";
		case EControllerType::ProController1: return "Pro Controller";
		case EControllerType::JoyCon2Left:    return "Joy-Con 2 (L)";
		case EControllerType::JoyCon2Right:   return "Joy-Con 2 (R)";
		case EControllerType::ProController2: return "Pro Controller 2";
		default:                              return "Unknown";
		}
	}

	bool HasLeftStick(EControllerType Type)
	{
		return Type == EControllerType::JoyCon1Left || Type == EControllerType::JoyCon2Left
			|| Type == EControllerType::ProController1 || Type == EControllerType::ProController2;
	}

	bool HasRightStick(EControllerType Type)
	{
		return Type == EControllerType::JoyCon1Right || Type == EControllerType::JoyCon2Right
			|| Type == EControllerType::ProController1 || Type == EControllerType::ProController2;
	}

	bool HasMouseSensor(EControllerType Type)
	{
		return Type == EControllerType::JoyCon2Left || Type == EControllerType::JoyCon2Right;
	}

	bool IsSwitch2Controller(EControllerType Type)
	{
		return Type == EControllerType::JoyCon2Left || Type == EControllerType::JoyCon2Right
			|| Type == EControllerType::ProController2;
	}

	const char* BodyColorName(const Color3& Body)
	{
		struct Entry { uint32_t Rgb; const char* Name; };
		static const Entry Known[] = {
			{ 0x828282, "Gray" },        { 0xFF3C28, "Neon Red" },    { 0x0AB9E6, "Neon Blue" },
			{ 0xE6FF00, "Neon Yellow" }, { 0x1EDC00, "Neon Green" },  { 0xFF3278, "Neon Pink" },
			{ 0xE10F00, "Red" },         { 0x4655F5, "Blue" },        { 0xB400E6, "Neon Purple" },
			{ 0xFAA005, "Neon Orange" }, { 0xE6E6E6, "White" },
		};
		const uint32_t Rgb = (static_cast<uint32_t>(Body.R) << 16) | (static_cast<uint32_t>(Body.G) << 8) | Body.B;
		for (const Entry& E : Known)
		{
			if (E.Rgb == Rgb)
			{
				return E.Name;
			}
		}
		return nullptr;
	}

	const char* Buttons::Name(int BitIndex)
	{
		static const char* Names[Count] = {
			"A", "B", "X", "Y", "Up", "Down", "Left", "Right",
			"L", "R", "ZL", "ZR", "-", "+", "Home", "Capture",
			"LStick", "RStick", "SL", "SR", "C", "GL", "GR"
		};
		return (BitIndex >= 0 && BitIndex < Count) ? Names[BitIndex] : "?";
	}

	const char* ToString(EDeviceStatus Status)
	{
		switch (Status)
		{
		case EDeviceStatus::Connecting:   return "Connecting";
		case EDeviceStatus::Running:      return "Running";
		case EDeviceStatus::Disconnected: return "Disconnected";
		case EDeviceStatus::Failed:       return "Failed";
		default:                          return "?";
		}
	}
}
