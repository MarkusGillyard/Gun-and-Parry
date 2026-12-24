// Copyright 2026-2027 Cinqic. All rights reserved.

#include "Combat/GPHealthComponent.h"

#include "Engine/World.h"

void UGPHealthComponent::Reset(int32 InMax, float InMercyTime)
{
	Max = InMax;
	Current = InMax;
	MercyTime = InMercyTime;
	LastHitTime = -1e9;
	bDead = false;
	bInvulnerableFlag = false;
	bGuarded = false;
	Floor = 0;
}

int32 UGPHealthComponent::ApplyDamage(int32 Amount, AActor* Instigator, bool bHeadshot, bool bCannon)
{
	const UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	if (bDead || bInvulnerableFlag || Stops(bCannon) || Amount <= 0 || Now - LastHitTime < MercyTime)
	{
		return 0;
	}
	LastHitTime = Now;
	bLastHeadshot = bHeadshot;
	bLastCannon = bCannon;
	const int32 Taken = FMath::Max(0, FMath::Min(Amount, Current - Floor));
	Current -= Taken;
	OnDamaged.Broadcast(Taken, Instigator);
	if (Current <= 0)
	{
		bDead = true;
		OnDied.Broadcast(Instigator);
	}
	return Taken;
}

void UGPHealthComponent::Heal(int32 Amount)
{
	if (!bDead)
	{
		Current = FMath::Min(Max, Current + FMath::Max(0, Amount));
	}
}
