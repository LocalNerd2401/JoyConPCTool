// Joy Con HUB - Linux only: switches the system's Bluetooth to settings that keep Joy-Con 2 connected.
//
// Linux hangs up on a controller it hasn't heard for 0.42 seconds, and uses a slow connection. A short
// radio hiccup is enough to lose the controller. Windows waits a few seconds. This sets a fast connection
// and a 3-second wait in /etc/bluetooth/main.conf, which needs the user's password.
#pragma once

#include <string>

struct SDL_Process;

class BluetoothFix
{
public:
	BluetoothFix(); // reads the current settings
	~BluetoothFix();

	BluetoothFix(const BluetoothFix&) = delete;
	BluetoothFix& operator=(const BluetoothFix&) = delete;

	// Asks for the password, changes the settings and restarts Bluetooth.
	void Apply();
	// Call every frame while it may be running.
	void Update();

	bool IsApplied() const { return bApplied; }
	bool IsBusy() const { return Process != nullptr; }
	// How things stand, for the settings page and the report.
	const std::string& GetStatus() const { return Status; }

private:
	void Read();

	SDL_Process* Process = nullptr;
	bool bApplied = false;
	std::string Status;
};
