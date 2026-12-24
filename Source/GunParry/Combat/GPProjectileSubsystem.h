// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GPProjectileSubsystem.generated.h"

class AActor;
class UStaticMeshComponent;

/** One enemy projectile as plain data. */
struct FGPProjectile
{
	uint32 Id = 0;
	TWeakObjectPtr<AActor> Owner;
	FVector Position = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	int32 Damage = 0;
	float Radius = 15.f;
	double Expire = 0.0;
	bool bActive = false;
	/** Slugs fired together (the Boss's sweep) share a number: once one meets the player, the rest pass by. */
	uint32 Volley = 0;
	bool bHarmless = false;
};

/**
 * All enemy projectiles (section 18): 48 pooled at start, nothing spawned mid-fight. Each step a
 * projectile is swept from where it was to where it is now, against the world and against the
 * player's capsule, so a fast bolt never passes through the player. A contact is reported with the
 * exact game time it happened inside the step, so a parry compares real times, never frames.
 * Enemy projectiles pass through Shadows, so no Shadow blocks another's shot.
 */
UCLASS()
class GUNPARRY_API UGPProjectileSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static constexpr int32 PoolSize = 48;

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Fires a projectile. Returns false if the pool is exhausted. */
	bool Fire(AActor* Owner, const FVector& Start, const FVector& Velocity, int32 Damage, float Radius, float Scale, uint32 Volley = 0);
	uint32 NewVolley() { return NextVolley++; }
	void Clear();

	int32 GetActiveCount() const;
	const TArray<FGPProjectile>& GetProjectiles() const { return Pool; }

private:
	TArray<FGPProjectile> Pool;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Visuals;
	UPROPERTY()
	TObjectPtr<AActor> VisualActor;
	uint32 NextId = 1;
	uint32 NextVolley = 1;
	double LastTime = 0.0;
};
