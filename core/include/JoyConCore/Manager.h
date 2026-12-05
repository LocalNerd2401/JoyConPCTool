// JoyConCore - device discovery and lifetime.
#pragma once

#include "JoyConCore/Device.h"

#include <chrono>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace JoyConCore
{
	class JoyCon2Scanner;

	class Manager
	{
	public:
		Manager();
		~Manager();

		Manager(const Manager&) = delete;
		Manager& operator=(const Manager&) = delete;

		// Call once before anything else. Returns false (with a reason) if HID can't start.
		bool Initialize(std::string* OutError = nullptr);
		void Shutdown();

		// Call regularly (every frame is fine). Rescans for new controllers about once a
		// second and drops controllers that disconnected.
		void Update();
		void RescanNow();

		// Snapshot of current devices, in connection order.
		std::vector<std::shared_ptr<Device>> GetDevices() const;

		// False while Joy-Con 2 can't be found, usually because Bluetooth is off.
		bool IsSearchingForJoyCon2() const { return bSearchingForJoyCon2; }

		// Linux only: when off, the search for Joy-Con 2 ends once a controller is connected.
		void SetSearchWhileConnected(bool bEnabled) { bSearchWhileConnected = bEnabled; }

	private:
		void Rescan();
		bool ShouldConnect(const std::string& Id); // not connected already, and not waiting to retry
		void AddDevice(std::shared_ptr<Device> Dev);
		void PruneDead();
		uint8_t NextPlayerLights() const;

		bool bInitialized = false;
		bool bSearchingForJoyCon2 = false;
		bool bSearchWhileConnected = true;
		std::unique_ptr<JoyCon2Scanner> Scanner;
		mutable std::mutex DevicesMutex;
		std::vector<std::shared_ptr<Device>> Devices;

		using Clock = std::chrono::steady_clock;
		Clock::time_point LastScan{};
		std::map<std::string, Clock::time_point> RetryAfter; // failed paths -> earliest retry
	};
}
