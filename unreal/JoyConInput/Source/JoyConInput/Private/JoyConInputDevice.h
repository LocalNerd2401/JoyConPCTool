// Turns controllers into Unreal input. All controller logic lives in JoyConCore, the library shared with Joy Con HUB.
#pragma once

#include "GenericPlatform/IInputInterface.h"
#include "IInputDevice.h"
#include "JoyConSubsystem.h"

#include "JoyConCore/Device.h"
#include "JoyConCore/Pointer.h"
#include "JoyConCore/Shake.h"

#include <memory>
#include <vector>

class IJoyConSource
{
public:
	virtual ~IJoyConSource() = default;
	virtual std::vector<std::shared_ptr<JoyConCore::Device>> GetDevices() const = 0;
};

// Finds real controllers on its own thread, because searching takes long enough to make a game stutter.
TUniquePtr<IJoyConSource> MakeJoyConSource();

struct FJoyCon
{
	std::shared_ptr<JoyConCore::Device> Device;
	JoyConCore::JoyState State;
	EJoyConHand Hand = EJoyConHand::Right;
	FInputDeviceId DeviceId;
	FPlatformUserId User;

	JoyConCore::PointerReference Center;
	JoyConCore::ShakeDetector Shake;
	FVector2D Pointer = FVector2D::ZeroVector;
	bool bPointing = false;

	// What Unreal was told last
	TMap<FName, double> Held; // button -> when to repeat it
	TMap<FName, float> Axes;

	FForceFeedbackValues ForceFeedback; // from Unreal's own force feedback effects
	JoyConCore::RumbleParams Rumble;    // from PlayRumble, wins until RumbleEnd
	double RumbleEnd = 0.0;
	JoyConCore::RumbleParams SentRumble;
};

class FJoyConInputDevice : public IInputDevice
{
public:
	FJoyConInputDevice(const TSharedRef<FGenericApplicationMessageHandler>& InMessageHandler, TUniquePtr<IJoyConSource> InSource);
	virtual ~FJoyConInputDevice() override;

	static FJoyConInputDevice* Instance; // null until Unreal starts input

	FJoyCon* Find(EJoyConHand Hand, int32 Player);
	void SetPlayer(FJoyCon& JoyCon, int32 Player);
	static void Recenter(FJoyCon& JoyCon);
	static FJoyConState MakeState(const FJoyCon& JoyCon);

	virtual void Tick(float DeltaTime) override { LastDeltaTime = DeltaTime; }
	virtual void SendControllerEvents() override;
	virtual void SetMessageHandler(const TSharedRef<FGenericApplicationMessageHandler>& InMessageHandler) override { MessageHandler = InMessageHandler; }
	virtual bool Exec(UWorld*, const TCHAR*, FOutputDevice&) override { return false; }
	virtual void SetChannelValue(int32 ControllerId, FForceFeedbackChannelType ChannelType, float Value) override;
	virtual void SetChannelValues(int32 ControllerId, const FForceFeedbackValues& Values) override;
	virtual bool IsGamepadAttached() const override { return JoyCons.Num() > 0; }

private:
	void Connect(const std::shared_ptr<JoyConCore::Device>& Device);
	void Disconnect(FJoyCon& JoyCon);
	void SendButtons(FJoyCon& JoyCon);
	void SendAxes(FJoyCon& JoyCon, int64 MouseX, int64 MouseY);
	void SendRumble(FJoyCon& JoyCon);
	void ReleaseEverything(FJoyCon& JoyCon);

	TSharedRef<FGenericApplicationMessageHandler> MessageHandler;
	TUniquePtr<IJoyConSource> Source;
	TArray<FJoyCon> JoyCons;
	float LastDeltaTime = 0.f;
};
