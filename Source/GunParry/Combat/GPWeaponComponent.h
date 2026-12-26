// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GPWeaponComponent.generated.h"

class UCameraComponent;
class UGPTuning;

/** What one shot hit. */
struct FGPShotResult
{
	bool bHit = false;
	bool bHeadshot = false;
	bool bKilled = false;
	bool bBlockedByCover = false;
	bool bGuarded = false; // it landed on the Boss's guard: no damage, not a hit
	TWeakObjectPtr<AActor> Target;
	FVector End = FVector::ZeroVector;
	bool bSurface = false; // a miss that landed on a wall, floor or cover ...
	FVector Normal = FVector::UpVector; // ... facing this way
};

DECLARE_MULTICAST_DELEGATE_OneParam(FGPOnShot, const FGPShotResult& /*Result*/);

/**
 * Both finger guns (section 6). The Finger Gun: semi-automatic up to 6 shots/s with input
 * buffering, 17 + reserve, 0.9 s reload, automatic on an empty trigger pull. The Hand Cannon: one
 * free headshot per parry counter, never uses ammo.
 *
 * Aiming (section 13): a ray from the camera centre finds the aim point; a second trace from one
 * shared point on the upper chest to that point decides the hit, so the shot can never go where
 * the body cannot see. Hitscan, on the PlayerShot channel.
 */
UCLASS(ClassGroup = (GunParry), meta = (BlueprintSpawnableComponent))
class GUNPARRY_API UGPWeaponComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	static constexpr double ReloadBuffer = 0.2;

	UGPWeaponComponent();

	void Setup(const UGPTuning* InTuning, UCameraComponent* InCamera);
	void ResetAmmo(int32 InMagazine, int32 InReserve);

	/**
	 * A trigger pull. Fires now, or as soon as the fire rate allows (one press buffered). A pull in the
	 * last ReloadBuffer seconds of a reload fires as it ends; one with no ammo at all clicks.
	 */
	void PullTrigger();
	void StartReload();
	/** Fires the Hand Cannon at Target's head, for a parry counter. Returns what it hit. */
	FGPShotResult FireCannonAt(AActor* Target);
	void AddAmmo(int32 Amount);
	/** No firing while blocking (section 7). */
	void SetBlocked(bool bInBlocked) { bBlocked = bInBlocked; bBuffered &= !bInBlocked; }
	/** True when the fire rate allows a shot now (hold-to-fire pulls only then, so nothing buffers). */
	bool IsReadyToFire() const;
	/** Aim assist's airborne magnetism (section 17): the next shots bend to this point until cleared. */
	void SetMagnet(const FVector& Point) { bMagnet = true; MagnetPoint = Point; }
	void ClearMagnet() { bMagnet = false; }
	/** Shadow Rage: both hands are Hand Cannons, 4 shots/s, alternating, no ammo (section 10). */
	void SetRage(bool bInRage) { bRage = bInRage; bBuffered = false; }
	bool IsRage() const { return bRage; }
	/** True only while a Rage shot is landing: tells its kill from a parry counter's (both are the Hand Cannon). */
	bool IsRageShotLanding() const { return bTraceIsCannon; }
	/** Which hand fired last (Rage alternates). */
	bool LastShotLeft() const { return bLastLeft; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	int32 GetMagazine() const { return Magazine; }
	int32 GetReserve() const { return Reserve; }
	bool IsReloading() const { return ReloadEnd > 0.0; }
	/** How far through the reload, 0..1 (0 when not reloading). */
	float GetReloadFraction() const;

	FGPOnShot OnFingerShot;
	FGPOnShot OnCannonShot;
	FGPOnShot OnRageShot;
	FSimpleMulticastDelegate OnReloadStarted;
	/** A trigger pull with nothing left to fire or reload. */
	FSimpleMulticastDelegate OnDryFire;

	/** The shared upper-chest point every shot is traced from, in both views (section 13). */
	FVector GetChestPoint() const;

private:
	void FireFingerGun();
	void FireRageShot();
	FVector FindAimPoint() const;
	FGPShotResult Trace(const FVector& AimPoint, int32 BodyDamage, int32 HeadDamage);

	UPROPERTY()
	TObjectPtr<const UGPTuning> Tuning;
	UPROPERTY()
	TObjectPtr<UCameraComponent> Camera;

	int32 Magazine = 0;
	int32 Reserve = 0;
	double NextShotTime = 0.0;
	double NextDryTime = 0.0;
	bool bBuffered = false;
	bool bMagnet = false;
	FVector MagnetPoint = FVector::ZeroVector;
	bool bBlocked = false;
	double ReloadEnd = 0.0;
	bool bTraceIsCannon = false;
	bool bRage = false;
	bool bLastLeft = false;
};
