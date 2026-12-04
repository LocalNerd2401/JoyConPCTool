// Joy Con HUB - draws a controller in its own factory colors, in the flat style of the Switch menus.
#pragma once

#include "JoyConCore/Types.h"

#include "imgui.h"

ImU32 ToImColor(const JoyConCore::Color3& Color, int Alpha = 255);

// Width of the picture at a given height.
float ControllerArtWidth(JoyConCore::EControllerType Type, float Height);

// The light card behind a picture. Without it, black controllers vanish on the dark window.
void DrawControllerCard(ImDrawList* Draw, ImVec2 Min, ImVec2 Max, float Rounding);

// Buttons that are down light up. Buttons the menu icons leave out only appear while pressed, and
// L/R and ZL/ZR show just above the picture (leave about 10% of the height free). Pass 0 for a plain picture.
void DrawControllerArt(ImDrawList* Draw, ImVec2 Origin, float Height, JoyConCore::EControllerType Type,
	const JoyConCore::ControllerColors& Colors, uint32_t ButtonsDown);
