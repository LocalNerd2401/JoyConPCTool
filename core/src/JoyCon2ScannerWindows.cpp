#include "JoyCon2Scanner.h"

#include "JoyCon2Protocol.h"

#include <unknwn.h> // before the winrt headers, so they accept plain COM interfaces
#include <windows.devices.bluetooth.advertisement.h>

#include <winrt/Windows.Devices.Bluetooth.Advertisement.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.Streams.h>

#include <algorithm>
#include <mutex>

namespace JoyConCore
{
	using namespace winrt::Windows::Devices::Bluetooth::Advertisement;

	namespace
	{
		constexpr uint16_t NintendoCompanyId = 0x0553;

		// Shared with the Windows callback, which may still be running while the scanner is destroyed.
		struct FoundList
		{
			std::mutex Mutex;
			std::vector<JoyCon2Scanner::Found> Items;
		};

		// Start and Stop fail whenever Bluetooth is off, which is normal. These raw calls return an error code
		// instead of throwing, because Visual Studio pauses the app on every throw, even a handled one.
		using RawWatcher = ABI::Windows::Devices::Bluetooth::Advertisement::IBluetoothLEAdvertisementWatcher;

		void OnAdvertisement(FoundList& List, const BluetoothLEAdvertisementReceivedEventArgs& Args)
		{
			for (const auto& Section : Args.Advertisement().ManufacturerData())
			{
				if (Section.CompanyId() != NintendoCompanyId)
				{
					continue;
				}
				const auto Data = Section.Data();
				JoyCon2Protocol::Advertisement Ad;
				if (!JoyCon2Protocol::ParseAdvertisement(Data.data(), Data.Length(), Ad) || Ad.bCallingConsole)
				{
					continue;
				}

				const uint64_t Address = Args.BluetoothAddress();
				std::lock_guard<std::mutex> Lock(List.Mutex);
				const bool bListed = std::any_of(List.Items.begin(), List.Items.end(),
					[&](const JoyCon2Scanner::Found& F) { return F.Address == Address; });
				if (!bListed)
				{
					List.Items.push_back({ Address, Ad.Type });
				}
			}
		}
	}

	struct JoyCon2Scanner::Impl
	{
		std::shared_ptr<FoundList> List = std::make_shared<FoundList>();
		BluetoothLEAdvertisementWatcher Watcher{ nullptr };
		winrt::event_token Token{};

		void Close()
		{
			if (Watcher)
			{
				try
				{
					Watcher.Received(Token);
					Watcher.as<RawWatcher>()->Stop(); // fails if already stopped, which is fine
				}
				catch (const winrt::hresult_error&) {}
				Watcher = nullptr;
			}
		}
	};

	JoyCon2Scanner::JoyCon2Scanner()
		: Self(std::make_unique<Impl>())
	{
	}

	JoyCon2Scanner::~JoyCon2Scanner()
	{
		Self->Close();
	}

	bool JoyCon2Scanner::EnsureRunning(ESearch)
	{
		try
		{
			if (Self->Watcher)
			{
				const auto Status = Self->Watcher.Status();
				if (Status == BluetoothLEAdvertisementWatcherStatus::Started)
				{
					return true;
				}
				if (Status == BluetoothLEAdvertisementWatcherStatus::Created)
				{
					return false; // still starting
				}
				Self->Close();
			}

			Self->Watcher = BluetoothLEAdvertisementWatcher();
			Self->Watcher.ScanningMode(BluetoothLEScanningMode::Passive);
			Self->Token = Self->Watcher.Received([List = Self->List](const auto&, const BluetoothLEAdvertisementReceivedEventArgs& Args)
			{
				try
				{
					OnAdvertisement(*List, Args);
				}
				catch (const winrt::hresult_error&) {} // unreadable advertisement, another one follows
			});
			if (FAILED(Self->Watcher.as<RawWatcher>()->Start()))
			{
				Self->Close();
				return false; // Bluetooth is off, the next scan tries again
			}
			return Self->Watcher.Status() == BluetoothLEAdvertisementWatcherStatus::Started;
		}
		catch (const winrt::hresult_error&)
		{
			Self->Close();
			return false;
		}
	}

	std::vector<JoyCon2Scanner::Found> JoyCon2Scanner::TakeFound()
	{
		std::vector<Found> Result;
		std::lock_guard<std::mutex> Lock(Self->List->Mutex);
		Result.swap(Self->List->Items);
		return Result;
	}
}
