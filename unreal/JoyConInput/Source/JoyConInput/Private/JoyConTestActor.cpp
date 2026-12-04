#include "JoyConTestActor.h"

#include "JoyConSubsystem.h"

#include "Components/SceneComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

AJoyConTestActor::AJoyConTestActor()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>("Root"));
}

void AJoyConTestActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	UJoyConSubsystem* JoyCons = GEngine->GetEngineSubsystem<UJoyConSubsystem>();
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (!JoyCons || !Player)
	{
		return;
	}

	// + recenters the right controller, - the left one
	if (Player->WasInputKeyJustPressed(EKeys::Gamepad_Special_Right))
	{
		JoyCons->Recenter(EJoyConHand::Right);
	}
	if (Player->WasInputKeyJustPressed(EKeys::Gamepad_Special_Left))
	{
		JoyCons->Recenter(EJoyConHand::Left);
	}

	FVector ViewLocation;
	FRotator ViewRotation;
	Player->GetPlayerViewPoint(ViewLocation, ViewRotation);

	for (int32 Index = 0; Index < 2; ++Index)
	{
		const EJoyConHand Hand = static_cast<EJoyConHand>(Index);
		const TCHAR* HandName = Index == 0 ? TEXT("Left") : TEXT("Right");
		const FJoyConState State = JoyCons->GetJoyCon(Hand);
		if (!State.bConnected)
		{
			GEngine->AddOnScreenDebugMessage(7100 + Index, 0.f, FColor::Silver, FString::Printf(TEXT("%s: not connected"), HandName));
			continue;
		}
		GEngine->AddOnScreenDebugMessage(7100 + Index, 0.f, FColor::Green, FString::Printf(
			TEXT("%s: %s   battery %d/4   tilt %.2f %.2f   pointer %.2f %.2f%s"), HandName, *State.Name, State.Battery,
			State.Tilt.X, State.Tilt.Y, State.Pointer.X, State.Pointer.Y, State.bShaking ? TEXT("   SHAKE!") : TEXT("")));

		// A box that turns like the controller
		const FColor Color = State.BodyColor.ToFColor(true);
		const FVector Location = ViewLocation + ViewRotation.RotateVector(FVector(150.0, Index == 0 ? -40.0 : 40.0, -30.0));
		const FQuat Rotation = FRotator(0.0, ViewRotation.Yaw, 0.0).Quaternion() * State.Rotation.Quaternion();
		DrawDebugBox(GetWorld(), Location, FVector(20.0, 6.0, 3.0), Rotation, Color, false, -1.f, SDPG_Foreground, 1.f);

		// A dot where it points
		FVector2D ScreenPosition;
		FVector Start;
		FVector Direction;
		if (JoyCons->GetPointerScreenPosition(Player, Hand, ScreenPosition)
			&& Player->DeprojectScreenPositionToWorld(ScreenPosition.X, ScreenPosition.Y, Start, Direction))
		{
			DrawDebugPoint(GetWorld(), Start + Direction * 100.0, 16.f, Color, false, -1.f, SDPG_Foreground);
		}

		if (State.bShaking && !bWasShaking[Index])
		{
			JoyCons->PlayRumble(Hand);
		}
		bWasShaking[Index] = State.bShaking;
	}
}
