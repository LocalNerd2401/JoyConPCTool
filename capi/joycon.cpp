// Plain C interface on top of JoyConCore. No controller logic lives here.
#include "joycon.h"

#include "JoyConCore/Manager.h"

#include <algorithm>
#include <memory>
#include <vector>

using namespace JoyConCore;

static_assert(JC_A == Buttons::A && JC_B == Buttons::B && JC_X == Buttons::X && JC_Y == Buttons::Y
	&& JC_UP == Buttons::DUp && JC_DOWN == Buttons::DDown && JC_LEFT == Buttons::DLeft && JC_RIGHT == Buttons::DRight
	&& JC_L == Buttons::L && JC_R == Buttons::R && JC_ZL == Buttons::ZL && JC_ZR == Buttons::ZR
	&& JC_MINUS == Buttons::Minus && JC_PLUS == Buttons::Plus && JC_HOME == Buttons::Home && JC_CAPTURE == Buttons::Capture
	&& JC_LSTICK == Buttons::LStick && JC_RSTICK == Buttons::RStick && JC_SL == Buttons::SL && JC_SR == Buttons::SR
	&& JC_C == Buttons::C && JC_GL == Buttons::GL && JC_GR == Buttons::GR);
static_assert(JC_JOYCON1_LEFT == static_cast<int>(EControllerType::JoyCon1Left)
	&& JC_PRO1 == static_cast<int>(EControllerType::ProController1)
	&& JC_JOYCON2_LEFT == static_cast<int>(EControllerType::JoyCon2Left)
	&& JC_PRO2 == static_cast<int>(EControllerType::ProController2));

struct jc_hub
{
	struct Slot
	{
		int Id;
		std::shared_ptr<Device> Dev;
	};

	Manager Controllers;
	std::vector<Slot> Slots;
	int NextId = 1;

	Device* Find(int Id) const
	{
		for (const Slot& S : Slots)
		{
			if (S.Id == Id && S.Dev->GetStatus() == EDeviceStatus::Running)
			{
				return S.Dev.get();
			}
		}
		return nullptr;
	}
};

namespace
{
	jc_vec3 ToC(const Vec3& V) { return { V.X, V.Y, V.Z }; }
	jc_color ToC(const Color3& C) { return { C.R, C.G, C.B }; }
}

jc_hub* jc_create(void)
{
	try
	{
		auto Hub = std::make_unique<jc_hub>();
		return Hub->Controllers.Initialize() ? Hub.release() : nullptr;
	}
	catch (...) // C callers can't handle C++ exceptions
	{
		return nullptr;
	}
}

void jc_destroy(jc_hub* hub)
{
	delete hub;
}

void jc_update(jc_hub* hub)
{
	try
	{
		hub->Controllers.Update();
		const auto Devices = hub->Controllers.GetDevices();

		auto& Slots = hub->Slots;
		Slots.erase(std::remove_if(Slots.begin(), Slots.end(), [&](const jc_hub::Slot& S)
		{
			return std::find(Devices.begin(), Devices.end(), S.Dev) == Devices.end();
		}), Slots.end());

		for (const auto& Dev : Devices)
		{
			if (std::none_of(Slots.begin(), Slots.end(), [&](const jc_hub::Slot& S) { return S.Dev == Dev; }))
			{
				Slots.push_back({ hub->NextId++, Dev });
			}
		}
	}
	catch (...) {} // try again on the next update
}

int jc_list(const jc_hub* hub, int* ids, int max)
{
	int Count = 0;
	for (const jc_hub::Slot& S : hub->Slots)
	{
		if (Count < max && S.Dev->GetStatus() == EDeviceStatus::Running)
		{
			ids[Count++] = S.Id;
		}
	}
	return Count;
}

int jc_get_state(const jc_hub* hub, int id, jc_state* out)
{
	const Device* Dev = hub->Find(id);
	if (!Dev)
	{
		return 0;
	}
	const JoyState S = Dev->GetState();
	*out = {};
	out->type = static_cast<jc_type>(S.Type);
	out->buttons = S.ButtonsDown;
	out->left_x = S.LeftStick.X;
	out->left_y = S.LeftStick.Y;
	out->right_x = S.RightStick.X;
	out->right_y = S.RightStick.Y;
	out->gyro = ToC(S.GyroDps);
	out->accel = ToC(S.AccelG);
	out->gravity = ToC(S.Gravity);
	out->linear_accel = ToC(S.LinearAccelG);
	out->orientation = { S.Orientation.W, S.Orientation.X, S.Orientation.Y, S.Orientation.Z };
	out->mouse_x = S.MouseX;
	out->mouse_y = S.MouseY;
	out->battery = S.BatteryLevel;
	out->charging = S.bCharging;
	out->has_colors = S.Colors.bValid;
	out->body_color = ToC(S.Colors.Body);
	out->button_color = ToC(S.Colors.Buttons);
	return 1;
}

int jc_set_rumble(jc_hub* hub, int id, float high_hz, float high_amp, float low_hz, float low_amp)
{
	Device* Dev = hub->Find(id);
	if (Dev)
	{
		Dev->SetRumble({ high_hz, high_amp, low_hz, low_amp });
	}
	return Dev != nullptr;
}

int jc_set_lights(jc_hub* hub, int id, int mask)
{
	Device* Dev = hub->Find(id);
	if (Dev)
	{
		Dev->SetPlayerLights(static_cast<uint8_t>(mask & 0x0F));
	}
	return Dev != nullptr;
}

int jc_reset_motion(jc_hub* hub, int id)
{
	Device* Dev = hub->Find(id);
	if (Dev)
	{
		Dev->ResetMotion();
	}
	return Dev != nullptr;
}

const char* jc_type_name(jc_type type)
{
	return ToString(static_cast<EControllerType>(type));
}
