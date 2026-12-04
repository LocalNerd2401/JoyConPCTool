// Everything Blueprints can do with a Joy-Con, apart from the keys in the input menus (JoyConKeys.h).
#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "Subsystems/EngineSubsystem.h"

#include "JoyConSubsystem.generated.h"

class APlayerController;

UENUM(BlueprintType)
enum class EJoyConHand : uint8
{
	Left,
	Right UMETA(ToolTip = "Right Joy-Con, or a Pro Controller")
};

/** Directions are Unreal's: X = where the controller points, Y = right, Z = out of the buttons. */
USTRUCT(BlueprintType)
struct FJoyConState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Joy-Con")
	bool bConnected = false;

	/** For example "Joy-Con 2 (R)" */
	UPROPERTY(BlueprintReadOnly, Category = "Joy-Con")
	FString Name;

	/** How the controller is held. Yaw 0 is where it pointed at the last Recenter. */
	UPROPERTY(BlueprintReadOnly, Category = "Joy-Con")
	FRotator Rotation = FRotator::ZeroRotator;

	/** Turning speed, in degrees per second */
	UPROPERTY(BlueprintReadOnly, Category = "Joy-Con")
	FRotator RotationSpeed = FRotator::ZeroRotator;

	/** Swings and jolts, in g. Gravity is already removed, so it's about 0 at rest. */
	UPROPERTY(BlueprintReadOnly, Category = "Joy-Con")
	FVector Acceleration = FVector::ZeroVector;

	/** Lean: X = to the right, Y = forward. 1 = a quarter turn. Never drifts. */
	UPROPERTY(BlueprintReadOnly, Category = "Joy-Con")
	FVector2D Tilt = FVector2D::ZeroVector;

	/** X = right, Y = up. X is 1 at the right edge of the screen. */
	UPROPERTY(BlueprintReadOnly, Category = "Joy-Con")
	FVector2D Pointer = FVector2D::ZeroVector;

	/** False while it points far away from the screen */
	UPROPERTY(BlueprintReadOnly, Category = "Joy-Con")
	bool bPointing = false;

	UPROPERTY(BlueprintReadOnly, Category = "Joy-Con")
	bool bShaking = false;

	/** 0 (empty) to 4 (full) */
	UPROPERTY(BlueprintReadOnly, Category = "Joy-Con")
	int32 Battery = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Joy-Con")
	FLinearColor BodyColor = FLinearColor::Gray;
};

UCLASS()
class JOYCONINPUT_API UJoyConSubsystem : public UEngineSubsystem
{
	GENERATED_BODY()

public:
	/** How far to turn the controller to reach the side of the screen, in degrees (5 to 60) */
	UPROPERTY(BlueprintReadWrite, Category = "Joy-Con")
	float PointerDegrees = 25.f;

	/** How hard a shake must be, in g */
	UPROPERTY(BlueprintReadWrite, Category = "Joy-Con")
	float ShakeStrength = 1.5f;

	UFUNCTION(BlueprintPure, Category = "Joy-Con")
	FJoyConState GetJoyCon(EJoyConHand Hand, int32 Player = 0) const;

	/** Where the controller points, in pixels. False if that's off the screen. */
	UFUNCTION(BlueprintCallable, Category = "Joy-Con")
	bool GetPointerScreenPosition(const APlayerController* PlayerController, EJoyConHand Hand, FVector2D& ScreenPosition) const;

	/** Finds what the controller points at in the world. */
	UFUNCTION(BlueprintCallable, Category = "Joy-Con")
	bool GetHitUnderPointer(const APlayerController* PlayerController, EJoyConHand Hand, ECollisionChannel Channel, FHitResult& Hit) const;

	/** Makes the current direction the middle of the screen. Call it while the player aims there. */
	UFUNCTION(BlueprintCallable, Category = "Joy-Con")
	void Recenter(EJoyConHand Hand, int32 Player = 0);

	/** Strength 0 to 1. Low frequencies feel like a thud (80), high ones like a buzz (320). Strength 0 stops it. */
	UFUNCTION(BlueprintCallable, Category = "Joy-Con")
	void PlayRumble(EJoyConHand Hand, float Strength = 0.5f, float Seconds = 0.15f, float Frequency = 160.f, int32 Player = 0);

	UFUNCTION(BlueprintCallable, Category = "Joy-Con")
	void SetPlayerLights(EJoyConHand Hand, bool bLight1, bool bLight2, bool bLight3, bool bLight4, int32 Player = 0);

	/** Every controller starts with player 0. Use this for a second player. */
	UFUNCTION(BlueprintCallable, Category = "Joy-Con")
	void GiveToPlayer(EJoyConHand Hand, int32 FromPlayer = 0, int32 ToPlayer = 1);
};
