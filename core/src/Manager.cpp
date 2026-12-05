#include "JoyConCore/Manager.h"

#include "JoyCon1Device.h"
#include "JoyCon2Device.h"
#include "JoyCon2Scanner.h"
#include <hidapi.h>

#include <algorithm>

namespace JoyConCore
{
	namespace
	{
		constexpr unsigned short NintendoVendorId = 0x057E;
		constexpr auto ScanInterval = std::chrono::seconds(1);
		constexpr auto FailedRetryDelay = std::chrono::seconds(3);

		EControllerType TypeFromProductId(unsigned short ProductId)
		{
			switch (ProductId)
			{
			case 0x2006: return EControllerType::JoyCon1Left;
			case 0x2007: return EControllerType::JoyCon1Right;
			case 0x2009: return EControllerType::ProController1;
			default:     return EControllerType::Unknown;
			}
		}
	}

	Manager::Manager() = default;

	Manager::~Manager()
	{
		Shutdown();
	}

	bool Manager::Initialize(std::string* OutError)
	{
		if (bInitialized)
		{
			return true;
		}
		if (hid_init() != 0)
		{
			if (OutError)
			{
				*OutError = "hid_init failed";
			}
			return false;
		}
		Scanner = std::make_unique<JoyCon2Scanner>();
		bInitialized = true;
		LastScan = Clock::time_point{}; // scan on the first Update()
		return true;
	}

	void Manager::Shutdown()
	{
		if (!bInitialized)
		{
			return;
		}

		Scanner.reset();

		std::vector<std::shared_ptr<Device>> ToStop;
		{
			std::lock_guard<std::mutex> Lock(DevicesMutex);
			ToStop.swap(Devices);
		}
		for (auto& Dev : ToStop)
		{
			Dev->Stop();
		}

		hid_exit();
		bInitialized = false;
	}

	void Manager::Update()
	{
		if (!bInitialized)
		{
			return;
		}
		PruneDead();
		if (Clock::now() - LastScan >= ScanInterval)
		{
			Rescan();
		}
	}

	void Manager::RescanNow()
	{
		if (bInitialized)
		{
			RetryAfter.clear();
			Rescan();
		}
	}

	std::vector<std::shared_ptr<Device>> Manager::GetDevices() const
	{
		std::lock_guard<std::mutex> Lock(DevicesMutex);
		return Devices;
	}

	void Manager::PruneDead()
	{
		std::vector<std::shared_ptr<Device>> Dead;
		{
			std::lock_guard<std::mutex> Lock(DevicesMutex);
			auto It = std::remove_if(Devices.begin(), Devices.end(), [&](const std::shared_ptr<Device>& Dev)
			{
				const EDeviceStatus S = Dev->GetStatus();
				if (S == EDeviceStatus::Disconnected || S == EDeviceStatus::Failed)
				{
					Dead.push_back(Dev);
					return true;
				}
				return false;
			});
			Devices.erase(It, Devices.end());
		}

		for (auto& Dev : Dead)
		{
			if (Dev->GetStatus() == EDeviceStatus::Failed)
			{
				RetryAfter[Dev->GetId()] = Clock::now() + FailedRetryDelay;
			}
			Dev->Stop();
		}
	}

	uint8_t Manager::NextPlayerLights() const
	{
		// Derived from the device count: the Nth controller lights LED N (1..4), like the Switch.
		size_t Count = 0;
		{
			std::lock_guard<std::mutex> Lock(DevicesMutex);
			Count = Devices.size();
		}
		return static_cast<uint8_t>(1u << std::min<size_t>(Count, 3));
	}

	bool Manager::ShouldConnect(const std::string& Id)
	{
		{
			std::lock_guard<std::mutex> Lock(DevicesMutex);
			const bool bKnown = std::any_of(Devices.begin(), Devices.end(),
				[&](const std::shared_ptr<Device>& Dev) { return Dev->GetId() == Id; });
			if (bKnown)
			{
				return false;
			}
		}

		auto Retry = RetryAfter.find(Id);
		if (Retry != RetryAfter.end())
		{
			if (Clock::now() < Retry->second)
			{
				return false;
			}
			RetryAfter.erase(Retry);
		}
		return true;
	}

	void Manager::AddDevice(std::shared_ptr<Device> Dev)
	{
		std::lock_guard<std::mutex> Lock(DevicesMutex);
		Devices.push_back(std::move(Dev));
	}

	void Manager::Rescan()
	{
		LastScan = Clock::now();

		// Joy-Con 1 / Pro Controller 1: paired in the system, show up as HID devices.
		hid_device_info* List = hid_enumerate(NintendoVendorId, 0);
		for (hid_device_info* Info = List; Info; Info = Info->next)
		{
			const EControllerType Type = TypeFromProductId(Info->product_id);
			if (Type == EControllerType::Unknown || !Info->path || !ShouldConnect(Info->path))
			{
				continue;
			}
			auto Dev = std::make_shared<JoyCon1Device>(Info->path, Type, NextPlayerLights());
			Dev->Start();
			AddDevice(std::move(Dev));
		}
		hid_free_enumeration(List);

		// Joy-Con 2 / Pro Controller 2: heard over Bluetooth LE while in pairing mode.
		for (const JoyCon2Scanner::Found& Found : Scanner->TakeFound())
		{
			if (!ShouldConnect(JoyCon2Device::MakeId(Found.Address)))
			{
				continue;
			}
			auto Dev = std::make_shared<JoyCon2Device>(Found.Address, Found.Type, NextPlayerLights());
			Dev->Start();
			AddDevice(std::move(Dev));
		}

		auto Search = JoyCon2Scanner::ESearch::Constant;
		for (const auto& Dev : GetDevices())
		{
			if (Dev->GetStatus() == EDeviceStatus::Connecting)
			{
				Search = JoyCon2Scanner::ESearch::Off;
				break;
			}
			Search = bSearchWhileConnected ? JoyCon2Scanner::ESearch::Brief : JoyCon2Scanner::ESearch::Off;
		}
		bSearchingForJoyCon2 = Scanner->EnsureRunning(Search);
	}
}
