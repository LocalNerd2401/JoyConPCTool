// Sends simulated controllers through Unreal's real input system. Needs a running game:
//   UnrealEditor.exe Project.uproject -game -ExecCmds="Automation RunTests JoyCon; Quit"
#include "JoyConInputDevice.h"
#include "JoyConKeys.h"

#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace JoyConCore;

namespace
{
	class FFakeJoyCon : public Device
	{
	public:
		explicit FFakeJoyCon(EControllerType Type)
		{
			State.bConnected = true;
			State.Type = Type;
			State.Gravity = { 0.f, -1.f, 0.f };
			State.PacketCount = 100;
		}

		// Turned by this many degrees around one axis (JoyConCore's directions)
		void Turn(const Vec3& Axis, float Degrees)
		{
			const float Half = FMath::DegreesToRadians(Degrees) * 0.5f;
			const float S = FMath::Sin(Half);
			State.Orientation = { FMath::Cos(Half), Axis.X * S, Axis.Y * S, Axis.Z * S };
		}

		virtual const std::string& GetId() const override { return Id; }
		virtual EControllerType GetType() const override { return State.Type; }
		virtual EDeviceStatus GetStatus() const override { return Status; }
		virtual std::string GetStatusDetail() const override { return {}; }
		virtual JoyState GetState() const override { return State; }
		virtual void SetRumble(const RumbleParams& Params) override { Rumble = Params; }
		virtual void SetPlayerLights(uint8_t Mask) override { Lights = Mask; }
		virtual void ResetMotion() override {}
		virtual void SetAutoCalibration(bool) override {}
		virtual void Stop() override {}

		std::string Id = "fake";
		JoyState State;
		EDeviceStatus Status = EDeviceStatus::Running;
		RumbleParams Rumble;
		uint8_t Lights = 0;
	};

	class FFakeSource : public IJoyConSource
	{
	public:
		virtual std::vector<std::shared_ptr<Device>> GetDevices() const override { return { Left, Right }; }

		std::shared_ptr<FFakeJoyCon> Left = std::make_shared<FFakeJoyCon>(EControllerType::JoyCon2Left);
		std::shared_ptr<FFakeJoyCon> Right = std::make_shared<FFakeJoyCon>(EControllerType::JoyCon2Right);
	};

	struct FSetup
	{
		FSetup()
		{
			TUniquePtr<FFakeSource> NewSource = MakeUnique<FFakeSource>();
			Left = NewSource->Left;
			Right = NewSource->Right;
			RealDevice = FJoyConInputDevice::Instance;
			JoyCons = MakeUnique<FJoyConInputDevice>(FSlateApplication::Get().GetPlatformApplication()->GetMessageHandler(), MoveTemp(NewSource));
		}

		~FSetup()
		{
			Left->Status = Right->Status = EDeviceStatus::Disconnected;
			JoyCons->SendControllerEvents();
			JoyCons.Reset();
			FJoyConInputDevice::Instance = RealDevice;
		}

		std::shared_ptr<FFakeJoyCon> Left;
		std::shared_ptr<FFakeJoyCon> Right;
		FJoyConInputDevice* RealDevice = nullptr;
		TUniquePtr<FJoyConInputDevice> JoyCons;
	};

	APlayerController* GetPlayer()
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.World() && Context.World()->IsGameWorld())
			{
				return Context.World()->GetFirstPlayerController();
			}
		}
		return nullptr;
	}
}

// Each step changes the controllers, then checks what the player received a few frames later.
DEFINE_LATENT_AUTOMATION_COMMAND_FOUR_PARAMETER(FJoyConStep, TSharedPtr<FSetup>, Setup, TFunction<void()>, Change, TFunction<void()>, Check, int32, Frame);
bool FJoyConStep::Update()
{
	if (Frame == 0)
	{
		Change();
	}
	if (++Frame < 5)
	{
		Setup->JoyCons->Tick(0.016f);
		Setup->JoyCons->SendControllerEvents();
		return false;
	}
	Check();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJoyConInputTest, "JoyCon.Input", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FJoyConInputTest::RunTest(const FString&)
{
	APlayerController* Player = GetPlayer();
	UJoyConSubsystem* Subsystem = GEngine->GetEngineSubsystem<UJoyConSubsystem>();
	if (!TestNotNull("Player", Player) || !TestNotNull("Subsystem", Subsystem))
	{
		return false;
	}
	FSlateApplication::Get().SetAllUserFocusToGameViewport();

	const TSharedPtr<FSetup> Setup = MakeShared<FSetup>();
	const FJoyConHandKeys& LeftKeys = JoyConKeys::Hands[0];
	const FJoyConHandKeys& RightKeys = JoyConKeys::Hands[1];

	auto Step = [&](TFunction<void()> Change, TFunction<void()> Check)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FJoyConStep(Setup, MoveTemp(Change), MoveTemp(Check), 0));
	};

	Step([] {}, [=, this]
	{
		TestTrue("Left is connected", Subsystem->GetJoyCon(EJoyConHand::Left).bConnected);
		TestTrue("Right is connected", Subsystem->GetJoyCon(EJoyConHand::Right).bConnected);
		TestTrue("Pointer starts in the middle", Subsystem->GetJoyCon(EJoyConHand::Right).Pointer.IsNearlyZero(0.001));
	});

	Step([=]
	{
		Setup->Right->State.ButtonsDown = Buttons::A | Buttons::SL;
		Setup->Right->State.RightStick.X = 1.f;
		Setup->Left->State.LeftStick.Y = -1.f; // full, because Unreal adds a dead zone
		Setup->Left->State.MouseX = 1000;
		Setup->Right->State.Gravity = { 0.6f, -0.8f, 0.f }; // leaning right
		Setup->Right->State.GyroDps = { 30.f, 0.f, 0.f };   // tipping up
	}, [=, this]
	{
		TestTrue("A is the right face button", Player->IsInputKeyDown(EKeys::Gamepad_FaceButton_Right));
		TestTrue("SL", Player->IsInputKeyDown(RightKeys.SL));
		TestEqual("Right stick", Player->GetInputAnalogKeyState(EKeys::Gamepad_RightX), 1.f, 0.001f);
		TestEqual("Left stick", Player->GetInputAnalogKeyState(EKeys::Gamepad_LeftY), -1.f, 0.001f);
		TestEqual("Mouse stops after moving", Player->GetInputAnalogKeyState(LeftKeys.MouseX), 0.f, 0.001f);
		TestEqual("Lean right", Player->GetInputVectorKeyState(RightKeys.Tilt).X, 0.6, 0.001);
		TestEqual("Left isn't leaning", Player->GetInputVectorKeyState(LeftKeys.Tilt).X, 0.0, 0.001);
		TestTrue("Tipping up is positive", Player->GetInputVectorKeyState(RightKeys.Gyro).Y > 20.0);
		TestEqual("Pitch speed", Subsystem->GetJoyCon(EJoyConHand::Right).RotationSpeed.Pitch, 30.0, 0.001);
	});

	Step([=]
	{
		Setup->Right->State.ButtonsDown = 0;
		Setup->Right->Turn({ 0.f, 1.f, 0.f }, -25.f); // 25 degrees to the right: the edge of the screen
		Setup->Right->State.LinearAccelG = { 3.f, 0.f, 0.f };
	}, [=, this]
	{
		const FJoyConState State = Subsystem->GetJoyCon(EJoyConHand::Right);
		TestFalse("A is released", Player->IsInputKeyDown(EKeys::Gamepad_FaceButton_Right));
		TestEqual("Turned right", State.Rotation, FRotator(0.0, 25.0, 0.0), 0.1f);
		TestEqual("Pointer key", Player->GetInputVectorKeyState(RightKeys.Pointer).X, 1.0, 0.01);
		TestTrue("Shake", Player->IsInputKeyDown(RightKeys.Shake));
		TestFalse("Left isn't shaking", Player->IsInputKeyDown(LeftKeys.Shake));
	});

	Step([=]
	{
		Setup->Right->Turn({ 1.f, 0.f, 0.f }, 10.f);
		Setup->Left->Turn({ 0.f, 0.f, 1.f }, -30.f);
	}, [=, this]
	{
		int32 Width = 0;
		int32 Height = 0;
		Player->GetViewportSize(Width, Height);
		FVector2D Position;
		TestTrue("Pointer is on screen", Subsystem->GetPointerScreenPosition(Player, EJoyConHand::Right, Position));
		TestTrue("Pointing up moves the pointer up", Position.Y < Height * 0.4);
		TestEqual("Pointed up", Subsystem->GetJoyCon(EJoyConHand::Right).Rotation, FRotator(10.0, 0.0, 0.0), 0.1f);
		TestEqual("Rolled right", Subsystem->GetJoyCon(EJoyConHand::Left).Rotation, FRotator(0.0, 0.0, 30.0), 0.1f);
	});

	Step([=]
	{
		Setup->Right->Turn({ 0.f, 1.f, 0.f }, 40.f);
		Setup->JoyCons->SendControllerEvents();
		Subsystem->Recenter(EJoyConHand::Right);
		Subsystem->PlayRumble(EJoyConHand::Right, 0.5f, 10.f);
		FForceFeedbackValues Values;
		Values.LeftLarge = 0.25f;
		Setup->JoyCons->SetChannelValues(0, Values);
		Subsystem->SetPlayerLights(EJoyConHand::Left, true, false, false, true);
	}, [=, this]
	{
		const FJoyConState State = Subsystem->GetJoyCon(EJoyConHand::Right);
		TestTrue("Recentered pointer", State.Pointer.IsNearlyZero(0.001));
		TestEqual("Recentered rotation", State.Rotation, FRotator::ZeroRotator, 0.1f);
		TestEqual("PlayRumble", Setup->Right->Rumble.LowAmp, 0.5f);
		TestEqual("Lights", static_cast<int32>(Setup->Left->Lights), 9);
	});

	Step([=]
	{
		Subsystem->PlayRumble(EJoyConHand::Right, 0.f);
		Subsystem->GiveToPlayer(EJoyConHand::Left, 0, 1);
	}, [=, this]
	{
		TestTrue("Rumble stops", Setup->Right->Rumble.IsSilent());
		TestFalse("Left was given away", Subsystem->GetJoyCon(EJoyConHand::Left, 0).bConnected);
		TestTrue("Left is with player 1", Subsystem->GetJoyCon(EJoyConHand::Left, 1).bConnected);
		TestEqual("The old player's stick is released", Player->GetInputAnalogKeyState(EKeys::Gamepad_LeftY), 0.f, 0.001f);
	});

	Step([=] { Setup->Right->Status = EDeviceStatus::Disconnected; }, [=, this]
	{
		TestFalse("Right is gone", Subsystem->GetJoyCon(EJoyConHand::Right).bConnected);
		TestEqual("Its stick is released", Player->GetInputAnalogKeyState(EKeys::Gamepad_RightX), 0.f, 0.001f);
	});
	return true;
}

#endif
