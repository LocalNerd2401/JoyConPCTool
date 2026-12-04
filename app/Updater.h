// Joy Con HUB - checks GitHub for a newer release and offers to install it.
// Only builds made by the GitHub release button look for updates. Builds from Visual Studio never do.
#pragma once

#include <filesystem>
#include <string>

struct SDL_Process;

class Updater
{
public:
	Updater(); // starts looking for an update
	~Updater();

	// Call every frame. Shows the pop-up when there is an update.
	void Draw();

	// True once the new version is in place. Close the app, then call Restart().
	bool WantsRestart() const { return Step == EStep::Installed; }
	void Restart();

private:
	enum class EStep
	{
		Idle,
		Checking,
		Offering,
		Downloading,
		Installed,
		Failed
	};

	void StartDownload(const std::string& Asset, const std::string& ToFile);
	bool PollDownload(bool& bOutSuccess); // true when it ended
	void CancelDownload();
	bool IsNewer();
	bool Install();

	EStep Step = EStep::Idle;
	SDL_Process* Process = nullptr;
	std::string Text;       // what the download printed: the version, then the release notes
	std::string NewVersion;
	std::filesystem::path ExePath;
};
