// Copyright 2026-2027 Cinqic. All rights reserved.

#include "Combat/GPDefendComponent.h"

#include "Data/GPTuning.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

UGPDefendComponent::UGPDefendComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

double UGPDefendComponent::Now() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.0;
}

void UGPDefendComponent::Setup(const UGPTuning* InTuning)
{
	Tuning = InTuning;
	if (Tuning)
	{
		GP::Defend::FParams Params;
		Params.ParryWindow = Tuning->ParryWindow;
		Params.ParryExtension = Tuning->ParryExtension;
		Params.Recovery = Tuning->Recovery;
		Params.ArcDegrees = Tuning->ParryArcDegrees;
		Machine.SetParams(Params);
	}
	ResetDefend();
}

void UGPDefendComponent::ResetDefend()
{
	Machine.Reset();
	Counters.Clear();
	CounterTargets.Reset();
	LastResult = EGPAttackResult::Hit;
}

void UGPDefendComponent::SetWideWindow(bool bWide)
{
	if (Tuning)
	{
		GP::Defend::FParams Params = Machine.GetParams();
		Params.ParryWindow = bWide ? Tuning->AssistParryWindow : Tuning->ParryWindow;
		Machine.SetParams(Params);
	}
}

void UGPDefendComponent::Press() { Machine.Press(Now()); }
void UGPDefendComponent::Release() { Machine.Release(Now()); }

EGPAttackResult UGPDefendComponent::ResolveAttack(AActor* Attacker, double ContactTime, const FVector& FromLocation)
{
	const APawn* Owner = Cast<APawn>(GetOwner());
	double Angle = 0.0;
	if (Owner)
	{
		const double AimYaw = Owner->GetControlRotation().Yaw;
		const double FromYaw = (FromLocation - Owner->GetActorLocation()).Rotation().Yaw;
		Angle = GP::Defend::RelativeAngle(AimYaw, FromYaw);
	}
	const GP::Defend::EResult Raw = Machine.Contact(ContactTime, Angle);
	LastResult = Raw == GP::Defend::EResult::Parried ? EGPAttackResult::Parried
		: Raw == GP::Defend::EResult::Blocked ? EGPAttackResult::Blocked : EGPAttackResult::Hit;

	if (LastResult == EGPAttackResult::Parried && Tuning)
	{
		if (Attacker && Counters.Add(ContactTime, CounterDelay, Tuning->CounterSpacing, Tuning->CounterCap))
		{
			CounterTargets.Add(Attacker);
		}
	}
	// The defensive contact settles first; listeners then pay out the counter's rewards (section 7).
	OnAttackResolved.Broadcast(LastResult, Attacker);
	return LastResult;
}

void UGPDefendComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const double Time = Now();
	Machine.Advance(Time);
	for (int32 Due = Counters.PopDue(Time); Due > 0 && CounterTargets.Num() > 0; --Due)
	{
		const TWeakObjectPtr<AActor> Target = CounterTargets[0];
		CounterTargets.RemoveAt(0);
		// If the owner is already dead the parry still protected, scored and staggered (section 7).
		if (Target.IsValid())
		{
			OnCounterDue.Broadcast(Target.Get());
		}
	}
}

EGPDefendState UGPDefendComponent::GetState() const
{
	switch (Machine.GetState())
	{
	case GP::Defend::EState::ParryWindow: return EGPDefendState::ParryWindow;
	case GP::Defend::EState::Block: return EGPDefendState::Block;
	case GP::Defend::EState::Recovery: return EGPDefendState::Recovery;
	default: return EGPDefendState::Idle;
	}
}

const TCHAR* UGPDefendComponent::StateName(EGPDefendState InState)
{
	switch (InState)
	{
	case EGPDefendState::Idle: return TEXT("Idle");
	case EGPDefendState::ParryWindow: return TEXT("Parry window");
	case EGPDefendState::Block: return TEXT("Block");
	case EGPDefendState::Recovery: return TEXT("Recovery");
	}
	return TEXT("?");
}
