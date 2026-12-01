// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GPCore/GPDefend.h"
#include "GPDefendComponent.generated.h"

class UGPTuning;

/** The four Defend states (section 7). Mirrors GP::Defend::EState. */
UENUM(BlueprintType)
enum class EGPDefendState : uint8
{
	Idle,
	ParryWindow,
	Block,
	Recovery,
};

UENUM(BlueprintType)
enum class EGPAttackResult : uint8
{
	Hit,
	Blocked,
	Parried,
};

DECLARE_MULTICAST_DELEGATE_TwoParams(FGPOnAttackResolved, EGPAttackResult /*Result*/, AActor* /*Attacker*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FGPOnCounterDue, AActor* /*Target*/);

/**
 * The Defend button, parry resolution and the counter queue (section 7), over the pure, tested
 * state machine in GPCore/GPDefend.h. Press, release and contact times are game time; an attacker
 * passes the exact time its attack lands, never the frame it was noticed in. The arc follows the
 * character's aim (control rotation), not the camera.
 */
UCLASS(ClassGroup = (GunParry), meta = (BlueprintSpawnableComponent))
class GUNPARRY_API UGPDefendComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGPDefendComponent();

	void Setup(const UGPTuning* InTuning);
	void ResetDefend();

	void Press();
	void Release();

	/** Settles an attack from Attacker that lands at ContactTime, coming from FromLocation. */
	EGPAttackResult ResolveAttack(AActor* Attacker, double ContactTime, const FVector& FromLocation);
	/** Relaxed assist: a wider parry window (section 17). */
	void SetWideWindow(bool bWide);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	EGPDefendState GetState() const;
	bool IsBlocking() const { return GetState() == EGPDefendState::Block; }
	double GetLastPressTime() const { return Machine.GetLastPress(); }
	double GetLastContactTime() const { return Machine.GetLastContact(); }
	EGPAttackResult GetLastResult() const { return LastResult; }

	static const TCHAR* StateName(EGPDefendState InState);

	FGPOnAttackResolved OnAttackResolved;
	/** A queued counter is due: fire the Hand Cannon at Target. */
	FGPOnCounterDue OnCounterDue;

	/** The Hand Cannon boom follows the parry by 40 ms (section 7). */
	static constexpr double CounterDelay = 0.04;

private:
	double Now() const;

	UPROPERTY()
	TObjectPtr<const UGPTuning> Tuning;

	GP::Defend::FMachine Machine;
	GP::Defend::FCounterQueue Counters;
	TArray<TWeakObjectPtr<AActor>> CounterTargets;
	EGPAttackResult LastResult = EGPAttackResult::Hit;
};
