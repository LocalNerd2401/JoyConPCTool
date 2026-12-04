#include "Updater.h"

#include "imgui.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <system_error>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace
{
	// Both are set by CMake. The release button on GitHub fills in the address.
	const std::string ReleasesUrl = JOYCONHUB_UPDATE_URL;
	const std::string CurrentVersion = JOYCONHUB_VERSION;

#ifdef _WIN32
	const char* const AppAsset = "JoyConHub.exe";
#else
	const char* const AppAsset = "JoyConHub-linux";
#endif

	fs::path FindExe()
	{
#ifdef _WIN32
		std::vector<wchar_t> Path(32768);
		GetModuleFileNameW(nullptr, Path.data(), static_cast<DWORD>(Path.size()));
		return Path.data();
#else
		std::error_code Error;
		return fs::read_symlink("/proc/self/exe", Error);
#endif
	}

	// curl is part of Windows 10/11 and nearly every Linux.
	std::string FindCurl()
	{
#ifdef _WIN32
		char Folder[MAX_PATH] = {};
		GetSystemDirectoryA(Folder, MAX_PATH);
		return std::string(Folder) + "\\curl.exe";
#else
		return "curl";
#endif
	}

	std::string ToUtf8(const fs::path& Path)
	{
		const std::u8string S = Path.u8string();
		return std::string(S.begin(), S.end());
	}

	fs::path WithSuffix(fs::path Path, const char* Suffix)
	{
		Path += Suffix;
		return Path;
	}
}

Updater::Updater()
{
	if (ReleasesUrl.empty())
	{
		return;
	}
	ExePath = FindExe();
	std::error_code Ignored;
	fs::remove(WithSuffix(ExePath, ".old"), Ignored); // left behind by the previous update
	StartDownload("latest.txt", "");
	Step = Process ? EStep::Checking : EStep::Idle;
}

Updater::~Updater()
{
	CancelDownload();
}

void Updater::StartDownload(const std::string& Asset, const std::string& ToFile)
{
	const std::string Curl = FindCurl();
	const std::string Url = ReleasesUrl + "/latest/download/" + Asset;
	std::vector<const char*> Args = { Curl.c_str(), "-fsSL", "--proto-redir", "=https", "--connect-timeout", "10",
		"--speed-limit", "1", "--speed-time", "30", Url.c_str() };
	if (!ToFile.empty())
	{
		Args.push_back("-o");
		Args.push_back(ToFile.c_str());
	}
	Args.push_back(nullptr);
	Text.clear();
	Process = SDL_CreateProcess(Args.data(), true);
}

bool Updater::PollDownload(bool& bOutSuccess)
{
	// Check for the end first, so nothing printed right before it is missed.
	int ExitCode = -1;
	const bool bEnded = SDL_WaitProcess(Process, false, &ExitCode);

	char Buffer[1024];
	SDL_IOStream* Output = SDL_GetProcessOutput(Process);
	while (const size_t Read = SDL_ReadIO(Output, Buffer, sizeof(Buffer)))
	{
		Text.append(Buffer, Read);
	}

	if (bEnded)
	{
		bOutSuccess = ExitCode == 0;
		SDL_DestroyProcess(Process);
		Process = nullptr;
	}
	return bEnded;
}

void Updater::CancelDownload()
{
	if (Process)
	{
		SDL_KillProcess(Process, true);
		SDL_DestroyProcess(Process);
		Process = nullptr;
	}
}

bool Updater::IsNewer()
{
	int New[3] = {};
	int Now[3] = {};
	if (std::sscanf(Text.c_str(), "%d.%d.%d", &New[0], &New[1], &New[2]) != 3)
	{
		return false;
	}
	std::sscanf(CurrentVersion.c_str(), "%d.%d.%d", &Now[0], &Now[1], &Now[2]);
	NewVersion = std::to_string(New[0]) + "." + std::to_string(New[1]) + "." + std::to_string(New[2]);

	// The rest is the release notes.
	const size_t LineEnd = Text.find('\n');
	Text = LineEnd == std::string::npos ? "" : Text.substr(LineEnd + 1);

	for (int Part = 0; Part < 3; ++Part)
	{
		if (New[Part] != Now[Part])
		{
			return New[Part] > Now[Part];
		}
	}
	return false;
}

// A running program can't be overwritten, but it can be renamed.
bool Updater::Install()
{
	const fs::path NewExe = WithSuffix(ExePath, ".new");
	const fs::path OldExe = WithSuffix(ExePath, ".old");
	std::error_code Error;
#ifndef _WIN32
	fs::permissions(NewExe, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec, fs::perm_options::add, Error);
#endif
	fs::rename(ExePath, OldExe, Error);
	if (Error)
	{
		return false;
	}
	fs::rename(NewExe, ExePath, Error);
	if (Error)
	{
		fs::rename(OldExe, ExePath, Error); // put the old version back
		return false;
	}
	return true;
}

void Updater::Restart()
{
	const std::string Exe = ToUtf8(ExePath);
	const char* Args[] = { Exe.c_str(), nullptr };
	SDL_DestroyProcess(SDL_CreateProcess(Args, false));
}

void Updater::Draw()
{
	bool bSuccess = false;
	if (Step == EStep::Checking && PollDownload(bSuccess))
	{
		Step = bSuccess && IsNewer() ? EStep::Offering : EStep::Idle; // no internet is no reason to bother anyone
	}
	else if (Step == EStep::Downloading && PollDownload(bSuccess))
	{
		Step = bSuccess && Install() ? EStep::Installed : EStep::Failed;
	}

	const bool bShow = Step == EStep::Offering || Step == EStep::Downloading || Step == EStep::Failed;
	if (!bShow)
	{
		return;
	}

	const char* Title = "Update available";
	if (!ImGui::IsPopupOpen(Title))
	{
		ImGui::OpenPopup(Title);
	}
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	if (!ImGui::BeginPopupModal(Title, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
	{
		return;
	}

	ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30.f);
	ImGui::Text("Joy Con HUB %s is out. You have %s.", NewVersion.c_str(), CurrentVersion.c_str());
	if (!Text.empty())
	{
		ImGui::Spacing();
		ImGui::TextUnformatted(Text.c_str());
	}
	ImGui::Spacing();

	bool bClose = false;
	if (Step == EStep::Downloading)
	{
		ImGui::TextDisabled("Downloading... The app restarts by itself.");
		bClose = ImGui::Button("Cancel");
	}
	else if (Step == EStep::Failed)
	{
		ImGui::TextUnformatted("The update couldn't be installed. You can download it yourself instead.");
		if (ImGui::Button("Open download page"))
		{
			SDL_OpenURL((ReleasesUrl + "/latest").c_str());
			bClose = true;
		}
		ImGui::SameLine();
		bClose |= ImGui::Button("Close");
	}
	else
	{
		if (ImGui::Button("Update now"))
		{
			const std::string Notes = Text;
			StartDownload(AppAsset, ToUtf8(WithSuffix(ExePath, ".new")));
			Text = Notes;
			Step = Process ? EStep::Downloading : EStep::Failed;
		}
		ImGui::SameLine();
		bClose = ImGui::Button("Later");
	}
	ImGui::PopTextWrapPos();

	if (bClose)
	{
		CancelDownload();
		Step = EStep::Idle;
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}
