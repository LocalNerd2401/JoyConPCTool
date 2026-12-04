#include "JoyConSubsystem.h"

#include "JoyConInputDevice.h"

#include "Engine/HitResult.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"

namespace
{
	FJoyCon* FindJoyCon(EJoyConHand Hand, int32 Player)
	{
		FJoyConInputDevice* Device = FJoyConInputDevice::Instance;
		return Device ? Device->Find(Hand, Player) : nullptr;
	}
}

FJoyConState UJoyConSubsystem::GetJoyCon(EJoyConHand Hand, int32 Player) const
{
	const FJoyCon* JoyCon = FindJoyCon(Hand, Player);
	return JoyCon ? FJoyConInputDevice::MakeState(*JoyCon) : FJoyConState();
}

bool UJoyConSubsystem::GetPointerScreenPosition(const APlayerController* PlayerController, EJoyConHand Hand, FVector2D& ScreenPosition) const
{
	ScreenPosition = FVector2D::ZeroVector;
	const ULocalPlayer* LocalPlayer = PlayerController ? PlayerController->GetLocalPlayer() : nullptr;
	const FJoyCon* JoyCon = LocalPlayer ? FindJoyCon(Hand, LocalPlayer->GetControllerId()) : nullptr;
	if (!JoyCon || !JoyCon->bPointing)
	{
		return false;
	}

	int32 Width = 0;
	int32 Height = 0;
	PlayerController->GetViewportSize(Width, Height);
	ScreenPosition = FVector2D(Width * 0.5 * (1.0 + JoyCon->Pointer.X), Height * 0.5 - Width * 0.5 * JoyCon->Pointer.Y);
	return ScreenPosition.X >= 0.0 && ScreenPosition.Y >= 0.0 && ScreenPosition.X < Width && ScreenPosition.Y < Height;
}

bool UJoyConSubsystem::GetHitUnderPointer(const APlayerController* PlayerController, EJoyConHand Hand, ECollisionChannel Channel, FHitResult& Hit) const
{
	Hit = FHitResult();
	FVector2D ScreenPosition;
	return GetPointerScreenPosition(PlayerController, Hand, ScreenPosition)
		&& PlayerController->GetHitResultAtScreenPosition(ScreenPosition, Channel, false, Hit);
}

void UJoyConSubsystem::Recenter(EJoyConHand Hand, int32 Player)
{
	if (FJoyCon* JoyCon = FindJoyCon(Hand, Player))
	{
		FJoyConInputDevice::Recenter(*JoyCon);
	}
}

void UJoyConSubsystem::PlayRumble(EJoyConHand Hand, float Strength, float Seconds, float Frequency, int32 Player)
{
	if (FJoyCon* JoyCon = FindJoyCon(Hand, Player))
	{
		JoyCon->Rumble = JoyConCore::RumbleParams();
		JoyCon->Rumble.LowAmp = FMath::Clamp(Strength, 0.f, 1.f); // JoyConCore also limits it to a safe level
		JoyCon->Rumble.LowFreqHz = FMath::Clamp(Frequency, 41.f, 626.f);
		JoyCon->RumbleEnd = Strength > 0.f ? FPlatformTime::Seconds() + Seconds : 0.0;
	}
}

void UJoyConSubsystem::SetPlayerLights(EJoyConHand Hand, bool bLight1, bool bLight2, bool bLight3, bool bLight4, int32 Player)
{
	if (FJoyCon* JoyCon = FindJoyCon(Hand, Player))
	{
		JoyCon->Device->SetPlayerLights(static_cast<uint8>((bLight1 ? 1 : 0) | (bLight2 ? 2 : 0) | (bLight3 ? 4 : 0) | (bLight4 ? 8 : 0)));
	}
}

void UJoyConSubsystem::GiveToPlayer(EJoyConHand Hand, int32 FromPlayer, int32 ToPlayer)
{
	if (FJoyCon* JoyCon = FindJoyCon(Hand, FromPlayer))
	{
		FJoyConInputDevice::Instance->SetPlayer(*JoyCon, ToPlayer);
	}
}
