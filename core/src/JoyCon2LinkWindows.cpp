// Switch 2 controller connection through the Windows Bluetooth API (C++/WinRT).
#include "JoyCon2Link.h"

#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Devices.Bluetooth.GenericAttributeProfile.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.Streams.h>

#include <condition_variable>
#include <mutex>
#include <stdexcept>
#include <thread>

namespace JoyConCore
{
	using namespace winrt::Windows::Devices::Bluetooth;
	using namespace winrt::Windows::Devices::Bluetooth::GenericAttributeProfile;
	using winrt::Windows::Foundation::AsyncStatus;
	using winrt::Windows::Foundation::IAsyncOperation;

	namespace
	{
		constexpr auto OperationTimeout = std::chrono::seconds(10);

		winrt::Windows::Storage::Streams::IBuffer MakeBuffer(const std::vector<uint8_t>& Bytes)
		{
			winrt::Windows::Storage::Streams::DataWriter Writer;
			Writer.WriteBytes(Bytes);
			return Writer.DetachBuffer();
		}

		// What the Windows Bluetooth callbacks hand over to the I/O thread. They never touch the device itself.
		struct Inbox
		{
			std::mutex Mutex;
			std::condition_variable Changed;
			std::deque<JoyCon2Link::Report> Reports;
			std::deque<std::vector<uint8_t>> Replies;
			bool bDisconnected = false;
		};

		// Windows errors aren't std::exceptions, and only this file knows about them.
		template <typename F>
		auto Translate(F&& Work)
		{
			try
			{
				return Work();
			}
			catch (const winrt::hresult_error& Error)
			{
				throw std::runtime_error("Bluetooth error: " + winrt::to_string(Error.message()));
			}
		}
	}

	struct JoyCon2Link::Impl
	{
		explicit Impl(const std::atomic<bool>& bInStop) : bStop(bInStop) {}

		const std::atomic<bool>& bStop;
		std::shared_ptr<Inbox> Box = std::make_shared<Inbox>();

		BluetoothLEDevice Ble{ nullptr };
		GattDeviceService Service{ nullptr };
		BluetoothLEPreferredConnectionParametersRequest FastLink{ nullptr }; // the request ends when this is released
		GattCharacteristic Input{ nullptr };
		GattCharacteristic Command{ nullptr };
		GattCharacteristic Reply{ nullptr };
		GattCharacteristic Rumble{ nullptr };
		IAsyncOperation<GattCommunicationStatus> RumbleWrite{ nullptr };

		BluetoothLEDevice::ConnectionStatusChanged_revoker StatusRevoker;
		GattCharacteristic::ValueChanged_revoker InputRevoker;
		GattCharacteristic::ValueChanged_revoker ReplyRevoker;

		~Impl()
		{
			InputRevoker.revoke();
			ReplyRevoker.revoke();
			StatusRevoker.revoke();
			try
			{
				// Windows keeps the radio link open until both are closed.
				if (Service) Service.Close();
				if (Ble) Ble.Close();
			}
			catch (const winrt::hresult_error&) {} // link is already gone
		}

		// Waits for a Windows Bluetooth operation, but gives up when the app wants to close.
		template <typename T>
		T Await(const IAsyncOperation<T>& Operation) const
		{
			const auto Deadline = Clock::now() + OperationTimeout;
			while (Operation.Status() == AsyncStatus::Started)
			{
				if (bStop || Clock::now() > Deadline)
				{
					Operation.Cancel();
					throw std::runtime_error(bStop ? "Stopped" : "Bluetooth did not answer in time");
				}
				std::this_thread::sleep_for(std::chrono::milliseconds(2));
			}
			return Operation.GetResults();
		}

		void Enable(const GattCharacteristic& Channel, const char* Refused) const
		{
			const auto Notify = GattClientCharacteristicConfigurationDescriptorValue::Notify;
			if (Await(Channel.WriteClientCharacteristicConfigurationDescriptorAsync(Notify)) != GattCommunicationStatus::Success)
			{
				throw std::runtime_error(Refused);
			}
		}

		void Connect(uint64_t Address);
	};

	void JoyCon2Link::Impl::Connect(uint64_t Address)
	{
		Ble = Await(BluetoothLEDevice::FromBluetoothAddressAsync(Address));
		if (!Ble)
		{
			throw std::runtime_error("Windows could not open the controller");
		}

		// The first lookup is what makes Windows connect, and it often needs a few tries.
		const winrt::guid ServiceUuid{ JoyCon2Uuid::Service };
		for (int Attempt = 0; Attempt < 6 && !Service; ++Attempt)
		{
			const auto Result = Await(Ble.GetGattServicesForUuidAsync(ServiceUuid, BluetoothCacheMode::Uncached));
			if (Result.Status() == GattCommunicationStatus::Success && Result.Services().Size() > 0)
			{
				Service = Result.Services().GetAt(0);
			}
			else
			{
				std::this_thread::sleep_for(std::chrono::milliseconds(300));
			}
		}
		if (!Service)
		{
			throw std::runtime_error("Could not connect. Hold SYNC again, and remove the controller from Windows Bluetooth settings if it's listed there");
		}

		const winrt::guid InputUuid{ JoyCon2Uuid::Input };
		const winrt::guid CommandUuid{ JoyCon2Uuid::Command };
		const winrt::guid ReplyUuid{ JoyCon2Uuid::Reply };
		const winrt::guid RumbleLeftUuid{ JoyCon2Uuid::RumbleLeft };
		const winrt::guid RumbleRightUuid{ JoyCon2Uuid::RumbleRight };
		const winrt::guid RumbleProUuid{ JoyCon2Uuid::RumblePro };
		const auto Found = Await(Service.GetCharacteristicsAsync(BluetoothCacheMode::Uncached));
		for (const auto& Item : Found.Characteristics())
		{
			const winrt::guid Uuid = Item.Uuid();
			if (Uuid == InputUuid) Input = Item;
			else if (Uuid == CommandUuid) Command = Item;
			else if (Uuid == ReplyUuid) Reply = Item;
			else if (Uuid == RumbleLeftUuid || Uuid == RumbleRightUuid || Uuid == RumbleProUuid) Rumble = Item;
		}
		if (!Input || !Command || !Reply)
		{
			throw std::runtime_error("The controller did not list its input channels");
		}

		// Windows' default is about 16 reports a second. Windows 11 can ask for a much faster link.
		try
		{
			FastLink = Ble.RequestPreferredConnectionParameters(BluetoothLEPreferredConnectionParameters::ThroughputOptimized());
		}
		catch (const winrt::hresult_error&) {} // Windows 10: stays slow but works

		StatusRevoker = Ble.ConnectionStatusChanged(winrt::auto_revoke, [Box = Box](const BluetoothLEDevice& Device, const auto&)
		{
			if (Device.ConnectionStatus() == BluetoothConnectionStatus::Disconnected)
			{
				std::lock_guard<std::mutex> Lock(Box->Mutex);
				Box->bDisconnected = true;
				Box->Changed.notify_all();
			}
		});
		ReplyRevoker = Reply.ValueChanged(winrt::auto_revoke, [Box = Box](const auto&, const GattValueChangedEventArgs& Args)
		{
			const auto Value = Args.CharacteristicValue();
			std::lock_guard<std::mutex> Lock(Box->Mutex);
			Box->Replies.emplace_back(Value.data(), Value.data() + Value.Length());
			Box->Changed.notify_all();
		});
		InputRevoker = Input.ValueChanged(winrt::auto_revoke, [Box = Box](const auto&, const GattValueChangedEventArgs& Args)
		{
			const auto Value = Args.CharacteristicValue();
			Report Item{ std::vector<uint8_t>(Value.data(), Value.data() + Value.Length()), Clock::now() };
			std::lock_guard<std::mutex> Lock(Box->Mutex);
			Box->Reports.push_back(std::move(Item));
			Box->Changed.notify_all();
		});
	}

	JoyCon2Link::JoyCon2Link(const std::atomic<bool>& bStop)
	{
		Translate([] { winrt::init_apartment(winrt::apartment_type::multi_threaded); });
		Self = std::make_unique<Impl>(bStop);
	}

	JoyCon2Link::~JoyCon2Link()
	{
		Self.reset(); // the Bluetooth objects must go before the apartment
		winrt::uninit_apartment();
	}

	void JoyCon2Link::Connect(uint64_t Address)
	{
		Translate([&] { Self->Connect(Address); });
	}

	void JoyCon2Link::EnableReplies()
	{
		Translate([&] { Self->Enable(Self->Reply, "The controller refused the command channel"); });
	}

	void JoyCon2Link::EnableInput()
	{
		Translate([&] { Self->Enable(Self->Input, "The controller refused to send input"); });
	}

	void JoyCon2Link::SendCommand(const std::vector<uint8_t>& Packet, bool bWait)
	{
		Translate([&]
		{
			const auto Write = Self->Command.WriteValueAsync(MakeBuffer(Packet), GattWriteOption::WriteWithoutResponse);
			if (bWait)
			{
				Self->Await(Write);
			}
		});
	}

	bool JoyCon2Link::WaitReply(Clock::time_point Deadline, std::vector<uint8_t>& Out)
	{
		Inbox& Box = *Self->Box;
		std::unique_lock<std::mutex> Lock(Box.Mutex);
		Box.Changed.wait_until(Lock, Deadline, [&] { return !Box.Replies.empty() || Box.bDisconnected; });
		if (!Box.Replies.empty())
		{
			Out = std::move(Box.Replies.front());
			Box.Replies.pop_front();
			return true;
		}
		if (Box.bDisconnected)
		{
			throw std::runtime_error("The controller hung up during setup. Hold SYNC to try again");
		}
		return false;
	}

	void JoyCon2Link::SendRumble(const std::vector<uint8_t>& Packet)
	{
		if (Self->Rumble)
		{
			Translate([&] { Self->RumbleWrite = Self->Rumble.WriteValueAsync(MakeBuffer(Packet), GattWriteOption::WriteWithoutResponse); });
		}
	}

	bool JoyCon2Link::IsRumbleBusy() const
	{
		return Translate([&] { return Self->RumbleWrite && Self->RumbleWrite.Status() == AsyncStatus::Started; });
	}

	bool JoyCon2Link::WaitReports(std::chrono::milliseconds Timeout, std::deque<Report>& Out)
	{
		Inbox& Box = *Self->Box;
		Out.clear();
		std::unique_lock<std::mutex> Lock(Box.Mutex);
		Box.Changed.wait_for(Lock, Timeout, [&] { return !Box.Reports.empty() || Box.bDisconnected; });
		Out.swap(Box.Reports);
		Box.Replies.clear();
		return !Box.bDisconnected;
	}
}
