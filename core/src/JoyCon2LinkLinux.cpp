// Switch 2 controller connection on Linux, over a direct Bluetooth socket.
//
// The usual way (asking bluetoothd for the controller's channels) doesn't work: bluetoothd first looks for
// "secondary services", the controller never answers that, and the connection stalls. With our own socket
// bluetoothd stays out of it. It speaks ATT, the small protocol underneath every Bluetooth LE device.
// Never raise the socket's security level: that starts pairing, and the controller hangs up.
//
// References: Bluetooth Core Specification (Attribute Protocol), ndeadly/switch2_controller_research,
// novakpetya/bluez-switch2 (why the usual way fails)
#include "JoyCon2Link.h"

#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <string>
#include <thread>

namespace JoyConCore
{
	namespace
	{
		constexpr auto ConnectTimeout = std::chrono::seconds(15);
		constexpr auto AnswerTimeout = std::chrono::seconds(5);

		// From the Linux Bluetooth headers, so building doesn't need libbluetooth-dev.
		struct SocketAddress
		{
			sa_family_t Family;
			uint16_t Psm;
			uint8_t Address[6]; // lowest byte first
			uint16_t Channel;
			uint8_t AddressType;
		};
		static_assert(sizeof(SocketAddress) == 14);
		constexpr uint16_t AttChannel = 4;
		constexpr uint8_t PublicLeAddress = 1;

		// ATT message types
		enum : uint8_t
		{
			AttError = 0x01,
			AttMtuRequest = 0x02,
			AttReadByTypeRequest = 0x08,
			AttReadByTypeResponse = 0x09,
			AttWriteRequest = 0x12,
			AttWriteResponse = 0x13,
			AttNotification = 0x1B,
			AttIndication = 0x1D,
			AttConfirmation = 0x1E,
			AttWriteCommand = 0x52,
			AttCommandFlag = 0x40
		};
		constexpr uint16_t OfferedMtu = 512; // the default of 23 would cut input reports short

		uint8_t Low(uint16_t Value) { return static_cast<uint8_t>(Value & 0xFF); }
		uint8_t High(uint16_t Value) { return static_cast<uint8_t>(Value >> 8); }
		uint16_t ReadU16(const uint8_t* P) { return static_cast<uint16_t>(P[0] | (P[1] << 8)); }

		// Bluetooth sends IDs back to front.
		std::array<uint8_t, 16> UuidBytes(const char* Text)
		{
			std::string Hex(Text);
			Hex.erase(std::remove(Hex.begin(), Hex.end(), '-'), Hex.end());
			std::array<uint8_t, 16> Bytes{};
			for (size_t Index = 0; Index < Bytes.size(); ++Index)
			{
				Bytes[15 - Index] = static_cast<uint8_t>(std::stoi(Hex.substr(Index * 2, 2), nullptr, 16));
			}
			return Bytes;
		}
	}

	struct JoyCon2Link::Impl
	{
		explicit Impl(const std::atomic<bool>& bInStop) : bStop(bInStop) {}

		const std::atomic<bool>& bStop;
		int Socket = -1;
		bool bDisconnected = false;
		std::string LostReason; // in Linux's words, e.g. "Connection timed out"
		std::deque<Report> Reports;
		std::deque<std::vector<uint8_t>> Replies;
		std::vector<uint8_t> Answer; // to the request we're waiting on

		// Channel numbers, 0 = not found
		uint16_t Input = 0;
		uint16_t Command = 0;
		uint16_t Reply = 0;
		uint16_t Rumble = 0;

		~Impl()
		{
			if (Socket >= 0)
			{
				std::this_thread::sleep_for(std::chrono::milliseconds(60)); // closing drops packets that haven't left yet
				close(Socket);
			}
		}

		// Waits until the socket can be read (POLLIN) or written (POLLOUT).
		bool Wait(short Event, Clock::time_point Deadline) const
		{
			const auto Left = std::chrono::ceil<std::chrono::milliseconds>(Deadline - Clock::now()).count();
			pollfd Poll{ Socket, Event, 0 };
			return poll(&Poll, 1, static_cast<int>(std::max<long long>(Left, 0))) > 0;
		}

		void OpenSocket(uint64_t Address)
		{
			Socket = socket(AF_BLUETOOTH, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
			if (Socket < 0)
			{
				throw std::runtime_error(std::string("Bluetooth isn't available: ") + std::strerror(errno));
			}
			// A short queue, so rumble can't pile up and lag behind.
			const int QueueBytes = 4096;
			setsockopt(Socket, SOL_SOCKET, SO_SNDBUF, &QueueBytes, sizeof(QueueBytes));

			SocketAddress Local{};
			Local.Family = AF_BLUETOOTH;
			Local.Channel = AttChannel;
			Local.AddressType = PublicLeAddress;
			SocketAddress Remote = Local;
			for (int Index = 0; Index < 6; ++Index)
			{
				Remote.Address[Index] = static_cast<uint8_t>(Address >> (8 * Index));
			}

			int Error = 0;
			if (bind(Socket, reinterpret_cast<const sockaddr*>(&Local), sizeof(Local)) != 0
				|| (connect(Socket, reinterpret_cast<const sockaddr*>(&Remote), sizeof(Remote)) != 0 && errno != EINPROGRESS))
			{
				Error = errno;
			}
			else
			{
				const auto Deadline = Clock::now() + ConnectTimeout;
				while (!Wait(POLLOUT, std::min(Deadline, Clock::now() + std::chrono::milliseconds(100))))
				{
					if (bStop || Clock::now() > Deadline)
					{
						throw std::runtime_error(bStop ? "Stopped" : "Could not connect. Hold SYNC again");
					}
				}
				socklen_t Size = sizeof(Error);
				getsockopt(Socket, SOL_SOCKET, SO_ERROR, &Error, &Size);
			}
			if (Error != 0)
			{
				throw std::runtime_error(std::string("Could not connect, hold SYNC again: ") + std::strerror(Error));
			}
		}

		[[noreturn]] void ThrowLost(const char* Message) const
		{
			throw std::runtime_error(LostReason.empty() ? Message : std::string(Message) + " (" + LostReason + ")");
		}

		void Send(const std::vector<uint8_t>& Packet)
		{
			const auto Deadline = Clock::now() + AnswerTimeout;
			while (send(Socket, Packet.data(), Packet.size(), MSG_NOSIGNAL) < 0)
			{
				const int Error = errno;
				if ((Error != EAGAIN && Error != EINTR) || bStop || Clock::now() > Deadline)
				{
					LostReason = std::strerror(Error);
					ThrowLost("The Bluetooth connection was lost");
				}
				Wait(POLLOUT, Clock::now() + std::chrono::milliseconds(20));
			}
		}

		void Write(uint16_t Channel, const std::vector<uint8_t>& Bytes)
		{
			std::vector<uint8_t> Packet = { AttWriteCommand, Low(Channel), High(Channel) };
			Packet.insert(Packet.end(), Bytes.begin(), Bytes.end());
			Send(Packet);
		}

		// Reads everything that has arrived, waiting until the deadline if there's nothing yet.
		void Receive(Clock::time_point Deadline)
		{
			if (bDisconnected || !Wait(POLLIN, Deadline))
			{
				return;
			}
			uint8_t Buffer[1024];
			while (true)
			{
				const ssize_t Size = recv(Socket, Buffer, sizeof(Buffer), 0);
				if (Size > 0)
				{
					Handle(Buffer, static_cast<size_t>(Size));
				}
				else if (Size < 0 && errno == EINTR)
				{
					continue;
				}
				else
				{
					bDisconnected = Size == 0 || errno != EAGAIN;
					if (Size < 0 && bDisconnected)
					{
						LostReason = std::strerror(errno);
					}
					return;
				}
			}
		}

		void Handle(const uint8_t* Data, size_t Size)
		{
			const uint8_t Type = Data[0];
			if (Type == AttNotification || Type == AttIndication)
			{
				if (Type == AttIndication)
				{
					Send({ AttConfirmation });
				}
				const uint16_t Channel = Size >= 3 ? ReadU16(Data + 1) : 0;
				if (Channel != 0 && Channel == Input)
				{
					Reports.push_back({ std::vector<uint8_t>(Data + 3, Data + Size), Clock::now() });
				}
				else if (Channel != 0 && Channel == Reply)
				{
					Replies.emplace_back(Data + 3, Data + Size);
				}
			}
			else if (Type & 1)
			{
				Answer.assign(Data, Data + Size);
			}
			else if (!(Type & AttCommandFlag) && Type != AttConfirmation)
			{
				Send({ AttError, Type, 0, 0, 0x06 }); // the controller asked us something: "not supported"
			}
		}

		std::vector<uint8_t> Request(const std::vector<uint8_t>& Packet)
		{
			Answer.clear();
			Send(Packet);
			const auto Deadline = Clock::now() + AnswerTimeout;
			while (Answer.empty())
			{
				if (bDisconnected)
				{
					ThrowLost("The connection was lost during setup. Hold SYNC to try again");
				}
				if (bStop || Clock::now() > Deadline)
				{
					throw std::runtime_error(bStop ? "Stopped" : "The controller did not answer in time");
				}
				Receive(std::min(Deadline, Clock::now() + std::chrono::milliseconds(100)));
			}
			return Answer;
		}

		void FindChannels()
		{
			const auto InputUuid = UuidBytes(JoyCon2Uuid::Input);
			const auto CommandUuid = UuidBytes(JoyCon2Uuid::Command);
			const auto ReplyUuid = UuidBytes(JoyCon2Uuid::Reply);
			const std::array<uint8_t, 16> RumbleUuids[] = {
				UuidBytes(JoyCon2Uuid::RumbleLeft), UuidBytes(JoyCon2Uuid::RumbleRight), UuidBytes(JoyCon2Uuid::RumblePro)
			};

			// Each answer lists a few channels, so keep asking for the ones after the last.
			uint16_t Last = 0;
			while (Last < 0xFFFF)
			{
				const uint16_t First = static_cast<uint16_t>(Last + 1);
				const std::vector<uint8_t> List = Request({ AttReadByTypeRequest, Low(First), High(First), 0xFF, 0xFF, 0x03, 0x28 });
				const size_t EntrySize = List.size() > 1 ? List[1] : 0;
				if (List[0] != AttReadByTypeResponse || EntrySize < 7 || List.size() < 2 + EntrySize)
				{
					break; // an error here means the end of the list
				}
				for (size_t Offset = 2; Offset + EntrySize <= List.size(); Offset += EntrySize)
				{
					// Entry number (2), features (1), channel (2), ID (2 or 16)
					const uint8_t* Entry = List.data() + Offset;
					if (ReadU16(Entry) <= Last)
					{
						throw std::runtime_error("The controller sent a broken channel list");
					}
					Last = ReadU16(Entry);
					if (EntrySize != 21)
					{
						continue; // a standard channel, not one of Nintendo's
					}
					const uint16_t Channel = ReadU16(Entry + 3);
					auto Is = [&](const std::array<uint8_t, 16>& Uuid) { return std::equal(Uuid.begin(), Uuid.end(), Entry + 5); };
					if (Is(InputUuid)) Input = Channel;
					else if (Is(CommandUuid)) Command = Channel;
					else if (Is(ReplyUuid)) Reply = Channel;
					else if (std::any_of(std::begin(RumbleUuids), std::end(RumbleUuids), Is)) Rumble = Channel;
				}
			}
			if (!Input || !Command || !Reply)
			{
				throw std::runtime_error("The controller did not list its input channels");
			}
		}

		// The on/off switch of a channel always comes right after the channel itself.
		void Enable(uint16_t Channel, const char* Refused)
		{
			const uint16_t Switch = static_cast<uint16_t>(Channel + 1);
			if (Request({ AttWriteRequest, Low(Switch), High(Switch), 0x01, 0x00 })[0] != AttWriteResponse)
			{
				throw std::runtime_error(Refused);
			}
		}
	};

	JoyCon2Link::JoyCon2Link(const std::atomic<bool>& bStop)
		: Self(std::make_unique<Impl>(bStop))
	{
	}

	JoyCon2Link::~JoyCon2Link() = default;

	void JoyCon2Link::Connect(uint64_t Address)
	{
		Self->OpenSocket(Address);
		Self->Request({ AttMtuRequest, Low(OfferedMtu), High(OfferedMtu) });
		Self->FindChannels();
	}

	void JoyCon2Link::EnableReplies()
	{
		Self->Enable(Self->Reply, "The controller refused the command channel");
	}

	void JoyCon2Link::EnableInput()
	{
		Self->Enable(Self->Input, "The controller refused to send input");
	}

	void JoyCon2Link::SendCommand(const std::vector<uint8_t>& Packet, bool)
	{
		Self->Write(Self->Command, Packet);
	}

	bool JoyCon2Link::WaitReply(Clock::time_point Deadline, std::vector<uint8_t>& Out)
	{
		while (Self->Replies.empty())
		{
			if (Self->bDisconnected)
			{
				Self->ThrowLost("The connection was lost during setup. Hold SYNC to try again");
			}
			if (Clock::now() >= Deadline)
			{
				return false;
			}
			Self->Receive(Deadline);
		}
		Out = std::move(Self->Replies.front());
		Self->Replies.pop_front();
		return true;
	}

	void JoyCon2Link::SendRumble(const std::vector<uint8_t>& Packet)
	{
		if (Self->Rumble)
		{
			Self->Write(Self->Rumble, Packet);
		}
	}

	bool JoyCon2Link::IsRumbleBusy() const
	{
		return !Self->Wait(POLLOUT, Clock::now());
	}

	bool JoyCon2Link::WaitReports(std::chrono::milliseconds Timeout, std::deque<Report>& Out)
	{
		if (Self->Reports.empty())
		{
			Self->Receive(Clock::now() + Timeout);
		}
		Out.clear();
		Out.swap(Self->Reports);
		Self->Replies.clear();
		if (Self->bDisconnected)
		{
			Self->ThrowLost("Controller turned off or out of range");
		}
		return true;
	}
}
