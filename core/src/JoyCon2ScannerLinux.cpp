// Finds Switch 2 controllers on Linux. Listening needs bluetoothd (the system's Bluetooth service), which
// we talk to over D-Bus. Connecting doesn't: see JoyCon2LinkLinux.cpp.
#include "JoyCon2Scanner.h"

#include "JoyCon2Protocol.h"
#include "JoyConCore/Log.h"

#include <systemd/sd-bus.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <set>
#include <string>
#include <thread>

namespace JoyConCore
{
	namespace
	{
		constexpr uint16_t NintendoCompanyId = 0x0553;
		constexpr uint64_t CallTimeoutMicroseconds = 2'000'000;
		constexpr int MaxAdapters = 4;

		// Searching takes up the whole Bluetooth radio, and Linux drops a controller it hasn't heard for 0.42
		// seconds. So while one is connected, searches must stay well below that.
		using Clock = std::chrono::steady_clock;
		constexpr auto BriefSearch = std::chrono::milliseconds(200);
		constexpr auto BriefSearchInterval = std::chrono::seconds(2);
		constexpr auto CheckInterval = std::chrono::seconds(1);
		constexpr auto Tick = std::chrono::milliseconds(20);

		struct Heard
		{
			std::vector<JoyCon2Scanner::Found> List; // since the last TakeFound()
			std::set<uint64_t> Controllers;          // every controller so far, for the log
		};

		// ".../dev_AA_BB_CC_DD_EE_FF" -> 0xAABBCCDDEEFF, or 0 for anything else
		uint64_t AddressFromPath(const char* Path)
		{
			const char* Name = Path ? std::strstr(Path, "/dev_") : nullptr;
			if (!Name)
			{
				return 0;
			}
			std::string Hex(Name + 5);
			Hex.erase(std::remove(Hex.begin(), Hex.end(), '_'), Hex.end());
			return Hex.size() == 12 ? std::strtoull(Hex.c_str(), nullptr, 16) : 0;
		}

		// Other people's devices stay anonymous.
		std::string LogName(const Heard& H, uint64_t Address)
		{
			char Text[32] = "another device";
			if (H.Controllers.count(Address))
			{
				std::snprintf(Text, sizeof(Text), "controller %04X", static_cast<unsigned>(Address & 0xFFFF));
			}
			return Text;
		}

		void AddAdvertisement(Heard& H, uint64_t Address, const uint8_t* Data, size_t Size)
		{
			JoyCon2Protocol::Advertisement Ad;
			if (!Address || !JoyCon2Protocol::ParseAdvertisement(Data, Size, Ad) || Ad.bCallingConsole)
			{
				return;
			}
			H.Controllers.insert(Address);
			const bool bListed = std::any_of(H.List.begin(), H.List.end(),
				[&](const JoyCon2Scanner::Found& F) { return F.Address == Address; });
			if (!bListed)
			{
				H.List.push_back({ Address, Ad.Type });
			}
		}

		// Company ID -> bytes. Broken messages just end the loops.
		void ReadManufacturerData(sd_bus_message* M, uint64_t Address, Heard& H)
		{
			if (sd_bus_message_enter_container(M, 'v', "a{qv}") <= 0)
			{
				return;
			}
			sd_bus_message_enter_container(M, 'a', "{qv}");
			while (sd_bus_message_enter_container(M, 'e', "qv") > 0)
			{
				uint16_t Company = 0;
				const void* Data = nullptr;
				size_t Size = 0;
				sd_bus_message_read_basic(M, 'q', &Company);
				sd_bus_message_enter_container(M, 'v', "ay");
				if (sd_bus_message_read_array(M, 'y', &Data, &Size) >= 0 && Company == NintendoCompanyId)
				{
					AddAdvertisement(H, Address, static_cast<const uint8_t*>(Data), Size);
				}
				sd_bus_message_exit_container(M);
				sd_bus_message_exit_container(M);
			}
			sd_bus_message_exit_container(M);
			sd_bus_message_exit_container(M);
		}

		void ReadProperties(sd_bus_message* M, uint64_t Address, Heard& H, bool bLogChanges)
		{
			if (sd_bus_message_enter_container(M, 'a', "{sv}") <= 0)
			{
				return;
			}
			while (sd_bus_message_enter_container(M, 'e', "sv") > 0)
			{
				const char* Name = "";
				sd_bus_message_read_basic(M, 's', &Name);
				if (std::strcmp(Name, "ManufacturerData") == 0)
				{
					ReadManufacturerData(M, Address, H);
				}
				else if (bLogChanges && (std::strcmp(Name, "Connected") == 0 || std::strcmp(Name, "Discovering") == 0))
				{
					const bool bDevice = std::strcmp(Name, "Connected") == 0;
					int Value = 0;
					sd_bus_message_enter_container(M, 'v', "b");
					sd_bus_message_read_basic(M, 'b', &Value);
					sd_bus_message_exit_container(M);
					LogEvent("Bluetooth: " + (bDevice ? LogName(H, Address) + (Value ? " connected" : " disconnected")
						: std::string(Value ? "search on" : "search off")));
				}
				else
				{
					sd_bus_message_skip(M, "v");
				}
				sd_bus_message_exit_container(M);
			}
			sd_bus_message_exit_container(M);
		}

		// A device that was already known sent something.
		int OnPropertiesChanged(sd_bus_message* M, void* H, sd_bus_error*)
		{
			const char* Interface = nullptr;
			sd_bus_message_read_basic(M, 's', &Interface);
			ReadProperties(M, AddressFromPath(sd_bus_message_get_path(M)), *static_cast<Heard*>(H), true);
			return 0;
		}

		// A device was heard for the first time.
		int OnInterfacesAdded(sd_bus_message* M, void* H, sd_bus_error*)
		{
			const char* Path = nullptr;
			sd_bus_message_read_basic(M, 'o', &Path);
			const uint64_t Address = AddressFromPath(Path);
			if (sd_bus_message_enter_container(M, 'a', "{sa{sv}}") > 0)
			{
				while (sd_bus_message_enter_container(M, 'e', "sa{sv}") > 0)
				{
					const char* Interface = nullptr;
					sd_bus_message_read_basic(M, 's', &Interface);
					ReadProperties(M, Address, *static_cast<Heard*>(H), false);
					sd_bus_message_exit_container(M);
				}
				sd_bus_message_exit_container(M);
			}
			return 0;
		}

		// The system forgot a device, which also disconnects it.
		int OnInterfacesRemoved(sd_bus_message* M, void* H, sd_bus_error*)
		{
			const char* Path = nullptr;
			sd_bus_message_read_basic(M, 'o', &Path);
			const uint64_t Address = AddressFromPath(Path);
			if (static_cast<Heard*>(H)->Controllers.count(Address))
			{
				LogEvent("Bluetooth: " + LogName(*static_cast<Heard*>(H), Address) + " removed by the system");
			}
			return 0;
		}

		// Only newer systems say why.
		int OnDisconnected(sd_bus_message* M, void* H, sd_bus_error*)
		{
			const char* Reason = "";
			sd_bus_message_read_basic(M, 's', &Reason);
			LogEvent("Bluetooth: " + LogName(*static_cast<Heard*>(H), AddressFromPath(sd_bus_message_get_path(M))) + " disconnected, " + Reason);
			return 0;
		}
	}

	// Has its own thread, because brief searches need exact timing. Only that thread uses the bus.
	struct JoyCon2Scanner::Impl
	{
		std::atomic<ESearch> Search{ ESearch::Constant };
		std::atomic<bool> bAvailable{ true };
		std::atomic<bool> bStop{ false };
		std::mutex Mutex;
		Heard Devices; // guarded by Mutex

		sd_bus* Bus = nullptr;
		std::string Adapter; // the Bluetooth adapter that searches
		bool bSearching = false;
		std::thread Thread;

		Impl() : Thread([this] { Run(); }) {}

		~Impl()
		{
			bStop = true;
			Thread.join();
		}

		void Run()
		{
			Clock::time_point LastChange{};
			while (!bStop)
			{
				const ESearch Wanted = Search;
				const auto Elapsed = Clock::now() - LastChange;
				if (bSearching && (Wanted == ESearch::Off || (Wanted == ESearch::Brief && Elapsed >= BriefSearch)))
				{
					StopSearch();
					LastChange = Clock::now();
				}
				else if ((Wanted == ESearch::Constant && Elapsed >= CheckInterval)
					|| (Wanted == ESearch::Brief && !bSearching && Elapsed >= BriefSearchInterval))
				{
					bSearching = StartSearch();
					bAvailable = bSearching;
					LastChange = Clock::now();
				}
				Listen();
			}
			Close();
		}

		void Close()
		{
			Bus = sd_bus_flush_close_unref(Bus); // also ends the search
			Adapter.clear();
			bSearching = false;
		}

		bool Open()
		{
			return sd_bus_open_system(&Bus) >= 0
				&& sd_bus_set_method_call_timeout(Bus, CallTimeoutMicroseconds) >= 0
				&& sd_bus_match_signal(Bus, nullptr, "org.bluez", nullptr,
					"org.freedesktop.DBus.Properties", "PropertiesChanged", OnPropertiesChanged, &Devices) >= 0
				&& sd_bus_match_signal(Bus, nullptr, "org.bluez", nullptr,
					"org.freedesktop.DBus.ObjectManager", "InterfacesAdded", OnInterfacesAdded, &Devices) >= 0
				&& sd_bus_match_signal(Bus, nullptr, "org.bluez", nullptr,
					"org.freedesktop.DBus.ObjectManager", "InterfacesRemoved", OnInterfacesRemoved, &Devices) >= 0
				&& sd_bus_match_signal(Bus, nullptr, "org.bluez", nullptr,
					"org.bluez.Device1", "Disconnected", OnDisconnected, &Devices) >= 0;
		}

		// Delivers the waiting messages to the two functions above.
		void Listen()
		{
			if (!Bus)
			{
				std::this_thread::sleep_for(Tick);
				return;
			}
			sd_bus_wait(Bus, std::chrono::microseconds(Tick).count());
			int Result = 0;
			{
				std::lock_guard<std::mutex> Lock(Mutex);
				while ((Result = sd_bus_process(Bus, nullptr)) > 0) {}
			}
			if (Result < 0)
			{
				Close();
			}
		}

		// Also checks that a running search is still on: Bluetooth may have been switched off.
		bool StartSearch()
		{
			if (!Bus && !Open())
			{
				Close();
				return false;
			}
			if (!Adapter.empty() && StartSearch(Adapter))
			{
				return true;
			}
			Adapter.clear();
			bSearching = false;
			for (int Index = 0; Index < MaxAdapters; ++Index)
			{
				const std::string Path = "/org/bluez/hci" + std::to_string(Index);
				if (StartSearch(Path))
				{
					Adapter = Path;
					return true;
				}
			}
			return false;
		}

		// Asking again while it's already searching is harmless: bluetoothd answers "in progress".
		bool StartSearch(const std::string& Path)
		{
			if (!bSearching)
			{
				// Report every advertisement, not just the first, so a controller that comes back is noticed.
				sd_bus_call_method(Bus, "org.bluez", Path.c_str(), "org.bluez.Adapter1", "SetDiscoveryFilter", nullptr, nullptr,
					"a{sv}", 2, "Transport", "s", "le", "DuplicateData", "b", 1);
			}
			sd_bus_error Error = SD_BUS_ERROR_NULL;
			const int Result = sd_bus_call_method(Bus, "org.bluez", Path.c_str(), "org.bluez.Adapter1", "StartDiscovery", &Error, nullptr, "");
			const bool bStarted = Result >= 0 || sd_bus_error_has_name(&Error, "org.bluez.Error.InProgress");
			sd_bus_error_free(&Error);
			return bStarted;
		}

		void StopSearch()
		{
			if (sd_bus_call_method(Bus, "org.bluez", Adapter.c_str(), "org.bluez.Adapter1", "StopDiscovery", nullptr, nullptr, "") < 0)
			{
				Close(); // ends it for sure
			}
			bSearching = false;
		}
	};

	JoyCon2Scanner::JoyCon2Scanner()
		: Self(std::make_unique<Impl>())
	{
	}

	JoyCon2Scanner::~JoyCon2Scanner() = default;

	bool JoyCon2Scanner::EnsureRunning(ESearch Search)
	{
		Self->Search = Search;
		return Self->bAvailable;
	}

	std::vector<JoyCon2Scanner::Found> JoyCon2Scanner::TakeFound()
	{
		std::vector<Found> Result;
		std::lock_guard<std::mutex> Lock(Self->Mutex);
		Result.swap(Self->Devices.List);
		return Result;
	}
}
