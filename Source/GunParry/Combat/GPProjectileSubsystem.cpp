// Copyright 2026-2027 Cinqic. All rights reserved.

#include "Combat/GPProjectileSubsystem.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GPCollision.h"
#include "GPCore/GPPalette.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Player/GPCharacter.h"

namespace
{
	constexpr double ProjectileLife = 4.0;
	constexpr float PlayerRadius = 40.f;
	constexpr float PlayerHalfHeight = 92.f;
}

bool UGPProjectileSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

TStatId UGPProjectileSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGPProjectileSubsystem, STATGROUP_Tickables);
}

void UGPProjectileSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	Pool.SetNum(PoolSize);
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	VisualActor = InWorld.SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UMaterialInterface* Unlit = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/GunParry/Look/M_Swatch_Unlit.M_Swatch_Unlit"));
	USceneComponent* Root = NewObject<USceneComponent>(VisualActor, TEXT("Root"));
	VisualActor->SetRootComponent(Root);
	Root->RegisterComponent();
	for (int32 Index = 0; Index < PoolSize; ++Index)
	{
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(VisualActor);
		Mesh->SetStaticMesh(Sphere);
		Mesh->SetMaterial(0, Unlit);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		Mesh->SetupAttachment(Root);
		Mesh->RegisterComponent();
		// Every enemy projectile is crimson: threat (section 14).
		Mesh->SetCustomPrimitiveDataFloat(0, static_cast<float>(GP::EPaletteColor::Crimson));
		Mesh->SetCustomPrimitiveDataFloat(1, 4.f);
		Mesh->SetVisibility(false);
		Visuals.Add(Mesh);
	}
	LastTime = InWorld.GetTimeSeconds();
}

bool UGPProjectileSubsystem::Fire(AActor* Owner, const FVector& Start, const FVector& Velocity, int32 Damage, float Radius, float Scale, uint32 Volley)
{
	for (int32 Index = 0; Index < Pool.Num(); ++Index)
	{
		FGPProjectile& P = Pool[Index];
		if (P.bActive)
		{
			continue;
		}
		P.Id = NextId++;
		P.Owner = Owner;
		P.Position = Start;
		P.Velocity = Velocity;
		P.Damage = Damage;
		P.Radius = Radius;
		P.Expire = GetWorld()->GetTimeSeconds() + ProjectileLife;
		P.bActive = true;
		P.Volley = Volley;
		P.bHarmless = false;
		if (Visuals.IsValidIndex(Index))
		{
			Visuals[Index]->SetWorldLocation(Start);
			Visuals[Index]->SetWorldScale3D(FVector(Scale));
			Visuals[Index]->SetVisibility(true);
		}
		return true;
	}
	return false;
}

void UGPProjectileSubsystem::Clear()
{
	for (int32 Index = 0; Index < Pool.Num(); ++Index)
	{
		Pool[Index].bActive = false;
		if (Visuals.IsValidIndex(Index))
		{
			Visuals[Index]->SetVisibility(false);
		}
	}
}

int32 UGPProjectileSubsystem::GetActiveCount() const
{
	int32 Count = 0;
	for (const FGPProjectile& P : Pool)
	{
		Count += P.bActive ? 1 : 0;
	}
	return Count;
}

void UGPProjectileSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	const double StepStart = LastTime;
	LastTime = Now;
	const double Step = Now - StepStart;
	if (Step <= 0.0)
	{
		return;
	}
	AGPCharacter* Player = Cast<AGPCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const FVector Axis = FVector(0, 0, PlayerHalfHeight - PlayerRadius);

	for (int32 Index = 0; Index < Pool.Num(); ++Index)
	{
		FGPProjectile& P = Pool[Index];
		if (!P.bActive)
		{
			continue;
		}
		const FVector From = P.Position;
		const FVector To = From + P.Velocity * Step;
		bool bDone = Now >= P.Expire;

		// The world first: a wall in the way stops the projectile at the wall.
		double WallAlpha = 2.0;
		FHitResult Hit;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(GPProjectile), false);
		Query.AddIgnoredActor(Player);
		if (AActor* Owner = P.Owner.Get())
		{
			Query.AddIgnoredActor(Owner);
		}
		// The level's static geometry only: enemy projectiles pass through Shadows (section 8).
		if (World->LineTraceSingleByObjectType(Hit, From, To, FCollisionObjectQueryParams(ECC_WorldStatic), Query))
		{
			WallAlpha = Hit.Time;
		}

		// Then the player's capsule, swept: the earliest point on this step's path within reach.
		if (!bDone && !P.bHarmless && Player && Player->IsAlive())
		{
			const FVector Center = Player->GetActorLocation();
			const float Reach = PlayerRadius + P.Radius;
			// The first of 16 points along this step's path within reach of the capsule's axis.
			for (int32 Sample = 0; Sample <= 16; ++Sample)
			{
				const double Alpha = Sample / 16.0;
				if (Alpha > WallAlpha)
				{
					break;
				}
				const FVector Point = FMath::Lerp(From, To, Alpha);
				const FVector Nearest = FMath::ClosestPointOnSegment(Point, Center - Axis, Center + Axis);
				if (FVector::DistSquared(Point, Nearest) <= Reach * Reach)
				{
					const double ContactTime = StepStart + Step * Alpha;
					for (FGPProjectile& Other : Pool)
					{
						Other.bHarmless = Other.bHarmless || (P.Volley != 0 && Other.Volley == P.Volley);
					}
					Player->ReceiveAttack(P.Owner.Get(), ContactTime, P.Damage, Point - P.Velocity.GetSafeNormal() * 1000.f);
					bDone = true;
					break;
				}
			}
		}
		if (WallAlpha <= 1.0 && !bDone)
		{
			bDone = true;
		}

		P.Position = To;
		if (bDone)
		{
			P.bActive = false;
		}
		if (Visuals.IsValidIndex(Index))
		{
			Visuals[Index]->SetVisibility(P.bActive);
			if (P.bActive)
			{
				Visuals[Index]->SetWorldLocation(P.Position);
			}
		}
	}
}
