// Joy Con HUB - remembers the settings, and records reports (with crashes) that help find problems.
#pragma once

#include "JoyConCore/Device.h"

#ifndef _WIN32
#include "BluetoothFix.h"
#endif

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

class Reporter
{
public:
	Reporter(); // starts recording if that's switched on
	~Reporter();

	Reporter(const Reporter&) = delete;
	Reporter& operator=(const Reporter&) = delete;

	// Call every frame, also while minimized. Writes what each controller does once a second.
	void Update(const std::vector<std::shared_ptr<JoyConCore::Device>>& Devices);

	// Call every frame. Shows the startup question and the settings.
	void Draw();
	void OpenSettings() { bShowSettings = true; }

	bool SearchWhileConnected() const { return Settings.bSearchWhileConnected; }

	// Linux only: true while the system's Bluetooth settings are likely to drop Joy-Con 2.
#ifdef _WIN32
	bool NeedsBluetoothFix() const { return false; }
#else
	bool NeedsBluetoothFix() const { return !Fix.IsApplied(); }
#endif

private:
	struct
	{
		bool bRecord = false;
		bool bAskAtStart = true;
		bool bSearchWhileConnected = true;
	} Settings;

	void LoadSettings();
	void SaveSettings() const;

	void StartRecording();
	void StopRecording(const char* LastLine);
	void Write(const std::string& Line);

	void DrawQuestion();
	void DrawSettings();

	std::filesystem::path Folder; // settings, and the reports folder
	std::filesystem::path ReportsFolder;

	std::mutex FileMutex; // controllers write from their own threads
	std::FILE* File = nullptr;

	struct Count
	{
		uint64_t Packets = 0;
		bool bSeen = false;
	};
	std::map<std::string, Count> Counts;
	std::chrono::steady_clock::time_point LastUpdate = std::chrono::steady_clock::now();

#ifndef _WIN32
	BluetoothFix Fix;
	bool bFixRunning = false;
#endif

	bool bShowQuestion = false;
	bool bDontAskAgain = false;
	bool bShowSettings = false;
};
