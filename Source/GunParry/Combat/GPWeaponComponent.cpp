// Copyright 2026-2027 Cinqic. All rights reserved.

#include "Combat/GPWeaponComponent.h"

#include "Camera/CameraComponent.h"
#include "Combat/GPHealthComponent.h"
#include "Data/GPTuning.h"
#include "Engine/World.h"
#include "GPCollision.h"

namespace
{
	constexpr float ShotRange = 10000.f;         // 100 m: longer than any sightline in the arena
	constexpr float WeaponChestHeight = 50.f;      // above the capsule centre
	const FName WeaponHeadTag(TEXT("Head"));

	UGPHealthComponent* WeaponHealthOf(AActor* Actor)
	{
		return Actor ? Actor->FindComponentByClass<UGPHealthComponent>() : nullptr;
	}

	USceneComponent* WeaponHeadOf(AActor* Actor)
	{
		if (!Actor)
		{
			return nullptr;
		}
		TArray<UActorComponent*> Heads = Actor->GetComponentsByTag(USceneComponent::StaticClass(), WeaponHeadTag);
		return Heads.IsEmpty() ? nullptr : Cast<USceneComponent>(Heads[0]);
	}
}

UGPWeaponComponent::UGPWeaponComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UGPWeaponComponent::Setup(const UGPTuning* InTuning, UCameraComponent* InCamera)
{
	Tuning = InTuning;
	Camera = InCamera;
}

void UGPWeaponComponent::ResetAmmo(int32 InMagazine, int32 InReserve)
{
	Magazine = InMagazine;
	Reserve = InReserve;
	ReloadEnd = 0.0;
	bBuffered = false;
	NextShotTime = 0.0;
	NextDryTime = 0.0;
}

FVector UGPWeaponComponent::GetChestPoint() const
{
	const AActor* Owner = GetOwner();
	return Owner ? Owner->GetActorLocation() + FVector(0.f, 0.f, WeaponChestHeight) : FVector::ZeroVector;
}

void UGPWeaponComponent::PullTrigger()
{
	if (!Tuning || bBlocked)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (bRage)
	{
		if (Now >= NextShotTime)
		{
			FireRageShot();
		}
		else
		{
			bBuffered = true;
		}
		return;
	}
	if (IsReloading())
	{
		// Pressed a touch early: it fires the moment the reload is done, as an early bounce does.
		bBuffered |= ReloadEnd - Now <= ReloadBuffer;
		return;
	}
	if (Magazine <= 0 && Reserve <= 0)
	{
		if (Now >= NextDryTime)
		{
			NextDryTime = Now + 1.0 / FMath::Max(0.5f, Tuning->HoldFireRate);
			OnDryFire.Broadcast();
		}
		return;
	}
	if (Magazine <= 0)
	{
		StartReload(); // automatic on an empty trigger pull
		return;
	}
	if (Now >= NextShotTime)
	{
		FireFingerGun();
	}
	else
	{
		bBuffered = true; // fires the moment the rate allows
	}
}

bool UGPWeaponComponent::IsReadyToFire() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() >= NextShotTime;
}

void UGPWeaponComponent::StartReload()
{
	if (!Tuning || IsReloading() || Reserve <= 0 || Magazine >= Tuning->Magazine)
	{
		return;
	}
	ReloadEnd = GetWorld()->GetTimeSeconds() + Tuning->ReloadTime;
	bBuffered = false;
	OnReloadStarted.Broadcast();
}

void UGPWeaponComponent::AddAmmo(int32 Amount)
{
	if (!Tuning)
	{
		return;
	}
	// Fills the magazine first, then the reserve (section 6).
	const int32 ToMagazine = FMath::Min(Amount, Tuning->Magazine - Magazine);
	Magazine += FMath::Max(0, ToMagazine);
	Reserve = FMath::Min(Tuning->ReserveMax, Reserve + FMath::Max(0, Amount - ToMagazine));
}

void UGPWeaponComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Tuning)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (IsReloading() && Now >= ReloadEnd)
	{
		const int32 Moved = FMath::Min(Tuning->Magazine - Magazine, Reserve);
		Magazine += Moved;
		Reserve -= Moved;
		ReloadEnd = 0.0;
	}
	if (bBuffered && bRage && !bBlocked && Now >= NextShotTime)
	{
		bBuffered = false;
		FireRageShot();
	}
	if (bBuffered && !bRage && !IsReloading() && !bBlocked && Now >= NextShotTime && Magazine > 0)
	{
		bBuffered = false;
		FireFingerGun();
	}
}

void UGPWeaponComponent::FireFingerGun()
{
	const double Now = GetWorld()->GetTimeSeconds();
	NextShotTime = Now + 1.0 / FMath::Max(0.5f, Tuning->FireRate);
	--Magazine;

	const FGPShotResult Result = Trace(FindAimPoint(), Tuning->BodyDamage, Tuning->HeadDamage);
	OnFingerShot.Broadcast(Result);
	if (Magazine <= 0)
	{
		StartReload();
	}
}

FVector UGPWeaponComponent::FindAimPoint() const
{
	// A ray from the camera centre finds the aim point, in both views (section 13).
	const FVector Start = Camera ? Camera->GetComponentLocation() : GetChestPoint();
	const FVector Forward = bMagnet ? (MagnetPoint - Start).GetSafeNormal()
		: Camera ? Camera->GetForwardVector() : GetOwner()->GetActorForwardVector();
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GPAim), false, GetOwner());
	return GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Forward * ShotRange, GPCollision::PlayerShot, Params)
		? Hit.ImpactPoint : Start + Forward * ShotRange;
}

void UGPWeaponComponent::FireRageShot()
{
	NextShotTime = GetWorld()->GetTimeSeconds() + 1.0 / FMath::Max(0.5f, Tuning->RageFireRate);
	bLastLeft = !bLastLeft;
	bTraceIsCannon = true;
	const FGPShotResult Result = Trace(FindAimPoint(), Tuning->CannonDamage, Tuning->CannonDamage);
	bTraceIsCannon = false;
	OnRageShot.Broadcast(Result);
}

FGPShotResult UGPWeaponComponent::Trace(const FVector& AimPoint, int32 BodyDamage, int32 HeadDamage)
{
	FGPShotResult Result;
	const FVector Start = GetChestPoint();
	const FVector Dir = (AimPoint - Start).GetSafeNormal();
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GPShot), false, GetOwner());
	// A little past the aim point, so a surface exactly at the aim point is still hit.
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Start, AimPoint + Dir * 10.f, GPCollision::PlayerShot, Params))
	{
		Result.End = AimPoint;
		return Result;
	}
	Result.End = Hit.ImpactPoint;
	AActor* Target = Hit.GetActor();
	UGPHealthComponent* Health = WeaponHealthOf(Target);
	if (!Health)
	{
		Result.bBlockedByCover = FVector::DistSquared(Hit.ImpactPoint, AimPoint) > FMath::Square(20.f);
		Result.bSurface = true;
		Result.Normal = Hit.ImpactNormal;
		return Result;
	}
	if (Health->Stops(bTraceIsCannon))
	{
		Result.bGuarded = true;
		Result.Target = Target;
		Result.Normal = Hit.ImpactNormal;
		return Result;
	}
	Result.bHit = true;
	Result.Target = Target;
	Result.bHeadshot = Hit.GetComponent() && Hit.GetComponent()->ComponentHasTag(WeaponHeadTag);
	Health->ApplyDamage(Result.bHeadshot ? HeadDamage : BodyDamage, GetOwner(), Result.bHeadshot, bTraceIsCannon);
	Result.bKilled = Health->IsDead();
	return Result;
}

FGPShotResult UGPWeaponComponent::FireCannonAt(AActor* Target)
{
	FGPShotResult Result;
	UGPHealthComponent* Health = WeaponHealthOf(Target);
	if (!Tuning || !Health || Health->IsDead())
	{
		return Result;
	}
	// The counter always lands as a headshot (section 7). If cover is in the way it still reaches
	// the owner; the hit report says so, so the effect can draw the blue link instead of a tracer.
	const USceneComponent* Head = WeaponHeadOf(Target);
	const FVector HeadPoint = Head ? Head->GetComponentLocation() : Target->GetActorLocation();
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GPCannon), false, GetOwner());
	Params.AddIgnoredActor(Target);
	Result.bBlockedByCover = GetWorld()->LineTraceSingleByChannel(Hit, GetChestPoint(), HeadPoint, GPCollision::PlayerShot, Params);
	Result.bHit = true;
	Result.bHeadshot = true;
	Result.Target = Target;
	Result.End = HeadPoint;
	Health->ApplyDamage(Tuning->CannonDamage, GetOwner(), true, true);
	Result.bKilled = Health->IsDead();
	OnCannonShot.Broadcast(Result);
	return Result;
}

float UGPWeaponComponent::GetReloadFraction() const
{
	if (!IsReloading() || !Tuning || Tuning->ReloadTime <= 0.f || !GetWorld())
	{
		return 0.f;
	}
	const double Left = ReloadEnd - GetWorld()->GetTimeSeconds();
	return FMath::Clamp(1.f - static_cast<float>(Left / Tuning->ReloadTime), 0.f, 1.f);
}
