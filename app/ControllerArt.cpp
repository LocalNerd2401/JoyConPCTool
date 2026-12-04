#include "ControllerArt.h"

#include <algorithm>

using namespace JoyConCore;

namespace
{
	// Pressed buttons are green, or blue on a green controller.
	ImU32 PressedColor(const Color3& Body)
	{
		const bool bGreenBody = Body.G > 120 && Body.G > Body.R + 30 && Body.G > Body.B + 30;
		return bGreenBody ? IM_COL32(30, 80, 255, 255) : IM_COL32(40, 200, 90, 255);
	}

	bool IsPro(EControllerType Type)
	{
		return Type == EControllerType::ProController1 || Type == EControllerType::ProController2;
	}

	Color3 Darker(const Color3& C)
	{
		return { static_cast<uint8_t>(C.R * 0.72f), static_cast<uint8_t>(C.G * 0.72f), static_cast<uint8_t>(C.B * 0.72f) };
	}

	// Gray until the real colors have been read.
	ControllerColors ColorsOrDefault(const ControllerColors& Colors, EControllerType Type)
	{
		if (Colors.bValid)
		{
			return Colors;
		}
		ControllerColors Gray;
		Gray.Body = { 0x82, 0x82, 0x82 };
		Gray.Accent = { 0xB4, 0xB4, 0xB4 };
		Gray.LeftGrip = Gray.RightGrip = { 0x6E, 0x6E, 0x6E };
		Gray.Buttons = IsPro(Type) || IsSwitch2Controller(Type) ? Color3{ 0xE6, 0xE6, 0xE6 } : Color3{ 0x0F, 0x0F, 0x0F };
		return Gray;
	}

	// Positions are fractions of the picture (X of its width, Y of its height), sizes are fractions of its height.
	struct Painter
	{
		ImDrawList* Draw;
		ImVec2 Origin;
		float W;
		float H;
		ImU32 ButtonColor;
		ImU32 Pressed;
		uint32_t Down;
		bool bMirror = false;

		ImVec2 At(float X, float Y) const { return ImVec2(Origin.x + (bMirror ? 1.f - X : X) * W, Origin.y + Y * H); }
		ImU32 Pick(uint32_t Mask) const { return (Down & Mask) ? Pressed : ButtonColor; }

		void Line(float X, float Y) const { Draw->PathLineTo(At(X, Y)); }
		void Curve(float X1, float Y1, float X2, float Y2, float X3, float Y3) const
		{
			Draw->PathBezierCubicCurveTo(At(X1, Y1), At(X2, Y2), At(X3, Y3));
		}
		// Fills the current path, with a thin outline in a second color.
		void Fill(ImU32 Color, ImU32 Outline) const
		{
			if (bMirror)
			{
				std::reverse(Draw->_Path.begin(), Draw->_Path.end()); // ImGui needs clockwise shapes for smooth edges
			}
			const ImVector<ImVec2> Points = Draw->_Path;
			Draw->PathFillConcave(Color);
			Draw->AddPolyline(Points.Data, Points.Size, Outline, std::max(1.f, 0.014f * H), ImDrawFlags_Closed);
		}

		void Circle(ImVec2 C, float Radius, ImU32 Color) const { Draw->AddCircleFilled(C, Radius * H, Color, 32); }
		void Box(float X, float Y, float HalfW, float HalfH, ImU32 Color) const
		{
			const ImVec2 C = At(X, Y);
			Draw->AddRectFilled(ImVec2(C.x - HalfW * H, C.y - HalfH * H), ImVec2(C.x + HalfW * H, C.y + HalfH * H), Color);
		}
		void Cross(float X, float Y, float Arm, float Half, ImU32 Color) const
		{
			Box(X, Y, Arm, Half, Color);
			Box(X, Y, Half, Arm, Color);
		}
		void Stick(uint32_t Mask, float X, float Y, float Radius) const { Circle(At(X, Y), Radius, Pick(Mask)); }
		void Ring(uint32_t Mask, float X, float Y, float Radius, ImU32 Color) const
		{
			if (Down & Mask)
			{
				Circle(At(X, Y), Radius, Pressed);
			}
			Draw->AddCircle(At(X, Y), Radius * H, Color, 32, std::max(1.f, 0.024f * H));
		}
		void Diamond(uint32_t Up, uint32_t Below, uint32_t Left, uint32_t Right, float X, float Y, float Offset, float Radius) const
		{
			const ImVec2 C = At(X, Y);
			const float O = Offset * H;
			Circle(ImVec2(C.x, C.y - O), Radius, Pick(Up));
			Circle(ImVec2(C.x, C.y + O), Radius, Pick(Below));
			Circle(ImVec2(C.x - O, C.y), Radius, Pick(Left));
			Circle(ImVec2(C.x + O, C.y), Radius, Pick(Right));
		}
		// Not part of the menu icons, so only visible while pressed.
		void Hidden(uint32_t Mask, float X, float Y, float HalfW, float HalfH) const
		{
			if (Down & Mask)
			{
				Box(X, Y, HalfW, HalfH, Pressed);
			}
		}
	};

	void DrawPro(Painter& P, const ControllerColors& Colors, bool bSwitch2)
	{
		const ImU32 Edge = ToImColor(Darker(Colors.Body));

		// Whole silhouette, clockwise from the top center
		P.Line(0.63f, 0.038f);
		P.Curve(0.66f, 0.00f, 0.69f, 0.00f, 0.74f, 0.00f);
		P.Curve(0.85f, 0.00f, 0.90f, 0.10f, 0.932f, 0.29f);
		P.Line(0.994f, 0.79f);
		P.Curve(1.02f, 0.95f, 0.95f, 1.00f, 0.891f, 1.00f);
		P.Curve(0.83f, 1.00f, 0.81f, 0.95f, 0.785f, 0.86f);
		P.Line(0.729f, 0.724f);
		P.Line(0.271f, 0.724f);
		P.Line(0.215f, 0.86f);
		P.Curve(0.19f, 0.95f, 0.17f, 1.00f, 0.109f, 1.00f);
		P.Curve(0.05f, 1.00f, -0.02f, 0.95f, 0.006f, 0.79f);
		P.Line(0.068f, 0.29f);
		P.Curve(0.10f, 0.10f, 0.15f, 0.00f, 0.26f, 0.00f);
		P.Curve(0.31f, 0.00f, 0.34f, 0.00f, 0.37f, 0.038f);
		P.Fill(ToImColor(Colors.Body), Edge);

		for (const bool bRight : { false, true })
		{
			P.bMirror = bRight;
			const Color3& Grip = bRight ? Colors.RightGrip : Colors.LeftGrip;
			P.Line(0.068f, 0.29f);
			if (bSwitch2)
			{
				P.Curve(0.085f, 0.50f, 0.16f, 0.66f, 0.271f, 0.724f);
			}
			else
			{
				P.Line(0.271f, 0.724f);
			}
			P.Line(0.215f, 0.86f);
			P.Curve(0.19f, 0.95f, 0.17f, 1.00f, 0.109f, 1.00f);
			P.Curve(0.05f, 1.00f, -0.02f, 0.95f, 0.006f, 0.79f);
			P.Fill(ToImColor(Grip), ToImColor(Darker(Grip)));
		}
		P.bMirror = false;

		if (bSwitch2)
		{
			P.Ring(Buttons::LStick, 0.215f, 0.297f, 0.087f, P.ButtonColor);
			P.Ring(Buttons::RStick, 0.615f, 0.517f, 0.087f, P.ButtonColor);
		}
		else
		{
			P.Stick(Buttons::LStick, 0.215f, 0.297f, 0.080f);
			P.Stick(Buttons::RStick, 0.625f, 0.517f, 0.080f);
		}
		P.Diamond(Buttons::X, Buttons::B, Buttons::Y, Buttons::A, 0.762f, 0.297f, 0.108f, 0.052f);

		// D-pad: a cross whose arms light up one by one
		P.Cross(0.339f, 0.517f, 0.105f, 0.028f, P.ButtonColor);
		const float ArmX = 0.066f * P.H / P.W;
		P.Hidden(Buttons::DUp, 0.339f, 0.517f - 0.066f, 0.028f, 0.039f);
		P.Hidden(Buttons::DDown, 0.339f, 0.517f + 0.066f, 0.028f, 0.039f);
		P.Hidden(Buttons::DLeft, 0.339f - ArmX, 0.517f, 0.039f, 0.028f);
		P.Hidden(Buttons::DRight, 0.339f + ArmX, 0.517f, 0.039f, 0.028f);

		P.Hidden(Buttons::Minus, 0.37f, 0.17f, 0.035f, 0.012f);
		P.Hidden(Buttons::Plus, 0.63f, 0.17f, 0.035f, 0.012f);
		P.Hidden(Buttons::Capture, 0.44f, 0.28f, 0.025f, 0.025f);
		P.Hidden(Buttons::Home, 0.56f, 0.28f, 0.025f, 0.025f);
		P.Hidden(Buttons::C, 0.50f, 0.40f, 0.025f, 0.025f);
		P.Hidden(Buttons::GL, 0.11f, 0.80f, 0.025f, 0.07f);
		P.Hidden(Buttons::GR, 0.89f, 0.80f, 0.025f, 0.07f);
		P.Hidden(Buttons::L, 0.24f, -0.035f, 0.11f, 0.012f);
		P.Hidden(Buttons::ZL, 0.24f, -0.075f, 0.08f, 0.012f);
		P.Hidden(Buttons::R, 0.76f, -0.035f, 0.11f, 0.012f);
		P.Hidden(Buttons::ZR, 0.76f, -0.075f, 0.08f, 0.012f);
	}

	void DrawJoyCon(Painter& P, const ControllerColors& Colors, bool bLeft, bool bSwitch2)
	{
		const ImU32 Edge = ToImColor(Darker(Colors.Body));

		// Shapes are written for a left Joy-Con, a right one is the mirror image.
		P.bMirror = !bLeft;
		if (bSwitch2)
		{
			// The colored rail sticks out of a rounder body.
			const ImU32 Accent = ToImColor(Colors.Accent);
			P.Line(0.80f, 0.07f);
			P.Line(1.00f, 0.07f);
			P.Line(1.00f, 0.94f);
			P.Line(0.80f, 0.94f);
			P.Fill(Accent, ToImColor(Darker(Colors.Accent)));

			P.Line(0.847f, 0.00f);
			P.Line(0.847f, 1.00f);
			P.Line(0.70f, 1.00f);
			P.Curve(0.22f, 1.00f, 0.00f, 0.87f, 0.00f, 0.60f);
			P.Line(0.00f, 0.40f);
			P.Curve(0.00f, 0.13f, 0.22f, 0.00f, 0.70f, 0.00f);
			P.Fill(ToImColor(Colors.Body), Edge);
		}
		else
		{
			P.Line(1.00f, 0.00f);
			P.Line(1.00f, 1.00f);
			P.Line(0.513f, 1.00f);
			P.Curve(0.23f, 1.00f, 0.00f, 0.903f, 0.00f, 0.783f);
			P.Line(0.00f, 0.217f);
			P.Curve(0.00f, 0.097f, 0.23f, 0.00f, 0.513f, 0.00f);
			P.Fill(ToImColor(Colors.Body), Edge);
		}

		const uint32_t StickMask = bLeft ? Buttons::LStick : Buttons::RStick;
		const float ButtonsX = bSwitch2 ? 0.44f : 0.50f;
		const float SmallX = bSwitch2 ? 0.61f : 0.635f;
		const float SmallY = bSwitch2 ? 0.127f : 0.138f;
		const float SmallArm = bSwitch2 ? 0.057f : 0.070f;
		const float StickY = bSwitch2 ? (bLeft ? 0.303f : 0.606f) : (bLeft ? 0.341f : 0.645f);
		const float DiamondY = bSwitch2 ? (bLeft ? 0.573f : 0.334f) : (bLeft ? 0.607f : 0.379f);

		if (bSwitch2)
		{
			P.Ring(StickMask, ButtonsX, StickY, 0.084f, ToImColor(Colors.Accent));
		}
		else
		{
			P.Stick(StickMask, ButtonsX, StickY, 0.076f);
		}

		if (bLeft)
		{
			P.Box(SmallX, SmallY, SmallArm, 0.020f, P.Pick(Buttons::Minus));
			P.Diamond(Buttons::DUp, Buttons::DDown, Buttons::DLeft, Buttons::DRight, ButtonsX, DiamondY, 0.076f, 0.038f);
			P.Hidden(Buttons::Capture, SmallX, 0.79f, 0.028f, 0.028f);
		}
		else
		{
			P.Cross(SmallX, SmallY, SmallArm, 0.020f, P.Pick(Buttons::Plus));
			P.Diamond(Buttons::X, Buttons::B, Buttons::Y, Buttons::A, ButtonsX, DiamondY, 0.076f, 0.038f);
			P.Hidden(Buttons::Home, SmallX, 0.79f, 0.028f, 0.028f);
			P.Hidden(Buttons::C, SmallX, 0.87f, 0.028f, 0.028f);
		}
		P.Hidden(Buttons::SL, 0.95f, bLeft ? 0.30f : 0.70f, 0.014f, 0.07f);
		P.Hidden(Buttons::SR, 0.95f, bLeft ? 0.70f : 0.30f, 0.014f, 0.07f);
		P.Hidden(bLeft ? Buttons::L : Buttons::R, 0.55f, -0.035f, 0.14f, 0.012f);
		P.Hidden(bLeft ? Buttons::ZL : Buttons::ZR, 0.55f, -0.075f, 0.10f, 0.012f);
	}
}

ImU32 ToImColor(const Color3& Color, int Alpha)
{
	return IM_COL32(Color.R, Color.G, Color.B, Alpha);
}

float ControllerArtWidth(EControllerType Type, float Height)
{
	return Height * (IsPro(Type) ? 1.381f : IsSwitch2Controller(Type) ? 0.437f : 0.423f);
}

void DrawControllerCard(ImDrawList* Draw, ImVec2 Min, ImVec2 Max, float Rounding)
{
	Draw->AddRectFilled(Min, Max, IM_COL32(240, 240, 240, 255), Rounding);
}

void DrawControllerArt(ImDrawList* Draw, ImVec2 Origin, float Height, EControllerType Type,
	const ControllerColors& InColors, uint32_t ButtonsDown)
{
	const ControllerColors Colors = ColorsOrDefault(InColors, Type);
	Painter P{ Draw, Origin, ControllerArtWidth(Type, Height), Height, ToImColor(Colors.Buttons),
		PressedColor(Colors.Body), ButtonsDown };
	if (IsPro(Type))
	{
		DrawPro(P, Colors, IsSwitch2Controller(Type));
	}
	else
	{
		DrawJoyCon(P, Colors, HasLeftStick(Type), IsSwitch2Controller(Type));
	}
}
