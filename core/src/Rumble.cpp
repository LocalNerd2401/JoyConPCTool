// HD Rumble encoding. Algorithm from dekuNukem's Nintendo_Switch_Reverse_Engineering
// (rumble_data_table.md) as used by jc_toolkit.
#include "JoyConCore/Rumble.h"

#include <algorithm>
#include <cmath>

namespace JoyConCore
{
	namespace
	{
		uint8_t EncodeAmplitude(float Amp)
		{
			if (Amp <= 0.f)
			{
				return 0;
			}
			float Encoded;
			if (Amp > 0.23f)
			{
				Encoded = std::round(std::log2(Amp * 8.7f) * 32.f);
			}
			else if (Amp > 0.12f)
			{
				Encoded = std::round(std::log2(Amp * 17.f) * 16.f);
			}
			else
			{
				// Low range: codes 1..16 span roughly 0.01..0.12 on an exponential curve.
				// Approximated here (the exact table values differ slightly); fine for testing.
				const float Clamped = std::max(Amp, 0.01f);
				Encoded = std::round(1.f + std::log2(Clamped / 0.01f) * (15.f / std::log2(12.f)));
				Encoded = std::clamp(Encoded, 1.f, 16.f);
			}
			return static_cast<uint8_t>(std::clamp(Encoded, 0.f, 100.f));
		}

		uint8_t EncodeFrequency(float Hz)
		{
			return static_cast<uint8_t>(std::round(std::log2(Hz / 10.f) * 32.f));
		}
	}

	void EncodeJoyCon1Rumble(const RumbleParams& Params, uint8_t Out[4])
	{
		if (Params.IsSilent())
		{
			Out[0] = 0x00;
			Out[1] = 0x01;
			Out[2] = 0x40;
			Out[3] = 0x40;
			return;
		}

		const float HighFreq = std::clamp(Params.HighFreqHz, 81.75f, 1252.f);
		const float LowFreq = std::clamp(Params.LowFreqHz, 40.875f, 626.286f);
		const float HighAmp = std::clamp(Params.HighAmp, 0.f, MaxSafeRumbleAmp);
		const float LowAmp = std::clamp(Params.LowAmp, 0.f, MaxSafeRumbleAmp);

		const uint16_t HighFreqCode = static_cast<uint16_t>((EncodeFrequency(HighFreq) - 0x60) * 4);
		const uint8_t LowFreqCode = static_cast<uint8_t>(EncodeFrequency(LowFreq) - 0x40);
		const uint16_t HighAmpCode = static_cast<uint16_t>(EncodeAmplitude(HighAmp) * 2);
		const uint16_t LowAmpCode = static_cast<uint16_t>(EncodeAmplitude(LowAmp) / 2 + 64);

		Out[0] = static_cast<uint8_t>(HighFreqCode & 0xFF);
		Out[1] = static_cast<uint8_t>(HighAmpCode + ((HighFreqCode >> 8) & 0xFF));
		Out[2] = static_cast<uint8_t>(LowFreqCode + ((LowAmpCode >> 8) & 0xFF));
		Out[3] = static_cast<uint8_t>(LowAmpCode & 0xFF);
	}

	void EncodeJoyCon2Rumble(const RumbleParams& Params, uint8_t Out[5])
	{
		// Four 10-bit values: high freq, high amp, low freq, low amp (layout from SDL and Linux hid-switch2).
		//
		// Full scale (1023) is strong enough to damage the controller, so SDL and Linux both cap the
		// amplitude around 450. MaxSafeRumbleAmp applies on top of that.
		constexpr float FullScaleAmp = 450.f;

		// Nobody has published the frequency unit. SDL's known-good pair is 0x187 high / 0x112 low. Those are
		// anchored here to our default 320 / 160 Hz, one octave apart, on a logarithmic scale like Joy-Con 1's.
		// So the Hz values are approximate on Switch 2 controllers.
		auto FreqCode = [](float Hz, float MinHz, float MaxHz)
		{
			const float Octaves = std::log2(std::clamp(Hz, MinHz, MaxHz) / 320.f);
			return static_cast<uint16_t>(std::clamp(std::round(0x187 + Octaves * (0x187 - 0x112)), 0.f, 1023.f));
		};
		auto AmpCode = [](float Amp)
		{
			return static_cast<uint16_t>(std::round(std::clamp(Amp, 0.f, MaxSafeRumbleAmp) * FullScaleAmp));
		};

		const uint16_t HighFreq = FreqCode(Params.HighFreqHz, 81.75f, 1252.f);
		const uint16_t LowFreq = FreqCode(Params.LowFreqHz, 40.875f, 626.286f);
		const uint16_t HighAmp = AmpCode(Params.HighAmp);
		const uint16_t LowAmp = AmpCode(Params.LowAmp);

		Out[0] = static_cast<uint8_t>(HighFreq & 0xFF);
		Out[1] = static_cast<uint8_t>((HighFreq >> 8) | ((HighAmp & 0x3F) << 2));
		Out[2] = static_cast<uint8_t>((HighAmp >> 6) | ((LowFreq & 0x0F) << 4));
		Out[3] = static_cast<uint8_t>((LowFreq >> 4) | ((LowAmp & 0x03) << 6));
		Out[4] = static_cast<uint8_t>(LowAmp >> 2);
	}
}
