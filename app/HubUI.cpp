#include "HubUI.h"

#include "ControllerArt.h"
#include "Reporter.h"

#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace JoyConCore;

namespace
{
	constexpr float Pi = 3.14159265f;
	const ImU32 ColGood = IM_COL32(90, 210, 120, 255);
	const ImU32 ColWarn = IM_COL32(240, 190, 60, 255);
	const ImU32 ColBad = IM_COL32(230, 80, 80, 255);
	const ImU32 ColDim = IM_COL32(110, 110, 120, 255);
	const ImU32 ColAxis[3] = { IM_COL32(235, 85, 85, 255), IM_COL32(95, 210, 105, 255), IM_COL32(90, 140, 240, 255) };

	const char* BatteryText(uint8_t Level)
	{
		static const char* Text[5] = { "empty", "critical", "low", "medium", "full" };
		return Text[std::min<int>(Level, 4)];
	}

	bool ButtonApplies(EControllerType Type, uint32_t Bit)
	{
		using namespace Buttons;
		const bool bLeft = Type == EControllerType::JoyCon1Left || Type == EControllerType::JoyCon2Left;
		const bool bRight = Type == EControllerType::JoyCon1Right || Type == EControllerType::JoyCon2Right;
		const bool bPro = Type == EControllerType::ProController1 || Type == EControllerType::ProController2;

		if (Bit == C) return Type == EControllerType::JoyCon2Right;
		if (Bit == GL || Bit == GR) return Type == EControllerType::ProController2;
		if (Bit == SL || Bit == SR) return bLeft || bRight;
		if (bPro) return true;
		if (bLeft) return Bit == DUp || Bit == DDown || Bit == DLeft || Bit == DRight || Bit == L || Bit == ZL
			|| Bit == Minus || Bit == Capture || Bit == LStick;
		if (bRight) return Bit == A || Bit == B || Bit == X || Bit == Y || Bit == R || Bit == ZR
			|| Bit == Plus || Bit == Home || Bit == RStick;
		return true;
	}

	struct LicenseText
	{
		const char* Name;
		const char* Text;
	};
	const LicenseText Licenses[] = {
#include "Licenses.inl" // written by app/CMakeLists.txt
	};

	ImVec2 Project(const Vec3& P, ImVec2 Center, float Scale)
	{
		// Fixed 3/4 view: rotate the world a little so all three axes are readable.
		const float Yaw = 35.f * Pi / 180.f;
		const float Pitch = 20.f * Pi / 180.f;
		const float X1 = P.X * std::cos(Yaw) + P.Z * std::sin(Yaw);
		const float Z1 = -P.X * std::sin(Yaw) + P.Z * std::cos(Yaw);
		const float Y2 = P.Y * std::cos(Pitch) - Z1 * std::sin(Pitch);
		return ImVec2(Center.x + X1 * Scale, Center.y - Y2 * Scale);
	}
}

HubUI::HubUI(JoyConCore::Manager& InManager, Reporter& InReport)
	: Manager(InManager)
	, Report(InReport)
{
	Log("Joy Con HUB started. Pick a controller on the left to test it.");
}

void HubUI::Log(const std::string& Line)
{
	char Stamp[32];
	std::snprintf(Stamp, sizeof(Stamp), "[%7.1fs] ", Time);
	LogLines.push_back(Stamp + Line);
	while (LogLines.size() > 200)
	{
		LogLines.pop_front();
	}
}

// ------------------------------------------------------------------------------------------------

void HubUI::SyncViews(const std::vector<std::shared_ptr<Device>>& Devices)
{
	// New devices
	for (const auto& Dev : Devices)
	{
		auto [It, bInserted] = Views.try_emplace(Dev->GetId());
		DeviceView& View = It->second;
		View.Dev = Dev;
		if (bInserted)
		{
			View.Type = Dev->GetType();
			Log(std::string("Found ") + ToString(View.Type) + ", connecting...");
			if (SelectedId.empty())
			{
				SelectedId = Dev->GetId();
			}
		}

		const EDeviceStatus Status = Dev->GetStatus();
		const std::string Detail = Dev->GetStatusDetail();
		if (Status != View.LastStatus)
		{
			std::string Line = std::string(ToString(View.Type)) + ": " + ToString(Status);
			if (!Detail.empty())
			{
				Line += " - " + Detail;
			}
			Log(Line);
		}
		View.LastStatus = Status;
		View.LastDetail = Detail;
	}

	// Removed devices
	for (auto It = Views.begin(); It != Views.end();)
	{
		const bool bStillThere = std::any_of(Devices.begin(), Devices.end(),
			[&](const std::shared_ptr<Device>& Dev) { return Dev->GetId() == It->first; });
		if (!bStillThere)
		{
			// The manager drops a lost or failed controller right away, so its last words are read here.
			const Device& Gone = *It->second.Dev;
			Log(std::string(ToString(It->second.Type)) + " removed: " + ToString(Gone.GetStatus()) + " - " + Gone.GetStatusDetail());
			if (SelectedId == It->first)
			{
				SelectedId.clear();
			}
			It = Views.erase(It);
		}
		else
		{
			++It;
		}
	}

	if (SelectedId.empty() && !Devices.empty())
	{
		SelectedId = Devices.front()->GetId();
	}
}

void HubUI::UpdateViewFromState(DeviceView& View, const JoyState& State, float DeltaSeconds)
{
	// Graph history (one entry per UI frame)
	View.HistoryHead = (View.HistoryHead + 1) % HistorySize;
	const float Gyro[3] = { State.GyroDps.X, State.GyroDps.Y, State.GyroDps.Z };
	const float Accel[3] = { State.AccelG.X, State.AccelG.Y, State.AccelG.Z };
	for (int Axis = 0; Axis < 3; ++Axis)
	{
		View.GyroHistory[Axis][View.HistoryHead] = Gyro[Axis];
		View.AccelHistory[Axis][View.HistoryHead] = Accel[Axis];
	}

	// Report rate, measured over half-second windows
	View.RateTimer += DeltaSeconds;
	if (View.RateTimer >= 0.5f)
	{
		View.PacketRateHz = static_cast<float>(State.PacketCount - View.RatePacketsAtStart) / View.RateTimer;
		View.RatePacketsAtStart = State.PacketCount;
		View.RateTimer = 0.f;
	}

	// Shake detection on gravity-removed acceleration
	if (View.Shake.Update(State, DeltaSeconds, ShakeThresholdG))
	{
		View.ShakeCount += 1;
	}

	// Recenter: + or - (whichever the controller has), or automatically the first time.
	const uint32_t Pressed = State.ButtonsDown & ~View.PrevButtons;
	if ((Pressed & (Buttons::Plus | Buttons::Minus)) || (!View.PointerRef.bValid && State.bConnected && State.PacketCount > 30))
	{
		View.PointerRef = MakePointerReference(State);
		View.RelPointerX = 0.f;
		View.RelPointerY = 0.f;
	}
	View.PrevButtons = State.ButtonsDown;
}

// ------------------------------------------------------------------------------------------------

void HubUI::Draw(float DeltaSeconds)
{
	Time += DeltaSeconds;

	Manager.Update();
	const auto Devices = Manager.GetDevices();
	SyncViews(Devices);

	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(Viewport->WorkPos);
	ImGui::SetNextWindowSize(Viewport->WorkSize);
	ImGui::Begin("Joy Con HUB", nullptr,
		ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
		| ImGuiWindowFlags_NoBringToFrontOnFocus);

	const float LogHeight = ImGui::GetTextLineHeightWithSpacing() * 6.f;

	ImGui::BeginChild("DeviceList", ImVec2(270.f, -LogHeight), ImGuiChildFlags_Borders);
	DrawDeviceList(Devices);
	DrawFooter();
	ImGui::EndChild();

	ImGui::SameLine();

	ImGui::BeginChild("DevicePanel", ImVec2(0.f, -LogHeight), ImGuiChildFlags_Borders);
	std::shared_ptr<Device> Selected;
	for (const auto& Dev : Devices)
	{
		if (Dev->GetId() == SelectedId)
		{
			Selected = Dev;
		}
	}
	// Update every device's view (so recenter, shake counters etc. keep running), draw the selected one.
	for (const auto& Dev : Devices)
	{
		const JoyState State = Dev->GetState();
		DeviceView& View = Views[Dev->GetId()];
		UpdateViewFromState(View, State, DeltaSeconds);
		if (Dev == Selected)
		{
			DrawDevicePanel(*Dev, View, State, DeltaSeconds);
		}
	}
	if (!Selected)
	{
		ImGui::TextDisabled("No controller selected.");
		ImGui::Spacing();
		ImGui::TextWrapped("Joy-Con 1: pair it in your Bluetooth settings first "
			"(hold the sync button on the rail until the lights sweep). It shows up here within a second.");
		ImGui::TextWrapped("Joy-Con 2 / Pro Controller 2: don't pair it there. Just hold its SYNC button until the lights "
			"run, and it connects here by itself. Hold SYNC again each time you want to use it with this PC.");
		if (!Manager.IsSearchingForJoyCon2())
		{
			ImGui::TextColored(ImVec4(0.95f, 0.7f, 0.25f, 1.f), "Can't search for Joy-Con 2 right now. Is Bluetooth switched on?");
		}
#ifndef _WIN32
		ImGui::TextWrapped("Joy-Con 1 not showing up? Linux needs permission to open it: see README.txt.");
		if (Report.NeedsBluetoothFix())
		{
			ImGui::Spacing();
			ImGui::TextColored(ImVec4(0.95f, 0.7f, 0.25f, 1.f), "Joy-Con 2 dropping out? This PC's Bluetooth settings give up on controllers too quickly.");
			if (ImGui::Button("Fix it in Settings"))
			{
				Report.OpenSettings();
			}
		}
#endif
	}
	ImGui::EndChild();

	DrawLog();

	ImGui::End();
}

void HubUI::DrawDeviceList(const std::vector<std::shared_ptr<Device>>& Devices)
{
	ImGui::TextUnformatted("Controllers");
	ImGui::SameLine(ImGui::GetContentRegionAvail().x - 60.f);
	if (ImGui::SmallButton("Rescan"))
	{
		Manager.RescanNow();
		Log("Rescanning...");
	}
	ImGui::Separator();

	if (Devices.empty())
	{
		ImGui::TextDisabled("Waiting for controllers...");
		return;
	}

	int Index = 0;
	for (const auto& Dev : Devices)
	{
		ImGui::PushID(Index++);
		const JoyState State = Dev->GetState();
		const DeviceView& View = Views[Dev->GetId()];
		const bool bSelected = Dev->GetId() == SelectedId;

		char Label[128];
		std::snprintf(Label, sizeof(Label), "%s##dev", ToString(Dev->GetType()));
		if (ImGui::Selectable(Label, bSelected, 0, ImVec2(0.f, ImGui::GetTextLineHeight() * 2.6f)))
		{
			SelectedId = Dev->GetId();
		}

		// Second line inside the selectable
		const ImVec2 Min = ImGui::GetItemRectMin();
		ImDrawList* Draw = ImGui::GetWindowDrawList();
		const ImU32 StatusCol = Dev->GetStatus() == EDeviceStatus::Running ? ColGood
			: Dev->GetStatus() == EDeviceStatus::Connecting ? ColWarn : ColBad;
		char Line[128];
		if (Dev->GetStatus() == EDeviceStatus::Running)
		{
			std::snprintf(Line, sizeof(Line), State.bCharging ? "%.0f Hz  charging (%s)" : "%.0f Hz  battery %s", View.PacketRateHz,
				BatteryText(State.BatteryLevel));
		}
		else
		{
			std::snprintf(Line, sizeof(Line), "%s", ToString(Dev->GetStatus()));
		}
		Draw->AddCircleFilled(ImVec2(Min.x + 6.f, Min.y + ImGui::GetTextLineHeight() * 1.95f), 4.f, StatusCol);
		Draw->AddText(ImVec2(Min.x + 16.f, Min.y + ImGui::GetTextLineHeight() * 1.3f), ColDim, Line);

		const ImVec2 Max = ImGui::GetItemRectMax();
		const float CardSize = Max.y - Min.y - 4.f;
		const ImVec2 CardMin(Max.x - CardSize - 4.f, Min.y + 2.f);
		const float ArtHeight = CardSize * (ControllerArtWidth(Dev->GetType(), 1.f) > 1.f ? 0.62f : 0.82f);
		DrawControllerCard(Draw, CardMin, ImVec2(CardMin.x + CardSize, CardMin.y + CardSize), 4.f);
		DrawControllerArt(Draw, ImVec2(CardMin.x + (CardSize - ControllerArtWidth(Dev->GetType(), ArtHeight)) * 0.5f,
			CardMin.y + (CardSize - ArtHeight) * 0.5f), ArtHeight, Dev->GetType(), State.Colors, 0);
		ImGui::PopID();
	}
}

void HubUI::DrawDevicePanel(Device& Dev, DeviceView& View, const JoyState& State, float DeltaSeconds)
{
	ImGui::Text("%s", ToString(Dev.GetType()));
	ImGui::SameLine();
	ImGui::TextDisabled("  %s  |  %.0f reports/s  |  %llu IMU samples", ToString(Dev.GetStatus()),
		View.PacketRateHz, static_cast<unsigned long long>(State.ImuSampleCount));
	if (Dev.GetStatus() != EDeviceStatus::Running && !View.LastDetail.empty())
	{
		ImGui::TextColored(ImVec4(0.95f, 0.7f, 0.25f, 1.f), "%s", View.LastDetail.c_str());
	}
	ImGui::Separator();

	if (ImGui::BeginTabBar("Tabs"))
	{
		if (ImGui::BeginTabItem("Input"))
		{
			DrawInputTab(View, State);
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Motion"))
		{
			DrawMotionTab(Dev, View, State);
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Pointer"))
		{
			DrawPointerTab(View, State, DeltaSeconds);
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Rumble"))
		{
			DrawRumbleTab(Dev, View, DeltaSeconds);
			ImGui::EndTabItem();
		}
		else if (View.bRumbleWasActive)
		{
			// Leaving the tab always silences the controller.
			View.bRumbleContinuous = false;
			View.PulseRemaining = 0.f;
			Dev.SetRumble(RumbleParams{});
			View.bRumbleWasActive = false;
		}
		if (ImGui::BeginTabItem("Lights"))
		{
			DrawLightsTab(Dev, View);
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Mouse"))
		{
			DrawMouseTab(View, State);
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
}

// ------------------------------------------------------------------------------------------------
// Input
// ------------------------------------------------------------------------------------------------

void HubUI::DrawControllerPicture(const DeviceView& View, const JoyState& State)
{
	const float Line = ImGui::GetTextLineHeight();
	const float CardSize = Line * 16.f;
	const float Height = CardSize * (ControllerArtWidth(View.Type, 1.f) > 1.f ? 0.60f : 0.78f);
	const float PictureWidth = ControllerArtWidth(View.Type, Height);

	ImGui::BeginGroup();
	const ImVec2 Origin = ImGui::GetCursorScreenPos();
	ImGui::Dummy(ImVec2(CardSize, CardSize));
	DrawControllerCard(ImGui::GetWindowDrawList(), Origin, ImVec2(Origin.x + CardSize, Origin.y + CardSize), 8.f);
	DrawControllerArt(ImGui::GetWindowDrawList(), ImVec2(Origin.x + (CardSize - PictureWidth) * 0.5f, Origin.y + (CardSize - Height) * 0.5f),
		Height, View.Type, State.Colors, State.ButtonsDown);

	auto Swatch = [&](const char* Label, const Color3& Color, const char* Name)
	{
		const ImVec2 P = ImGui::GetCursorScreenPos();
		ImGui::GetWindowDrawList()->AddRectFilled(P, ImVec2(P.x + Line, P.y + Line), ToImColor(Color), 3.f);
		ImGui::GetWindowDrawList()->AddRect(P, ImVec2(P.x + Line, P.y + Line), ColDim, 3.f);
		ImGui::Dummy(ImVec2(Line, Line));
		ImGui::SameLine();
		ImGui::Text("%s #%02X%02X%02X %s", Label, Color.R, Color.G, Color.B, Name ? Name : "");
	};
	if (State.Colors.bValid)
	{
		Swatch("Body", State.Colors.Body, IsSwitch2Controller(View.Type) ? nullptr : BodyColorName(State.Colors.Body));
		Swatch("Buttons", State.Colors.Buttons, nullptr);
		if (IsSwitch2Controller(View.Type))
		{
			Swatch("Accent", State.Colors.Accent, nullptr);
		}
	}
	else
	{
		ImGui::TextDisabled("No color stored");
	}
	ImGui::EndGroup();
}

void HubUI::DrawInputTab(DeviceView& View, const JoyState& State)
{
	DrawControllerPicture(View, State);
	ImGui::SameLine(0.f, 24.f);
	ImGui::BeginGroup();
	ImGui::SeparatorText("Buttons");
	const float CellWidth = 78.f;
	const int PerRow = std::max(1, static_cast<int>(ImGui::GetContentRegionAvail().x / (CellWidth + 6.f)));
	int Column = 0;
	for (int Bit = 0; Bit < Buttons::Count; ++Bit)
	{
		const uint32_t Mask = 1u << Bit;
		if (!ButtonApplies(View.Type, Mask))
		{
			continue;
		}
		const bool bDown = (State.ButtonsDown & Mask) != 0;
		ImGui::PushStyleColor(ImGuiCol_Button, bDown ? ImVec4(0.25f, 0.75f, 0.4f, 1.f) : ImVec4(0.2f, 0.2f, 0.24f, 1.f));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, bDown ? ImVec4(0.25f, 0.75f, 0.4f, 1.f) : ImVec4(0.2f, 0.2f, 0.24f, 1.f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, bDown ? ImVec4(0.25f, 0.75f, 0.4f, 1.f) : ImVec4(0.2f, 0.2f, 0.24f, 1.f));
		ImGui::Button(Buttons::Name(Bit), ImVec2(CellWidth, 0.f));
		ImGui::PopStyleColor(3);
		if (++Column < PerRow)
		{
			ImGui::SameLine();
		}
		else
		{
			Column = 0;
		}
	}
	if (Column != 0)
	{
		ImGui::NewLine();
	}
	ImGui::TextDisabled("Press + or - anywhere to recenter the pointer.");

	ImGui::SeparatorText("Sticks");
	ImGui::SliderFloat("Deadzone (display only)", &StickDeadzone, 0.f, 0.3f, "%.2f");

	auto DrawStick = [&](const char* Name, const StickState& Stick)
	{
		ImGui::BeginGroup();
		ImGui::TextUnformatted(Name);
		const float Size = 150.f;
		const ImVec2 Origin = ImGui::GetCursorScreenPos();
		ImGui::InvisibleButton(Name, ImVec2(Size, Size));
		ImDrawList* Draw = ImGui::GetWindowDrawList();
		const ImVec2 Center(Origin.x + Size * 0.5f, Origin.y + Size * 0.5f);
		const float Radius = Size * 0.45f;
		Draw->AddCircleFilled(Center, Radius, IM_COL32(35, 35, 42, 255), 48);
		Draw->AddCircle(Center, Radius, ColDim, 48);
		Draw->AddCircle(Center, Radius * StickDeadzone, IM_COL32(80, 80, 90, 255), 24);
		Draw->AddLine(ImVec2(Center.x - Radius, Center.y), ImVec2(Center.x + Radius, Center.y), IM_COL32(60, 60, 70, 255));
		Draw->AddLine(ImVec2(Center.x, Center.y - Radius), ImVec2(Center.x, Center.y + Radius), IM_COL32(60, 60, 70, 255));
		const float Magnitude = std::sqrt(Stick.X * Stick.X + Stick.Y * Stick.Y);
		const bool bInDeadzone = Magnitude < StickDeadzone;
		Draw->AddCircleFilled(ImVec2(Center.x + Stick.X * Radius, Center.y - Stick.Y * Radius), 7.f,
			bInDeadzone ? ColDim : ColGood);
		ImGui::Text("X % .3f  Y % .3f", Stick.X, Stick.Y);
		ImGui::TextDisabled("raw %4u, %4u", Stick.RawX, Stick.RawY);
		ImGui::EndGroup();
	};

	bool bAny = false;
	if (HasLeftStick(View.Type))
	{
		DrawStick("Left stick", State.LeftStick);
		bAny = true;
	}
	if (HasRightStick(View.Type))
	{
		if (bAny)
		{
			ImGui::SameLine(0.f, 40.f);
		}
		DrawStick("Right stick", State.RightStick);
	}
	ImGui::EndGroup();
}

// ------------------------------------------------------------------------------------------------
// Motion
// ------------------------------------------------------------------------------------------------

void HubUI::DrawMotionTab(Device& Dev, DeviceView& View, const JoyState& State)
{
	const float GraphWidth = std::max(200.f, ImGui::GetContentRegionAvail().x - 330.f);

	ImGui::BeginGroup();
	ImGui::SeparatorText("Gyro (deg/s, calibrated)");
	static const char* AxisNames[3] = { "X", "Y", "Z" };
	const float GyroValues[3] = { State.GyroDps.X, State.GyroDps.Y, State.GyroDps.Z };
	const float AccelValues[3] = { State.AccelG.X, State.AccelG.Y, State.AccelG.Z };
	for (int Axis = 0; Axis < 3; ++Axis)
	{
		char Overlay[48];
		std::snprintf(Overlay, sizeof(Overlay), "%s % 8.2f", AxisNames[Axis], GyroValues[Axis]);
		ImGui::PushStyleColor(ImGuiCol_PlotLines, ImGui::ColorConvertU32ToFloat4(ColAxis[Axis]));
		ImGui::PushID(Axis);
		ImGui::PlotLines("##gyro", View.GyroHistory[Axis].data(), HistorySize, (View.HistoryHead + 1) % HistorySize,
			Overlay, -400.f, 400.f, ImVec2(GraphWidth, 48.f));
		ImGui::PopID();
		ImGui::PopStyleColor();
	}

	ImGui::SeparatorText("Accelerometer (g, includes gravity)");
	for (int Axis = 0; Axis < 3; ++Axis)
	{
		char Overlay[48];
		std::snprintf(Overlay, sizeof(Overlay), "%s % 6.3f", AxisNames[Axis], AccelValues[Axis]);
		ImGui::PushStyleColor(ImGuiCol_PlotLines, ImGui::ColorConvertU32ToFloat4(ColAxis[Axis]));
		ImGui::PushID(10 + Axis);
		ImGui::PlotLines("##accel", View.AccelHistory[Axis].data(), HistorySize, (View.HistoryHead + 1) % HistorySize,
			Overlay, -3.f, 3.f, ImVec2(GraphWidth, 48.f));
		ImGui::PopID();
		ImGui::PopStyleColor();
	}

	ImGui::SeparatorText("Calibration");
	if (ImGui::Checkbox("Auto calibration (stillness + sensor fusion)", &View.bAutoCalibration))
	{
		Dev.SetAutoCalibration(View.bAutoCalibration);
	}
	ImGui::ProgressBar(State.CalibrationConfidence, ImVec2(GraphWidth * 0.6f, 0.f), "confidence");
	ImGui::SameLine();
	ImGui::TextColored(State.bSteady ? ImVec4(0.4f, 0.85f, 0.5f, 1.f) : ImVec4(0.6f, 0.6f, 0.65f, 1.f),
		State.bSteady ? "resting" : "moving");
	ImGui::TextDisabled("raw gyro % .2f % .2f % .2f  (bias = raw - calibrated)",
		State.RawGyroDps.X, State.RawGyroDps.Y, State.RawGyroDps.Z);
	if (ImGui::Button("Reset motion (orientation + calibration)"))
	{
		Dev.ResetMotion();
		View.PointerRef = {};
	}
	ImGui::TextDisabled("Tip: put the controller down for 2-3 s after connecting; confidence should climb.");
	ImGui::EndGroup();

	ImGui::SameLine();

	// Orientation view
	ImGui::BeginGroup();
	ImGui::SeparatorText("Orientation");
	const float Size = 300.f;
	const ImVec2 Origin = ImGui::GetCursorScreenPos();
	ImGui::InvisibleButton("orientation", ImVec2(Size, Size));
	ImDrawList* Draw = ImGui::GetWindowDrawList();
	Draw->AddRectFilled(Origin, ImVec2(Origin.x + Size, Origin.y + Size), IM_COL32(28, 28, 34, 255), 6.f);
	const ImVec2 Center(Origin.x + Size * 0.5f, Origin.y + Size * 0.55f);
	const float Scale = Size * 0.32f;

	// Box shaped like a Joy-Con in the shared frame: long along Z, thin along Y.
	const Vec3 HalfExtents{ 0.22f, 0.12f, 0.6f };
	Vec3 Corners[8];
	for (int I = 0; I < 8; ++I)
	{
		const Vec3 Local{ (I & 1) ? HalfExtents.X : -HalfExtents.X,
			(I & 2) ? HalfExtents.Y : -HalfExtents.Y,
			(I & 4) ? HalfExtents.Z : -HalfExtents.Z };
		Corners[I] = Rotate(State.Orientation, Local);
	}
	static const int Edges[12][2] = { {0,1},{2,3},{4,5},{6,7},{0,2},{1,3},{4,6},{5,7},{0,4},{1,5},{2,6},{3,7} };
	for (const auto& E : Edges)
	{
		Draw->AddLine(Project(Corners[E[0]], Center, Scale), Project(Corners[E[1]], Center, Scale), IM_COL32(200, 200, 210, 255), 1.5f);
	}
	// Face-button side (+Y) highlighted
	const ImVec2 Face[4] = { Project(Corners[2], Center, Scale), Project(Corners[3], Center, Scale),
		Project(Corners[7], Center, Scale), Project(Corners[6], Center, Scale) };
	Draw->AddQuadFilled(Face[0], Face[1], Face[2], Face[3],
		State.Colors.bValid ? ToImColor(State.Colors.Body, 170) : IM_COL32(90, 140, 240, 70));

	// Local axes
	for (int Axis = 0; Axis < 3; ++Axis)
	{
		const Vec3 Dir = Rotate(State.Orientation, Vec3{ Axis == 0 ? 0.9f : 0.f, Axis == 1 ? 0.9f : 0.f, Axis == 2 ? 0.9f : 0.f });
		const ImVec2 Tip = Project(Dir, Center, Scale);
		Draw->AddLine(Center, Tip, ColAxis[Axis], 2.f);
		Draw->AddText(Tip, ColAxis[Axis], AxisNames[Axis]);
	}
	// Pointing direction (-Z)
	const ImVec2 Aim = Project(Rotate(State.Orientation, Vec3{ 0.f, 0.f, -1.2f }), Center, Scale);
	Draw->AddLine(Center, Aim, ColWarn, 3.f);
	Draw->AddText(ImVec2(Aim.x + 4.f, Aim.y), ColWarn, "aim");

	ImGui::Text("gravity  % .2f % .2f % .2f", State.Gravity.X, State.Gravity.Y, State.Gravity.Z);
	ImGui::TextDisabled("filled face = buttons side, yellow = pointing axis");

	ImGui::SeparatorText("Shake (spin test)");
	const float Linear = Length(State.LinearAccelG);
	char ShakeText[48];
	std::snprintf(ShakeText, sizeof(ShakeText), "%.2f g", Linear);
	ImGui::ProgressBar(std::min(Linear / (ShakeThresholdG * 2.f), 1.f), ImVec2(Size, 0.f), ShakeText);
	ImGui::SetNextItemWidth(Size - 90.f);
	ImGui::SliderFloat("threshold", &ShakeThresholdG, 0.5f, 4.f, "%.2f g");
	if (View.Shake.IsShaking())
	{
		ImGui::TextColored(ImVec4(1.f, 0.85f, 0.3f, 1.f), "SPIN!  (%d)", View.ShakeCount);
	}
	else
	{
		ImGui::TextDisabled("shakes: %d", View.ShakeCount);
	}
	ImGui::EndGroup();
}

// ------------------------------------------------------------------------------------------------
// Pointer
// ------------------------------------------------------------------------------------------------

void HubUI::DrawPointerTab(DeviceView& View, const JoyState& State, float DeltaSeconds)
{
	ImGui::RadioButton("Absolute (orientation)", &PointerMode, 0);
	ImGui::SameLine();
	ImGui::RadioButton("Relative (player-space gyro)", &PointerMode, 1);
	ImGui::SameLine(0.f, 30.f);
	ImGui::Checkbox("Invert X", &bInvertPointerX);
	ImGui::SameLine();
	ImGui::Checkbox("Invert Y", &bInvertPointerY);

	ImGui::SetNextItemWidth(260.f);
	if (PointerMode == 0)
	{
		ImGui::SliderFloat("Degrees to screen edge", &PointerEdgeDegrees, 8.f, 60.f, "%.0f deg");
	}
	else
	{
		ImGui::SliderFloat("Pixels per degree", &RelativePixelsPerDegree, 2.f, 40.f, "%.1f");
	}
	ImGui::SameLine(0.f, 30.f);
	if (ImGui::Button("Recenter"))
	{
		View.PointerRef = MakePointerReference(State);
		View.RelPointerX = 0.f;
		View.RelPointerY = 0.f;
	}
	ImGui::SameLine();
	if (ImGui::Button("Reset stars"))
	{
		View.TargetLit.fill(false);
	}
	ImGui::TextDisabled("Hold the Joy-Con upright like a Wii Remote, aim at the middle of your screen, press + or - to recenter.");

	const ImVec2 Origin = ImGui::GetCursorScreenPos();
	const ImVec2 Avail = ImGui::GetContentRegionAvail();
	const ImVec2 Size(std::max(200.f, Avail.x), std::max(200.f, Avail.y));
	ImGui::InvisibleButton("canvas", Size);
	ImDrawList* Draw = ImGui::GetWindowDrawList();
	Draw->AddRectFilled(Origin, ImVec2(Origin.x + Size.x, Origin.y + Size.y), IM_COL32(14, 16, 34, 255), 6.f);
	const ImVec2 Center(Origin.x + Size.x * 0.5f, Origin.y + Size.y * 0.5f);
	Draw->AddLine(ImVec2(Center.x - 10.f, Center.y), ImVec2(Center.x + 10.f, Center.y), ColDim);
	Draw->AddLine(ImVec2(Center.x, Center.y - 10.f), ImVec2(Center.x, Center.y + 10.f), ColDim);

	// Pointer position in pixels from center
	float PxX = 0.f;
	float PxY = 0.f;
	bool bOnScreen = true;
	if (PointerMode == 0)
	{
		float TanX = 0.f;
		float TanY = 0.f;
		bOnScreen = ComputeAbsolutePointer(View.PointerRef, State, TanX, TanY);
		const float PixelsPerTan = (Size.x * 0.5f) / std::tan(PointerEdgeDegrees * Pi / 180.f);
		PxX = TanX * PixelsPerTan;
		PxY = -TanY * PixelsPerTan;
	}
	else
	{
		float YawDps = 0.f;
		float PitchDps = 0.f;
		ComputePlayerSpaceGyro(State, YawDps, PitchDps);
		View.RelPointerX += -YawDps * RelativePixelsPerDegree * DeltaSeconds;
		View.RelPointerY += -PitchDps * RelativePixelsPerDegree * DeltaSeconds;
		View.RelPointerX = std::clamp(View.RelPointerX, -Size.x * 0.5f, Size.x * 0.5f);
		View.RelPointerY = std::clamp(View.RelPointerY, -Size.y * 0.5f, Size.y * 0.5f);
		PxX = View.RelPointerX;
		PxY = View.RelPointerY;
	}
	if (bInvertPointerX) PxX = -PxX;
	if (bInvertPointerY) PxY = -PxY;

	const bool bInside = bOnScreen && std::abs(PxX) <= Size.x * 0.5f && std::abs(PxY) <= Size.y * 0.5f;
	const ImVec2 Pointer(Center.x + std::clamp(PxX, -Size.x * 0.5f, Size.x * 0.5f),
		Center.y + std::clamp(PxY, -Size.y * 0.5f, Size.y * 0.5f));

	// Star targets on a fixed ring: hover to collect (precision test).
	int Lit = 0;
	for (int I = 0; I < TargetCount; ++I)
	{
		const float Angle = (static_cast<float>(I) / TargetCount) * 2.f * Pi;
		const ImVec2 TargetPos(Center.x + std::cos(Angle) * Size.x * 0.33f, Center.y + std::sin(Angle) * Size.y * 0.33f);
		const float Radius = 16.f;
		const float Dx = Pointer.x - TargetPos.x;
		const float Dy = Pointer.y - TargetPos.y;
		if (bInside && Dx * Dx + Dy * Dy < Radius * Radius)
		{
			View.TargetLit[I] = true;
		}
		Lit += View.TargetLit[I] ? 1 : 0;
		Draw->AddNgonFilled(TargetPos, Radius, View.TargetLit[I] ? IM_COL32(255, 210, 70, 255) : IM_COL32(70, 80, 130, 255), 5);
	}

	const ImU32 PointerCol = bInside ? IM_COL32(120, 200, 255, 255) : ColBad;
	Draw->AddCircleFilled(Pointer, 9.f, PointerCol);
	Draw->AddCircle(Pointer, 14.f, PointerCol, 24, 2.f);

	char Info[160];
	std::snprintf(Info, sizeof(Info), "stars %d/%d   pointer %+.0f, %+.0f px%s", Lit, TargetCount, PxX, PxY,
		bOnScreen ? "" : "   (pointing away - recenter)");
	Draw->AddText(ImVec2(Origin.x + 10.f, Origin.y + 8.f), IM_COL32(200, 200, 210, 255), Info);
}

// ------------------------------------------------------------------------------------------------
// Rumble
// ------------------------------------------------------------------------------------------------

void HubUI::DrawRumbleTab(Device& Dev, DeviceView& View, float DeltaSeconds)
{
	ImGui::SeparatorText("HD Rumble");
	ImGui::SetNextItemWidth(320.f);
	ImGui::SliderFloat("High band frequency", &View.Rumble.HighFreqHz, 82.f, 1252.f, "%.0f Hz", ImGuiSliderFlags_Logarithmic);
	ImGui::SetNextItemWidth(320.f);
	ImGui::SliderFloat("High band amplitude", &View.Rumble.HighAmp, 0.f, MaxSafeRumbleAmp, "%.2f");
	ImGui::SetNextItemWidth(320.f);
	ImGui::SliderFloat("Low band frequency", &View.Rumble.LowFreqHz, 41.f, 626.f, "%.0f Hz", ImGuiSliderFlags_Logarithmic);
	ImGui::SetNextItemWidth(320.f);
	ImGui::SliderFloat("Low band amplitude", &View.Rumble.LowAmp, 0.f, MaxSafeRumbleAmp, "%.2f");

	ImGui::Spacing();
	ImGui::Button("Hold to rumble", ImVec2(160.f, 40.f));
	const bool bHeld = ImGui::IsItemActive();
	ImGui::SameLine();
	if (ImGui::Button("Pulse 150 ms", ImVec2(140.f, 40.f)))
	{
		View.PulseRemaining = 0.15f;
	}
	ImGui::SameLine();
	ImGui::Checkbox("Continuous", &View.bRumbleContinuous);

	ImGui::SeparatorText("Presets");
	auto Preset = [&](const char* Name, RumbleParams Params)
	{
		if (ImGui::Button(Name))
		{
			View.Rumble = Params;
			View.PulseRemaining = 0.2f;
		}
		ImGui::SameLine();
	};
	Preset("Tick", { 600.f, 0.35f, 300.f, 0.f });
	Preset("Thud", { 160.f, 0.f, 70.f, 0.7f });
	Preset("Buzz", { 900.f, 0.5f, 450.f, 0.3f });
	Preset("Star Bit", { 1100.f, 0.25f, 160.f, 0.f });
	ImGui::NewLine();

	View.PulseRemaining = std::max(0.f, View.PulseRemaining - DeltaSeconds);
	const bool bActive = bHeld || View.bRumbleContinuous || View.PulseRemaining > 0.f;
	const RumbleParams Wanted = bActive ? View.Rumble : RumbleParams{};

	const bool bChanged = Wanted.HighFreqHz != View.LastSentRumble.HighFreqHz || Wanted.HighAmp != View.LastSentRumble.HighAmp
		|| Wanted.LowFreqHz != View.LastSentRumble.LowFreqHz || Wanted.LowAmp != View.LastSentRumble.LowAmp;
	if (bChanged)
	{
		Dev.SetRumble(Wanted);
		View.LastSentRumble = Wanted;
	}
	View.bRumbleWasActive = bActive;

	ImGui::Spacing();
	ImGui::TextDisabled("Amplitude is capped at %.1f to protect the actuators. Leaving this tab stops rumble.", MaxSafeRumbleAmp);
}

// ------------------------------------------------------------------------------------------------
// Lights / Mouse / Log
// ------------------------------------------------------------------------------------------------

void HubUI::DrawLightsTab(Device& Dev, DeviceView& View)
{
	ImGui::SeparatorText("Player lights");
	bool bChanged = false;
	for (int I = 0; I < 4; ++I)
	{
		char Label[16];
		std::snprintf(Label, sizeof(Label), "LED %d", I + 1);
		bChanged |= ImGui::Checkbox(Label, &View.Lights[I]);
		if (I < 3)
		{
			ImGui::SameLine();
		}
	}
	if (bChanged)
	{
		uint8_t Mask = 0;
		for (int I = 0; I < 4; ++I)
		{
			Mask |= View.Lights[I] ? static_cast<uint8_t>(1u << I) : 0;
		}
		Dev.SetPlayerLights(Mask);
	}
	ImGui::TextDisabled("On connect the HUB lights LED N for the Nth controller.");
}

void HubUI::DrawMouseTab(DeviceView& View, const JoyState& State)
{
	ImGui::SeparatorText("Optical mouse sensor");
	if (!HasMouseSensor(View.Type))
	{
		ImGui::TextWrapped("Only Joy-Con 2 controllers have the mouse sensor.");
		return;
	}

	ImGui::SetNextItemWidth(260.f);
	ImGui::SliderFloat("Pixels per count", &MousePixelsPerCount, 0.02f, 2.f, "%.2f", ImGuiSliderFlags_Logarithmic);
	ImGui::SameLine(0.f, 30.f);
	if (ImGui::Button("Center"))
	{
		View.MouseX = 0.f;
		View.MouseY = 0.f;
	}
	ImGui::TextDisabled("Stand the Joy-Con on its rail side and slide it over the table.  counts X %lld  Y %lld",
		static_cast<long long>(State.MouseX), static_cast<long long>(State.MouseY));

	const ImVec2 Origin = ImGui::GetCursorScreenPos();
	const ImVec2 Avail = ImGui::GetContentRegionAvail();
	const ImVec2 Size(std::max(200.f, Avail.x), std::max(200.f, Avail.y));
	ImGui::InvisibleButton("mousepad", Size);

	if (View.MouseTabFrame != ImGui::GetFrameCount() - 1)
	{
		View.LastMouseX = State.MouseX; // tab was just opened: ignore what moved meanwhile
		View.LastMouseY = State.MouseY;
	}
	View.MouseTabFrame = ImGui::GetFrameCount();
	View.MouseX = std::clamp(View.MouseX + static_cast<float>(State.MouseX - View.LastMouseX) * MousePixelsPerCount, -Size.x * 0.5f, Size.x * 0.5f);
	View.MouseY = std::clamp(View.MouseY + static_cast<float>(State.MouseY - View.LastMouseY) * MousePixelsPerCount, -Size.y * 0.5f, Size.y * 0.5f);
	View.LastMouseX = State.MouseX;
	View.LastMouseY = State.MouseY;

	ImDrawList* Draw = ImGui::GetWindowDrawList();
	Draw->AddRectFilled(Origin, ImVec2(Origin.x + Size.x, Origin.y + Size.y), IM_COL32(14, 16, 34, 255), 6.f);
	Draw->AddCircleFilled(ImVec2(Origin.x + Size.x * 0.5f + View.MouseX, Origin.y + Size.y * 0.5f + View.MouseY), 9.f, ColGood);
}

void HubUI::DrawFooter()
{
	// Bottom of the controller list
	ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(),
		ImGui::GetWindowHeight() - ImGui::GetStyle().WindowPadding.y - ImGui::GetTextLineHeight()));
	if (ImGui::SmallButton("Settings"))
	{
		Report.OpenSettings();
	}
	ImGui::SameLine();
	if (ImGui::SmallButton("Licenses"))
	{
		ImGui::OpenPopup("Licenses##popup");
	}

	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(Viewport->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize(ImVec2(Viewport->WorkSize.x * 0.6f, Viewport->WorkSize.y * 0.8f));
	if (ImGui::BeginPopupModal("Licenses##popup", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove))
	{
		ImGui::TextWrapped("Joy Con HUB uses these free libraries.");
		ImGui::BeginChild("Text", ImVec2(0.f, -ImGui::GetFrameHeightWithSpacing()), ImGuiChildFlags_Borders);
		ImGui::PushTextWrapPos(0.f);
		for (const LicenseText& License : Licenses)
		{
			ImGui::SeparatorText(License.Name);
			ImGui::TextUnformatted(License.Text);
			ImGui::Spacing();
		}
		ImGui::PopTextWrapPos();
		ImGui::EndChild();
		if (ImGui::Button("Close") || ImGui::IsKeyPressed(ImGuiKey_Escape))
		{
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
}

void HubUI::DrawLog()
{
	ImGui::BeginChild("Log", ImVec2(0.f, 0.f), ImGuiChildFlags_Borders);
	for (const std::string& Line : LogLines)
	{
		ImGui::TextUnformatted(Line.c_str());
	}
	if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY())
	{
		ImGui::SetScrollHereY(1.f);
	}
	ImGui::EndChild();
}
