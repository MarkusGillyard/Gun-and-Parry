// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Shadows/GPShadowLook.h"
#include "GPStage.generated.h"

class UCameraComponent;
enum class EGPScreen : uint8;

/**
 * What the menus are drawn over: the Undercroft itself. Each screen has its own corner of it (the
 * title stands in the Lamp Court, settings under the bell, extras at the candle shrine, records over
 * the tombs) with a camera that drifts slowly, and the title has the player's own Shadow waiting in
 * it with others of its kind further back. Nothing here is part of play: these bodies are looks only.
 */
UCLASS()
class GUNPARRY_API AGPStage : public AActor
{
	GENERATED_BODY()

public:
	AGPStage();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** Takes the camera to a screen's corner (a cut, like the next panel of a page). */
	void Show(EGPScreen Screen);
	/** Clears the bodies away for play. */
	void Hide();
	/** Play was chosen: the player's Shadow raises its Finger Gun at the viewer. */
	void TakeAim();

private:
	static constexpr int32 CastCount = 3;

	UPROPERTY()
	TObjectPtr<UCameraComponent> Camera;
	UPROPERTY()
	TObjectPtr<USceneComponent> Marks[CastCount];
	UPROPERTY()
	FGPShadowLook Cast[CastCount]; // the player's Shadow, a Red Eye, a Green Eye

	int32 Spot = -1;
	double ShownAt = 0.0;
	double AimedAt = -1.0;
};
