#include "Reporter.h"

#include "CrashCatcher.h"
#include "JoyConCore/Log.h"

#include "imgui.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <fstream>
#include <system_error>

using namespace JoyConCore;
namespace fs = std::filesystem;

namespace
{
	constexpr size_t MaxReports = 20;

	std::string ToUtf8(const fs::path& Path)
	{
		const std::u8string S = Path.u8string();
		return std::string(S.begin(), S.end());
	}

	std::string TimeText(const char* Format)
	{
		SDL_Time Now = 0;
		SDL_DateTime T{};
		SDL_GetCurrentTime(&Now);
		SDL_TimeToDateTime(Now, &T, true);
		char Text[64];
		std::snprintf(Text, sizeof(Text), Format, T.year, T.month, T.day, T.hour, T.minute, T.second, T.nanosecond / 1000000);
		return Text;
	}

	// Which system and Bluetooth chip this is. No names or addresses.
	// Bluetooth: how the system's Bluetooth is set up, on Linux.
	std::string SystemText(const std::string& Bluetooth)
	{
		std::string Text = std::string("System: ") + SDL_GetPlatform() + "\n";
#ifndef _WIN32
		std::string Line;
		for (std::ifstream In("/etc/os-release"); std::getline(In, Line);)
		{
			if (Line.rfind("PRETTY_NAME=", 0) == 0)
			{
				Text += Line + "\n";
			}
		}
		if (std::ifstream In("/proc/sys/kernel/osrelease"); std::getline(In, Line))
		{
			Text += "Kernel: " + Line + "\n";
		}
		for (std::ifstream In("/sys/class/bluetooth/hci0/device/uevent"); std::getline(In, Line);)
		{
			if (Line.rfind("DRIVER=", 0) == 0 || Line.rfind("PRODUCT=", 0) == 0)
			{
				Text += "Bluetooth " + Line + "\n";
			}
		}
		if (std::FILE* Pipe = popen("bluetoothctl --version 2>/dev/null", "r"))
		{
			char Version[64] = {};
			if (std::fgets(Version, sizeof(Version), Pipe))
			{
				Text += Version;
			}
			pclose(Pipe);
		}
		Text += Bluetooth + "\n";
#endif
		return Text;
	}
}

Reporter::Reporter()
{
	if (char* Path = SDL_GetPrefPath(nullptr, "JoyConHub"))
	{
		Folder = fs::path(reinterpret_cast<const char8_t*>(Path));
		SDL_free(Path);
	}
	ReportsFolder = Folder / "reports";
	LoadSettings();
	bShowQuestion = Settings.bAskAtStart && !Settings.bRecord;
	if (Settings.bRecord)
	{
		StartRecording();
	}
}

Reporter::~Reporter()
{
	StopRecording("Closed normally");
}

// ------------------------------------------------------------------------------------------------
// Settings
// ------------------------------------------------------------------------------------------------

void Reporter::LoadSettings()
{
	std::ifstream In(Folder / "settings.txt");
	std::string Name;
	for (bool bValue = false; In >> Name >> bValue;)
	{
		if (Name == "record") Settings.bRecord = bValue;
		else if (Name == "ask") Settings.bAskAtStart = bValue;
		else if (Name == "search") Settings.bSearchWhileConnected = bValue;
	}
}

void Reporter::SaveSettings() const
{
	std::ofstream Out(Folder / "settings.txt");
	Out << "record " << Settings.bRecord << "\nask " << Settings.bAskAtStart << "\nsearch " << Settings.bSearchWhileConnected << "\n";
}

// ------------------------------------------------------------------------------------------------
// Recording
// ------------------------------------------------------------------------------------------------

void Reporter::StartRecording()
{
	std::error_code Error;
	fs::create_directories(ReportsFolder, Error);

	// The names start with the date, so the oldest come first.
	std::vector<fs::path> Old;
	for (fs::directory_iterator It(ReportsFolder, Error), End; !Error && It != End; It.increment(Error))
	{
		if (It->path().extension() == ".txt")
		{
			Old.push_back(It->path());
		}
	}
	std::sort(Old.begin(), Old.end());
	for (size_t Index = 0; Index + MaxReports <= Old.size(); ++Index)
	{
		fs::remove(Old[Index], Error);
	}

	const fs::path Path = ReportsFolder / (TimeText("%04d-%02d-%02d %02d-%02d-%02d") + ".txt");
	{
		std::lock_guard<std::mutex> Lock(FileMutex);
#ifdef _WIN32
		File = _wfopen(Path.c_str(), L"ab");
#else
		File = std::fopen(Path.c_str(), "ab");
#endif
		if (!File)
		{
			return;
		}
	}
	SetCrashFile(File);
	Counts.clear();
#ifdef _WIN32
	const std::string Bluetooth;
#else
	const std::string Bluetooth = Fix.GetStatus();
#endif
	Write("Joy Con HUB " JOYCONHUB_VERSION "\n" + SystemText(Bluetooth) + "Search while connected: " + (Settings.bSearchWhileConnected ? "on" : "off"));
	SetLogSink([this](const std::string& Line) { Write(Line); });
}

void Reporter::StopRecording(const char* LastLine)
{
	SetLogSink(nullptr);
	Write(LastLine);
	SetCrashFile(nullptr);
	std::lock_guard<std::mutex> Lock(FileMutex);
	if (File)
	{
		std::fclose(File);
		File = nullptr;
	}
}

void Reporter::Write(const std::string& Line)
{
	std::lock_guard<std::mutex> Lock(FileMutex);
	if (File)
	{
		std::fprintf(File, "%s  %s\n", TimeText("%04d-%02d-%02d %02d:%02d:%02d.%03d").c_str() + 11, Line.c_str());
		std::fflush(File); // so it's all there after a crash
	}
}

void Reporter::Update(const std::vector<std::shared_ptr<Device>>& Devices)
{
#ifndef _WIN32
	Fix.Update();
	if (bFixRunning && !Fix.IsBusy())
	{
		bFixRunning = false;
		Write("Bluetooth settings changed by the app. " + Fix.GetStatus());
	}
#endif

	const auto Now = std::chrono::steady_clock::now();
	const float Seconds = std::chrono::duration<float>(Now - LastUpdate).count();
	if (!File || Seconds < 1.f)
	{
		return;
	}
	LastUpdate = Now;

	for (const auto& Dev : Devices)
	{
		const JoyState S = Dev->GetState();
		Count& Last = Counts[Dev->GetId()];
		if (S.bConnected && Last.bSeen && S.PacketCount >= Last.Packets)
		{
			char Line[320];
			std::snprintf(Line, sizeof(Line),
				"%s: %.0f reports/s, battery %d/4%s, buttons %06X, sticks %.2f %.2f %.2f %.2f, gyro %.0f %.0f %.0f, accel %.2f %.2f %.2f",
				ToString(Dev->GetType()), static_cast<float>(S.PacketCount - Last.Packets) / Seconds,
				static_cast<int>(S.BatteryLevel), S.bCharging ? " charging" : "", static_cast<unsigned>(S.ButtonsDown),
				S.LeftStick.X, S.LeftStick.Y, S.RightStick.X, S.RightStick.Y,
				S.GyroDps.X, S.GyroDps.Y, S.GyroDps.Z, S.AccelG.X, S.AccelG.Y, S.AccelG.Z);
			Write(Line);
		}
		Last = { S.PacketCount, true };
	}
}

// ------------------------------------------------------------------------------------------------
// Windows
// ------------------------------------------------------------------------------------------------

void Reporter::Draw()
{
	if (bShowQuestion)
	{
		DrawQuestion();
	}
	else if (bShowSettings)
	{
		DrawSettings();
	}
}

namespace
{
	// Waits for its turn: only one of these windows can be open, and an update comes first.
	bool BeginWindow(const char* Title)
	{
		if (!ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))
		{
			ImGui::OpenPopup(Title);
		}
		ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
		if (!ImGui::BeginPopupModal(Title, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
		{
			return false;
		}
		ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.f); // or checkboxes are hard to see
		ImGui::PushTextWrapPos(ImGui::GetFontSize() * 34.f);
		return true;
	}

	void EndWindow(bool bClose)
	{
		ImGui::PopTextWrapPos();
		ImGui::PopStyleVar();
		if (bClose)
		{
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
}

void Reporter::DrawQuestion()
{
	if (!BeginWindow("Help find problems?"))
	{
		return;
	}
	ImGui::TextUnformatted("Joy Con HUB can record reports: how your controllers are connected, what they send, and any crashes.");
	ImGui::Spacing();
	ImGui::TextUnformatted("They're saved in a folder on this PC. Nothing is sent by itself.");
	ImGui::Spacing();

	const bool bYes = ImGui::Button("Yes, record");
	ImGui::SameLine();
	const bool bNo = ImGui::Button("No");
	ImGui::SameLine();
	ImGui::Checkbox("Don't show this again", &bDontAskAgain);

	if (bYes)
	{
		Settings.bRecord = true;
		StartRecording();
	}
	if (bNo && bDontAskAgain)
	{
		Settings.bAskAtStart = false;
	}
	if (bYes || bNo)
	{
		bShowQuestion = false;
		SaveSettings();
	}
	EndWindow(bYes || bNo);
}

void Reporter::DrawSettings()
{
	if (!BeginWindow("Settings"))
	{
		return;
	}
	if (ImGui::Checkbox("Record reports to help find problems", &Settings.bRecord))
	{
		if (Settings.bRecord)
		{
			StartRecording();
		}
		else
		{
			StopRecording("Recording switched off");
		}
		SaveSettings();
	}
	if (Settings.bRecord && !File)
	{
		ImGui::TextColored(ImVec4(0.95f, 0.7f, 0.25f, 1.f), "Can't write to the reports folder.");
	}
	ImGui::TextDisabled("Connections, controller input and crashes. Nothing is sent by itself.");
	if (ImGui::Button("Open reports folder"))
	{
		std::error_code Error;
		fs::create_directories(ReportsFolder, Error);
		SDL_OpenURL(ToUtf8(ReportsFolder).c_str());
	}

	if (ImGui::Checkbox("Ask about reports when the app starts", &Settings.bAskAtStart))
	{
		SaveSettings();
	}

#ifndef _WIN32
	ImGui::Spacing();
	if (ImGui::Checkbox("Look for more Joy-Con 2 while one is connected", &Settings.bSearchWhileConnected))
	{
		Write(std::string("Search while connected: ") + (Settings.bSearchWhileConnected ? "on" : "off"));
		SaveSettings();
	}
	ImGui::TextDisabled("If a controller keeps disconnecting, try it with this off. You can only connect one then.");

	ImGui::SeparatorText("Bluetooth");
	if (Fix.IsApplied())
	{
		ImGui::TextUnformatted(Fix.GetStatus().c_str());
	}
	else
	{
		ImGui::TextColored(ImVec4(0.95f, 0.7f, 0.25f, 1.f), "%s", Fix.GetStatus().c_str());
	}
	if (Fix.IsBusy())
	{
		ImGui::TextDisabled("Waiting for your password...");
	}
	else if (!Fix.IsApplied())
	{
		ImGui::TextUnformatted("Linux hangs up on a controller it hasn't heard for less than half a second, so Joy-Con 2 often "
			"drop out. This makes Bluetooth faster and lets it wait 3 seconds, like Windows does.");
		if (ImGui::Button("Fix Bluetooth settings"))
		{
			Fix.Apply();
			bFixRunning = true;
		}
		ImGui::TextDisabled("Asks for your password, then restarts Bluetooth: your other Bluetooth devices reconnect by themselves, "
			"Joy-Con 2 need SYNC again. A copy of the old settings is kept next to them.");
	}
#endif

	ImGui::Spacing();
	const bool bClose = ImGui::Button("Close") || ImGui::IsKeyPressed(ImGuiKey_Escape);
	if (bClose)
	{
		bShowSettings = false;
	}
	EndWindow(bClose);
}
