#include "JoyConInputDevice.h"

#include "JoyConKeys.h"

#include "Engine/Engine.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "GenericPlatform/InputDeviceRegistry.h"

using namespace JoyConCore;

DEFINE_LOG_CATEGORY_STATIC(LogJoyCon, Log, All);

namespace
{
	constexpr float StickAsButton = 0.5f;
	constexpr double FirstRepeatDelay = 0.2; // the same as Xbox controllers in Unreal
	constexpr double RepeatDelay = 0.1;
	constexpr int32 FirstDeviceId = 16; // lower ids belong to the keyboard and Xbox controllers
	constexpr uint64 SettledPacketCount = 30; // the motion sensors need a moment after connecting

	struct FButton
	{
		uint32 Bit;
		FName Key;
	};

	// Matched by position: Nintendo's B is at the bottom, so it is Unreal's bottom face button.
	const TArray<FButton>& GetButtons()
	{
		static const TArray<FButton> Table = {
			{ Buttons::A, FGamepadKeyNames::FaceButtonRight },
			{ Buttons::B, FGamepadKeyNames::FaceButtonBottom },
			{ Buttons::X, FGamepadKeyNames::FaceButtonTop },
			{ Buttons::Y, FGamepadKeyNames::FaceButtonLeft },
			{ Buttons::DUp, FGamepadKeyNames::DPadUp },
			{ Buttons::DDown, FGamepadKeyNames::DPadDown },
			{ Buttons::DLeft, FGamepadKeyNames::DPadLeft },
			{ Buttons::DRight, FGamepadKeyNames::DPadRight },
			{ Buttons::L, FGamepadKeyNames::LeftShoulder },
			{ Buttons::R, FGamepadKeyNames::RightShoulder },
			{ Buttons::ZL, FGamepadKeyNames::LeftTriggerThreshold },
			{ Buttons::ZR, FGamepadKeyNames::RightTriggerThreshold },
			{ Buttons::Minus, FGamepadKeyNames::SpecialLeft },
			{ Buttons::Plus, FGamepadKeyNames::SpecialRight },
			{ Buttons::LStick, FGamepadKeyNames::LeftThumb },
			{ Buttons::RStick, FGamepadKeyNames::RightThumb },
			{ Buttons::Home, JoyConKeys::Home.GetFName() },
			{ Buttons::Capture, JoyConKeys::Capture.GetFName() },
			{ Buttons::C, JoyConKeys::C.GetFName() },
			{ Buttons::GL, JoyConKeys::GL.GetFName() },
			{ Buttons::GR, JoyConKeys::GR.GetFName() },
		};
		return Table;
	}

	// JoyConCore: X = right, Y = up, Z = toward the player. Unreal: X = forward, Y = right, Z = up.
	FVector ToUnreal(const Vec3& V)
	{
		return FVector(-V.Z, V.X, V.Y);
	}

	FQuat ToUnreal(const Quat& Q)
	{
		return FQuat(Q.Z, -Q.X, -Q.Y, Q.W).GetNormalized(); // Unreal is left-handed, so rotations also change direction
	}

	double GetYaw(const FQuat& Q)
	{
		FVector Forward = Q.GetForwardVector();
		if (FMath::Abs(Forward.Z) > 0.95)
		{
			Forward = Q.GetUpVector() * (Forward.Z > 0.0 ? -1.0 : 1.0); // pointing straight up or down
		}
		return FMath::Atan2(Forward.Y, Forward.X);
	}

	FVector2D GetTilt(const JoyState& State)
	{
		return FVector2D(State.Gravity.X, -State.Gravity.Z);
	}

	FString GetName(EControllerType Type)
	{
		return UTF8_TO_TCHAR(ToString(Type));
	}

	bool IsSame(const RumbleParams& A, const RumbleParams& B)
	{
		return A.HighFreqHz == B.HighFreqHz && A.HighAmp == B.HighAmp && A.LowFreqHz == B.LowFreqHz && A.LowAmp == B.LowAmp;
	}
}

FJoyConInputDevice* FJoyConInputDevice::Instance = nullptr;

FJoyConInputDevice::FJoyConInputDevice(const TSharedRef<FGenericApplicationMessageHandler>& InMessageHandler, TUniquePtr<IJoyConSource> InSource)
	: MessageHandler(InMessageHandler)
	, Source(MoveTemp(InSource))
{
	Instance = this;
}

FJoyConInputDevice::~FJoyConInputDevice()
{
	if (Instance == this)
	{
		Instance = nullptr;
	}
}

FJoyCon* FJoyConInputDevice::Find(EJoyConHand Hand, int32 Player)
{
	IPlatformInputDeviceMapper& Mapper = IPlatformInputDeviceMapper::Get();
	return JoyCons.FindByPredicate([&](const FJoyCon& JoyCon)
	{
		return JoyCon.Hand == Hand && Mapper.GetUserIndexForPlatformUser(JoyCon.User) == Player;
	});
}

void FJoyConInputDevice::SetPlayer(FJoyCon& JoyCon, int32 Player)
{
	IPlatformInputDeviceMapper& Mapper = IPlatformInputDeviceMapper::Get();
	const FPlatformUserId NewUser = Mapper.GetPlatformUserForUserIndex(Player);
	if (NewUser.IsValid() && NewUser != JoyCon.User)
	{
		ReleaseEverything(JoyCon); // so the old player doesn't keep running
		JoyCon.ForceFeedback = FForceFeedbackValues();
		Mapper.Internal_ChangeInputDeviceUserMapping(JoyCon.DeviceId, NewUser, JoyCon.User);
		JoyCon.User = NewUser;
	}
}

void FJoyConInputDevice::Recenter(FJoyCon& JoyCon)
{
	JoyCon.Center = MakePointerReference(JoyCon.State);
}

FJoyConState FJoyConInputDevice::MakeState(const FJoyCon& JoyCon)
{
	const JoyState& State = JoyCon.State;
	FJoyConState Out;
	Out.bConnected = true;
	Out.Name = GetName(State.Type);
	const FQuat ToCenter(FVector::UpVector, -GetYaw(ToUnreal(JoyCon.Center.Orientation)));
	Out.Rotation = (ToCenter * ToUnreal(State.Orientation)).Rotator();
	Out.RotationSpeed = FRotator(State.GyroDps.X, -State.GyroDps.Y, -State.GyroDps.Z);
	Out.Acceleration = ToUnreal(State.LinearAccelG);
	Out.Tilt = GetTilt(State);
	Out.Pointer = JoyCon.Pointer;
	Out.bPointing = JoyCon.bPointing;
	Out.bShaking = JoyCon.Shake.IsShaking();
	Out.Battery = State.BatteryLevel;
	if (State.Colors.bValid)
	{
		const Color3& Body = State.Colors.Body;
		Out.BodyColor = FLinearColor(FColor(Body.R, Body.G, Body.B));
	}
	return Out;
}

void FJoyConInputDevice::Connect(const std::shared_ptr<Device>& Device)
{
	IPlatformInputDeviceMapper& Mapper = IPlatformInputDeviceMapper::Get();
	const EControllerType Type = Device->GetType();

	FJoyCon& JoyCon = JoyCons.AddDefaulted_GetRef();
	JoyCon.Device = Device;
	JoyCon.State = Device->GetState();
	JoyCon.Hand = Type == EControllerType::JoyCon1Left || Type == EControllerType::JoyCon2Left ? EJoyConHand::Left : EJoyConHand::Right;
	JoyCon.User = Mapper.GetPrimaryPlatformUser();
	do
	{
		JoyCon.DeviceId = Mapper.AllocateNewInputDeviceId();
	}
	while (JoyCon.DeviceId.GetId() < FirstDeviceId);

	FInputDeviceDescriptor Descriptor;
	Descriptor.HardwareDeviceHandle = JoyCon.DeviceId;
	Descriptor.InputDeviceName = "JoyConInput";
	Descriptor.HardwareDeviceIdentifier = FName(GetName(Type));
	FInputDeviceRegistry::RegisterDevice(Descriptor);
	Mapper.Internal_MapInputDeviceToUser(JoyCon.DeviceId, JoyCon.User, EInputDeviceConnectionState::Connected);
	UE_LOG(LogJoyCon, Log, TEXT("%s connected"), *GetName(Type));
}

void FJoyConInputDevice::Disconnect(FJoyCon& JoyCon)
{
	ReleaseEverything(JoyCon);
	IPlatformInputDeviceMapper& Mapper = IPlatformInputDeviceMapper::Get();
	Mapper.Internal_MapInputDeviceToUser(JoyCon.DeviceId, Mapper.GetUserForUnpairedInputDevices(), EInputDeviceConnectionState::Disconnected);
	FInputDeviceRegistry::RemoveDevice(JoyCon.DeviceId);
	UE_LOG(LogJoyCon, Log, TEXT("%s disconnected"), *GetName(JoyCon.Device->GetType()));
}

void FJoyConInputDevice::SendControllerEvents()
{
	const std::vector<std::shared_ptr<Device>> Devices = Source->GetDevices();
	for (int32 Index = JoyCons.Num() - 1; Index >= 0; --Index)
	{
		if (JoyCons[Index].Device->GetStatus() != EDeviceStatus::Running)
		{
			Disconnect(JoyCons[Index]);
			JoyCons.RemoveAt(Index);
		}
	}
	for (const std::shared_ptr<Device>& Device : Devices)
	{
		const bool bKnown = JoyCons.ContainsByPredicate([&](const FJoyCon& JoyCon) { return JoyCon.Device == Device; });
		if (!bKnown && Device->GetStatus() == EDeviceStatus::Running)
		{
			Connect(Device);
		}
	}

	const UJoyConSubsystem* Settings = GEngine ? GEngine->GetEngineSubsystem<UJoyConSubsystem>() : nullptr;
	if (!Settings)
	{
		Settings = GetDefault<UJoyConSubsystem>();
	}
	const float ScreenEdge = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Settings->PointerDegrees, 5.f, 60.f)));

	for (FJoyCon& JoyCon : JoyCons)
	{
		const int64 OldMouseX = JoyCon.State.MouseX;
		const int64 OldMouseY = JoyCon.State.MouseY;
		JoyCon.State = JoyCon.Device->GetState();

		if (!JoyCon.Center.bValid && JoyCon.State.PacketCount > SettledPacketCount)
		{
			Recenter(JoyCon);
		}
		float X = 0.f;
		float Y = 0.f;
		JoyCon.bPointing = ComputeAbsolutePointer(JoyCon.Center, JoyCon.State, X, Y);
		if (JoyCon.bPointing)
		{
			JoyCon.Pointer = FVector2D(X, Y) / ScreenEdge;
		}
		JoyCon.Shake.Update(JoyCon.State, LastDeltaTime, Settings->ShakeStrength);

		SendButtons(JoyCon);
		SendAxes(JoyCon, JoyCon.State.MouseX - OldMouseX, JoyCon.State.MouseY - OldMouseY);
		SendRumble(JoyCon);
	}
}

void FJoyConInputDevice::SendButtons(FJoyCon& JoyCon)
{
	const JoyState& State = JoyCon.State;
	const FJoyConHandKeys& Keys = JoyConKeys::Hands[static_cast<int32>(JoyCon.Hand)];

	TArray<FName, TInlineAllocator<32>> Down;
	auto AddIf = [&Down](bool bDown, const FName& Key)
	{
		if (bDown)
		{
			Down.Add(Key);
		}
	};
	for (const FButton& Button : GetButtons())
	{
		AddIf((State.ButtonsDown & Button.Bit) != 0, Button.Key);
	}
	AddIf((State.ButtonsDown & Buttons::SL) != 0, Keys.SL.GetFName());
	AddIf((State.ButtonsDown & Buttons::SR) != 0, Keys.SR.GetFName());
	AddIf(JoyCon.Shake.IsShaking(), Keys.Shake.GetFName());
	AddIf(State.LeftStick.Y > StickAsButton, FGamepadKeyNames::LeftStickUp);
	AddIf(State.LeftStick.Y < -StickAsButton, FGamepadKeyNames::LeftStickDown);
	AddIf(State.LeftStick.X < -StickAsButton, FGamepadKeyNames::LeftStickLeft);
	AddIf(State.LeftStick.X > StickAsButton, FGamepadKeyNames::LeftStickRight);
	AddIf(State.RightStick.Y > StickAsButton, FGamepadKeyNames::RightStickUp);
	AddIf(State.RightStick.Y < -StickAsButton, FGamepadKeyNames::RightStickDown);
	AddIf(State.RightStick.X < -StickAsButton, FGamepadKeyNames::RightStickLeft);
	AddIf(State.RightStick.X > StickAsButton, FGamepadKeyNames::RightStickRight);

	const double Now = FPlatformTime::Seconds();
	for (const FName& Key : Down)
	{
		double* RepeatAt = JoyCon.Held.Find(Key);
		if (!RepeatAt)
		{
			JoyCon.Held.Add(Key, Now + FirstRepeatDelay);
			MessageHandler->OnControllerButtonPressed(Key, JoyCon.User, JoyCon.DeviceId, false);
		}
		else if (Now >= *RepeatAt)
		{
			*RepeatAt = Now + RepeatDelay;
			MessageHandler->OnControllerButtonPressed(Key, JoyCon.User, JoyCon.DeviceId, true);
		}
	}
	for (auto It = JoyCon.Held.CreateIterator(); It; ++It)
	{
		if (!Down.Contains(It.Key()))
		{
			MessageHandler->OnControllerButtonReleased(It.Key(), JoyCon.User, JoyCon.DeviceId, false);
			It.RemoveCurrent();
		}
	}
}

void FJoyConInputDevice::SendAxes(FJoyCon& JoyCon, int64 MouseX, int64 MouseY)
{
	const JoyState& State = JoyCon.State;
	const FJoyConHandKeys& Keys = JoyConKeys::Hands[static_cast<int32>(JoyCon.Hand)];

	auto Send = [this, &JoyCon](const FName& Key, float Value)
	{
		float& Last = JoyCon.Axes.FindOrAdd(Key, 0.f);
		if (Value != 0.f || Last != 0.f)
		{
			Last = Value;
			MessageHandler->OnControllerAnalog(Key, JoyCon.User, JoyCon.DeviceId, Value);
		}
	};

	// Only what this controller has, so two Joy-Con never overwrite each other.
	if (HasLeftStick(State.Type))
	{
		Send(FGamepadKeyNames::LeftAnalogX, State.LeftStick.X);
		Send(FGamepadKeyNames::LeftAnalogY, State.LeftStick.Y);
		Send(FGamepadKeyNames::LeftTriggerAnalog, (State.ButtonsDown & Buttons::ZL) ? 1.f : 0.f);
	}
	if (HasRightStick(State.Type))
	{
		Send(FGamepadKeyNames::RightAnalogX, State.RightStick.X);
		Send(FGamepadKeyNames::RightAnalogY, State.RightStick.Y);
		Send(FGamepadKeyNames::RightTriggerAnalog, (State.ButtonsDown & Buttons::ZR) ? 1.f : 0.f);
	}

	Send(Keys.PointerX.GetFName(), static_cast<float>(JoyCon.Pointer.X));
	Send(Keys.PointerY.GetFName(), static_cast<float>(JoyCon.Pointer.Y));

	float Yaw = 0.f;
	float Pitch = 0.f;
	ComputePlayerSpaceGyro(State, Yaw, Pitch);
	Send(Keys.GyroX.GetFName(), -Yaw); // right is positive, like a stick
	Send(Keys.GyroY.GetFName(), Pitch);

	const FVector2D Tilt = GetTilt(State);
	Send(Keys.TiltX.GetFName(), static_cast<float>(Tilt.X));
	Send(Keys.TiltY.GetFName(), static_cast<float>(Tilt.Y));

	Send(Keys.MouseX.GetFName(), static_cast<float>(MouseX));
	Send(Keys.MouseY.GetFName(), static_cast<float>(MouseY));
}

void FJoyConInputDevice::SendRumble(FJoyCon& JoyCon)
{
	RumbleParams Wanted;
	if (FPlatformTime::Seconds() < JoyCon.RumbleEnd)
	{
		Wanted = JoyCon.Rumble;
	}
	else
	{
		// A single Joy-Con plays its own side. A Pro Controller plays the stronger of both.
		const FForceFeedbackValues& Values = JoyCon.ForceFeedback;
		const bool bPro = HasLeftStick(JoyCon.State.Type) && HasRightStick(JoyCon.State.Type);
		const bool bLeft = JoyCon.Hand == EJoyConHand::Left;
		Wanted.LowAmp = bPro ? FMath::Max(Values.LeftLarge, Values.RightLarge) : bLeft ? Values.LeftLarge : Values.RightLarge;
		Wanted.HighAmp = bPro ? FMath::Max(Values.LeftSmall, Values.RightSmall) : bLeft ? Values.LeftSmall : Values.RightSmall;
	}
	if (!IsSame(Wanted, JoyCon.SentRumble))
	{
		JoyCon.SentRumble = Wanted;
		JoyCon.Device->SetRumble(Wanted);
	}
}

void FJoyConInputDevice::ReleaseEverything(FJoyCon& JoyCon)
{
	for (const TPair<FName, double>& Button : JoyCon.Held)
	{
		MessageHandler->OnControllerButtonReleased(Button.Key, JoyCon.User, JoyCon.DeviceId, false);
	}
	for (const TPair<FName, float>& Axis : JoyCon.Axes)
	{
		if (Axis.Value != 0.f)
		{
			MessageHandler->OnControllerAnalog(Axis.Key, JoyCon.User, JoyCon.DeviceId, 0.f);
		}
	}
	JoyCon.Held.Reset();
	JoyCon.Axes.Reset();
}

void FJoyConInputDevice::SetChannelValue(int32 ControllerId, FForceFeedbackChannelType ChannelType, float Value)
{
	for (FJoyCon& JoyCon : JoyCons)
	{
		if (IPlatformInputDeviceMapper::Get().GetUserIndexForPlatformUser(JoyCon.User) != ControllerId)
		{
			continue;
		}
		switch (ChannelType)
		{
		case FForceFeedbackChannelType::LEFT_LARGE: JoyCon.ForceFeedback.LeftLarge = Value; break;
		case FForceFeedbackChannelType::LEFT_SMALL: JoyCon.ForceFeedback.LeftSmall = Value; break;
		case FForceFeedbackChannelType::RIGHT_LARGE: JoyCon.ForceFeedback.RightLarge = Value; break;
		case FForceFeedbackChannelType::RIGHT_SMALL: JoyCon.ForceFeedback.RightSmall = Value; break;
		}
	}
}

void FJoyConInputDevice::SetChannelValues(int32 ControllerId, const FForceFeedbackValues& Values)
{
	for (FJoyCon& JoyCon : JoyCons)
	{
		if (IPlatformInputDeviceMapper::Get().GetUserIndexForPlatformUser(JoyCon.User) == ControllerId)
		{
			JoyCon.ForceFeedback = Values;
		}
	}
}
