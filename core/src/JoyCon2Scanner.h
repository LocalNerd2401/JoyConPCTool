// JoyConCore - finds Switch 2 controllers in pairing mode over Bluetooth LE.
// Private to the core library.
#pragma once

#include "JoyConCore/Types.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace JoyConCore
{
	class JoyCon2Scanner
	{
	public:
		struct Found
		{
			uint64_t Address = 0;
			EControllerType Type = EControllerType::Unknown;
		};

		// Only Linux needs this: there, searching can cut off controllers that are already connected.
		enum class ESearch : uint8_t
		{
			Constant,
			Brief, // a moment every few seconds
			Off
		};

		JoyCon2Scanner();
		~JoyCon2Scanner();

		// Starts listening, or restarts it if the system stopped it (e.g. Bluetooth was switched off).
		// Returns false while Bluetooth LE isn't available.
		bool EnsureRunning(ESearch Search);

		// Controllers heard since the last call.
		std::vector<Found> TakeFound();

	private:
		struct Impl;
		std::unique_ptr<Impl> Self;
	};
}
