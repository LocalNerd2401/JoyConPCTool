// Drag this into a level and press Play to check your controllers.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "JoyConTestActor.generated.h"

UCLASS()
class JOYCONINPUT_API AJoyConTestActor : public AActor
{
	GENERATED_BODY()

public:
	AJoyConTestActor();
	virtual void Tick(float DeltaSeconds) override;

private:
	bool bWasShaking[2] = { false, false };
};
