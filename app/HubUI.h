// Joy Con HUB - test UI. Everything here is presentation; controller logic lives in JoyConCore.
#pragma once

#include "JoyConCore/Manager.h"
#include "JoyConCore/Pointer.h"
#include "JoyConCore/Shake.h"

#include <array>
#include <deque>
#include <map>
#include <string>

class Reporter;

class HubUI
{
public:
	HubUI(JoyConCore::Manager& InManager, Reporter& InReport);

	void Draw(float DeltaSeconds);

private:
	static constexpr int HistorySize = 240;
	static constexpr int TargetCount = 8;

	// UI-only, per-device data (graphs, pointer test, rumble controls).
	struct DeviceView
	{
		std::shared_ptr<JoyConCore::Device> Dev; // kept so the reason for a disconnect can still be read
		JoyConCore::EControllerType Type = JoyConCore::EControllerType::Unknown;
		JoyConCore::EDeviceStatus LastStatus = JoyConCore::EDeviceStatus::Connecting;
		std::string LastDetail;

		std::array<std::array<float, HistorySize>, 3> GyroHistory{};
		std::array<std::array<float, HistorySize>, 3> AccelHistory{};
		int HistoryHead = 0;

		uint64_t RatePacketsAtStart = 0;
		float RateTimer = 0.f;
		float PacketRateHz = 0.f;

		uint32_t PrevButtons = 0;

		JoyConCore::PointerReference PointerRef;
		float RelPointerX = 0.f; // relative mode, pixels from canvas center
		float RelPointerY = 0.f;
		std::array<bool, TargetCount> TargetLit{};

		JoyConCore::ShakeDetector Shake;
		int ShakeCount = 0;

		JoyConCore::RumbleParams Rumble{ 320.f, 0.4f, 160.f, 0.4f };
		bool bRumbleContinuous = false;
		float PulseRemaining = 0.f;
		bool bRumbleWasActive = false;
		JoyConCore::RumbleParams LastSentRumble;

		float MouseX = 0.f; // mouse test, pixels from canvas center
		float MouseY = 0.f;
		int64_t LastMouseX = 0;
		int64_t LastMouseY = 0;
		int MouseTabFrame = 0;

		bool Lights[4] = { false, false, false, false };
		bool bAutoCalibration = true;
	};

	void SyncViews(const std::vector<std::shared_ptr<JoyConCore::Device>>& Devices);
	void UpdateViewFromState(DeviceView& View, const JoyConCore::JoyState& State, float DeltaSeconds);

	void DrawDeviceList(const std::vector<std::shared_ptr<JoyConCore::Device>>& Devices);
	void DrawDevicePanel(JoyConCore::Device& Dev, DeviceView& View, const JoyConCore::JoyState& State, float DeltaSeconds);
	void DrawControllerPicture(const DeviceView& View, const JoyConCore::JoyState& State);
	void DrawInputTab(DeviceView& View, const JoyConCore::JoyState& State);
	void DrawMotionTab(JoyConCore::Device& Dev, DeviceView& View, const JoyConCore::JoyState& State);
	void DrawPointerTab(DeviceView& View, const JoyConCore::JoyState& State, float DeltaSeconds);
	void DrawRumbleTab(JoyConCore::Device& Dev, DeviceView& View, float DeltaSeconds);
	void DrawLightsTab(JoyConCore::Device& Dev, DeviceView& View);
	void DrawMouseTab(DeviceView& View, const JoyConCore::JoyState& State);
	void DrawFooter();
	void DrawLog();

	void Log(const std::string& Line);

	JoyConCore::Manager& Manager;
	Reporter& Report;
	std::map<std::string, DeviceView> Views;
	std::string SelectedId;
	std::deque<std::string> LogLines;
	double Time = 0.0;

	// Shared test settings
	int PointerMode = 0;          // 0 = absolute (orientation), 1 = relative (player-space gyro)
	float PointerEdgeDegrees = 25.f;
	float RelativePixelsPerDegree = 12.f;
	bool bInvertPointerX = false;
	bool bInvertPointerY = false;
	float ShakeThresholdG = 1.5f;
	float StickDeadzone = 0.08f;
	float MousePixelsPerCount = 0.3f;
};
