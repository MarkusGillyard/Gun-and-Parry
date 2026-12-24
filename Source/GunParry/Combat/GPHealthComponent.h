// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GPHealthComponent.generated.h"

DECLARE_MULTICAST_DELEGATE_TwoParams(FGPOnDamaged, int32 /*Amount*/, AActor* /*Instigator*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FGPOnDied, AActor* /*Instigator*/);

/**
 * Health, mercy time and damage events, for the player and the Shadows (section 18). After a hit,
 * further hits are ignored for the mercy time (0.25 s for the player, section 6), so several hits
 * can never land on the same frame. Times are game time.
 */
UCLASS(ClassGroup = (GunParry), meta = (BlueprintSpawnableComponent))
class GUNPARRY_API UGPHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	void Reset(int32 InMax, float InMercyTime = 0.f);

	/** Returns the damage actually taken (0 if dead, invulnerable or inside the mercy time). */
	int32 ApplyDamage(int32 Amount, AActor* Instigator, bool bHeadshot = false, bool bCannon = false);
	bool WasLastHitHeadshot() const { return bLastHeadshot; }
	bool WasLastHitCannon() const { return bLastCannon; }
	/** Health never drops below this (the onboarding uses 1, so the player cannot die there). */
	void SetFloor(int32 InFloor) { Floor = InFloor; }
	void Heal(int32 Amount);
	void SetInvulnerable(bool bInvulnerable) { bInvulnerableFlag = bInvulnerable; }
	/** Guarded (the Boss's raised forearm): the Finger Gun does nothing; the Hand Cannon goes through. */
	void SetGuarded(bool bInGuarded) { bGuarded = bInGuarded; }
	bool Stops(bool bCannon) const { return bGuarded && !bCannon && !bDead; }

	int32 GetCurrent() const { return Current; }
	int32 GetMax() const { return Max; }
	bool IsDead() const { return bDead; }

	FGPOnDamaged OnDamaged;
	FGPOnDied OnDied;

private:
	int32 Current = 0;
	int32 Max = 0;
	float MercyTime = 0.f;
	double LastHitTime = -1e9;
	bool bDead = false;
	bool bInvulnerableFlag = false;
	bool bGuarded = false;
	bool bLastHeadshot = false;
	bool bLastCannon = false;
	int32 Floor = 0;
};
