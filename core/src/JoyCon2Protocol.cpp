// Protocol references:
//   ndeadly/switch2_controller_research (bluetooth_interface, hid_reports, memory_layout)
//   SDL SDL_hidapi_switch2.c (motion axes and scales, stick calibration)
#include "JoyCon2Protocol.h"

#include <algorithm>

namespace JoyConCore
{
	namespace JoyCon2Protocol
	{
		namespace
		{
			uint16_t ReadU16(const uint8_t* P)
			{
				return static_cast<uint16_t>(P[0] | (P[1] << 8));
			}

			float ReadS16(const uint8_t* P)
			{
				return static_cast<float>(static_cast<int16_t>(ReadU16(P)));
			}

			// Two 12-bit values packed into 3 bytes.
			void Read12BitPair(const uint8_t* P, uint16_t& OutA, uint16_t& OutB)
			{
				OutA = static_cast<uint16_t>(P[0] | ((P[1] & 0x0F) << 8));
				OutB = static_cast<uint16_t>((P[1] >> 4) | (P[2] << 4));
			}
		}

		EControllerType TypeFromProductId(uint16_t ProductId)
		{
			switch (ProductId)
			{
			case 0x2066: return EControllerType::JoyCon2Right;
			case 0x2067: return EControllerType::JoyCon2Left;
			case 0x2069: return EControllerType::ProController2;
			default:     return EControllerType::Unknown;
			}
		}

		bool ParseAdvertisement(const uint8_t* Data, size_t Size, Advertisement& Out)
		{
			// 01 00 03 | vendor (2) | product (2) | 00 01 | wake flag | paired host address (6) | ...
			if (Size < 16 || Data[0] != 0x01 || Data[2] != 0x03 || ReadU16(Data + 3) != 0x057E)
			{
				return false;
			}
			Out.Type = TypeFromProductId(ReadU16(Data + 5));
			Out.bCallingConsole = std::any_of(Data + 10, Data + 16, [](uint8_t B) { return B != 0; });
			return Out.Type != EControllerType::Unknown;
		}

		float AxisCalibration::Normalize(uint16_t Raw) const
		{
			const float Delta = static_cast<float>(Raw) - static_cast<float>(Center);
			return std::clamp(Delta / static_cast<float>(Delta > 0.f ? Above : Below), -1.f, 1.f);
		}

		bool ParseStickCalibration(const uint8_t* D, StickCalibration& Out)
		{
			StickCalibration Cal;
			Read12BitPair(D, Cal.X.Center, Cal.Y.Center);
			Read12BitPair(D + 3, Cal.X.Above, Cal.Y.Above);
			Read12BitPair(D + 6, Cal.X.Below, Cal.Y.Below);

			// Rejects blank flash (all FF or 00), which also rules out dividing by zero.
			for (const AxisCalibration* Axis : { &Cal.X, &Cal.Y })
			{
				if (Axis->Center < 500 || Axis->Center > 3600 || Axis->Above < 200 || Axis->Above > 2500
					|| Axis->Below < 200 || Axis->Below > 2500)
				{
					return false;
				}
			}
			Out = Cal;
			return true;
		}

		ControllerColors ParseColors(const uint8_t* FactoryBlock)
		{
			const uint8_t* C = FactoryBlock + 0x19; // body, buttons, highlight, grip
			ControllerColors Colors;
			Colors.Body = { C[0], C[1], C[2] };
			Colors.Buttons = { C[3], C[4], C[5] };
			Colors.Accent = { C[6], C[7], C[8] };
			Colors.LeftGrip = (C[9] & C[10] & C[11]) == 0xFF ? Colors.Body : Color3{ C[9], C[10], C[11] };
			Colors.RightGrip = Colors.LeftGrip;
			Colors.bValid = std::any_of(C, C + 6, [](uint8_t B) { return B != 0xFF; });
			return Colors;
		}

		bool ParseInputReport(const uint8_t* D, size_t Size, EControllerType Type, InputReport& Out)
		{
			if (Size < 0x3C)
			{
				return false;
			}
			Out = InputReport{};

			// --- Buttons ---
			struct BitMap { uint8_t Byte; uint8_t Mask; uint32_t Button; };
			static const BitMap Map[] = {
				{ 4, 0x01, Buttons::Y },      { 4, 0x02, Buttons::X },      { 4, 0x04, Buttons::B },      { 4, 0x08, Buttons::A },
				{ 4, 0x40, Buttons::R },      { 4, 0x80, Buttons::ZR },
				{ 5, 0x01, Buttons::Minus },  { 5, 0x02, Buttons::Plus },   { 5, 0x04, Buttons::RStick }, { 5, 0x08, Buttons::LStick },
				{ 5, 0x10, Buttons::Home },   { 5, 0x20, Buttons::Capture },{ 5, 0x40, Buttons::C },
				{ 6, 0x01, Buttons::DDown },  { 6, 0x02, Buttons::DUp },    { 6, 0x04, Buttons::DRight }, { 6, 0x08, Buttons::DLeft },
				{ 6, 0x40, Buttons::L },      { 6, 0x80, Buttons::ZL },
				{ 7, 0x01, Buttons::GR },     { 7, 0x02, Buttons::GL },
			};
			for (const BitMap& M : Map)
			{
				if (D[M.Byte] & M.Mask)
				{
					Out.ButtonsDown |= M.Button;
				}
			}
			const uint8_t RailByte = Type == EControllerType::JoyCon2Right ? D[4] : Type == EControllerType::JoyCon2Left ? D[6] : 0;
			if (RailByte & 0x20) Out.ButtonsDown |= Buttons::SL;
			if (RailByte & 0x10) Out.ButtonsDown |= Buttons::SR;

			// --- Sticks, mouse, battery ---
			Read12BitPair(D + 0x0A, Out.LeftX, Out.LeftY);
			Read12BitPair(D + 0x0D, Out.RightX, Out.RightY);
			Out.MouseX = ReadU16(D + 0x10);
			Out.MouseY = ReadU16(D + 0x12);
			Out.BatteryMillivolts = ReadU16(D + 0x1F);
			Out.ChargeState = D[0x21];

			// --- Motion ---
			Out.MotionTimestamp = ReadU16(D + 0x2A) | (static_cast<uint32_t>(ReadU16(D + 0x2C)) << 16);
			const uint8_t* A = D + 0x30;
			const uint8_t* G = D + 0x36;
			Out.bHasMotion = std::any_of(A, A + 12, [](uint8_t B) { return B != 0; });

			// Sensor axes -> shared frame (X right, Y up, Z toward the player): X, Z, -Y. SDL uses the same remap
			// for both Joy-Cons and the Pro Controller, so no per-side sign flips as on Joy-Con 1.
			constexpr float AccelScale = 8.f / 32767.f;
			constexpr float GyroScale = 1.f / 32767.f;
			Out.AccelG = { ReadS16(A) * AccelScale, ReadS16(A + 4) * AccelScale, -ReadS16(A + 2) * AccelScale };
			Out.Gyro = { ReadS16(G) * GyroScale, ReadS16(G + 4) * GyroScale, -ReadS16(G + 2) * GyroScale };
			return true;
		}

		uint8_t BatteryLevelFromMillivolts(uint16_t Millivolts)
		{
			// Rough lithium-ion discharge steps.
			static const uint16_t Steps[4] = { 3400, 3600, 3750, 3950 };
			uint8_t Level = 0;
			while (Level < 4 && Millivolts >= Steps[Level])
			{
				++Level;
			}
			return Level;
		}
	}
}
