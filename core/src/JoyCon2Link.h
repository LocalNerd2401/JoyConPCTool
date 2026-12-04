// JoyConCore - the Bluetooth connection to one Switch 2 controller. Private to the core library.
// Only moves bytes: what they mean is up to JoyCon2Device. One implementation per system:
// JoyCon2LinkWindows.cpp and JoyCon2LinkLinux.cpp.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <memory>
#include <vector>

namespace JoyConCore
{
	namespace JoyCon2Uuid
	{
		inline constexpr char Service[] = "ab7de9be-89fe-49ad-828f-118f09df7fd0";
		inline constexpr char Input[] = "ab7de9be-89fe-49ad-828f-118f09df7fd2";
		inline constexpr char Command[] = "649d4ac9-8eb7-4e6c-af44-1ea54fe5f005";
		inline constexpr char Reply[] = "c765a961-d9d8-4d36-a20a-5315b111836a";
		inline constexpr char RumbleLeft[] = "289326cb-a471-485d-a8f4-240c14f18241";
		inline constexpr char RumbleRight[] = "fa19b0fb-cd1f-46a7-84a1-bbb09e00c149";
		inline constexpr char RumblePro[] = "cc483f51-9258-427d-a939-630c31f72b05";
	}

	// Every method is called from the device's I/O thread, and throws std::runtime_error when the
	// connection fails. bStop makes waiting give up early.
	class JoyCon2Link
	{
	public:
		using Clock = std::chrono::steady_clock;

		struct Report
		{
			std::vector<uint8_t> Bytes;
			Clock::time_point Arrival;
		};

		explicit JoyCon2Link(const std::atomic<bool>& bStop);
		~JoyCon2Link();

		void Connect(uint64_t Address);
		void EnableReplies();
		void EnableInput();

		// bWait = false hands the packet over without waiting for it to be sent.
		void SendCommand(const std::vector<uint8_t>& Packet, bool bWait = true);
		// False if none came in time.
		bool WaitReply(Clock::time_point Deadline, std::vector<uint8_t>& Out);

		// Does nothing if the controller has no rumble channel.
		void SendRumble(const std::vector<uint8_t>& Packet);
		// True while earlier rumble hasn't been sent yet.
		bool IsRumbleBusy() const;

		// Input reports since the last call, waiting briefly for the first one. Unread replies are dropped.
		// Returns false once the controller is gone.
		bool WaitReports(std::chrono::milliseconds Timeout, std::deque<Report>& Out);

	private:
		struct Impl;
		std::unique_ptr<Impl> Self;
	};
}
