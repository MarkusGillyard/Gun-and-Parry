// Copyright 2026-2027 Cinqic. All rights reserved.

#include "Data/GPTuning.h"

#include "UObject/UnrealType.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

namespace
{
	bool ReadNumber(const FProperty* Property, const void* Container, double& OutValue)
	{
		if (const FFloatProperty* Float = CastField<FFloatProperty>(Property))
		{
			OutValue = Float->GetPropertyValue_InContainer(Container);
			return true;
		}
		if (const FIntProperty* Int = CastField<FIntProperty>(Property))
		{
			OutValue = Int->GetPropertyValue_InContainer(Container);
			return true;
		}
		return false;
	}

	void Require(bool bOk, const TCHAR* Rule, TArray<FString>& OutErrors)
	{
		if (!bOk)
		{
			OutErrors.Add(Rule);
		}
	}
}

int32 UGPTuning::CountRangedProperties(TArray<FString>* OutMissing) const
{
	int32 Count = 0;
#if WITH_METADATA
	for (TFieldIterator<FProperty> It(GetClass()); It; ++It)
	{
		double Unused = 0.0;
		if (!ReadNumber(*It, this, Unused))
		{
			continue;
		}
		if (It->HasMetaData(TEXT("ClampMin")) && It->HasMetaData(TEXT("ClampMax")))
		{
			++Count;
		}
		else if (OutMissing)
		{
			OutMissing->Add(It->GetName());
		}
	}
#endif
	return Count;
}

bool UGPTuning::Validate(TArray<FString>& OutErrors) const
{
	const int32 Before = OutErrors.Num();

#if WITH_METADATA
	for (TFieldIterator<FProperty> It(GetClass()); It; ++It)
	{
		double Value = 0.0;
		if (!ReadNumber(*It, this, Value))
		{
			continue;
		}
		const FString& MinText = It->GetMetaData(TEXT("ClampMin"));
		const FString& MaxText = It->GetMetaData(TEXT("ClampMax"));
		if (MinText.IsEmpty() || MaxText.IsEmpty())
		{
			OutErrors.Add(FString::Printf(TEXT("%s has no ClampMin/ClampMax"), *It->GetName()));
			continue;
		}
		const double Min = FCString::Atod(*MinText);
		const double Max = FCString::Atod(*MaxText);
		if (Value < Min || Value > Max)
		{
			OutErrors.Add(FString::Printf(TEXT("%s is %g, outside %s to %s"), *It->GetName(), Value, *MinText, *MaxText));
		}
	}
#endif

	// Rules that tie values to each other.
	Require(StartMagazine <= Magazine, TEXT("StartMagazine must not exceed Magazine"), OutErrors);
	Require(StartReserve <= ReserveMax, TEXT("StartReserve must not exceed ReserveMax"), OutErrors);
	Require(FovMin <= FirstPersonFov && FirstPersonFov <= FovMax, TEXT("FirstPersonFov must lie between FovMin and FovMax"), OutErrors);
	Require(GreenRangeMin <= GreenRangeMax, TEXT("GreenRangeMin must not exceed GreenRangeMax"), OutErrors);
	Require(SpawnDistanceMin <= SpawnDistanceMax, TEXT("SpawnDistanceMin must not exceed SpawnDistanceMax"), OutErrors);
	Require(RageDuration <= RageMaxDuration, TEXT("RageDuration must not exceed RageMaxDuration"), OutErrors);
	Require(RageMultiplierStart <= RageMultiplierCap, TEXT("RageMultiplierStart must not exceed RageMultiplierCap"), OutErrors);
	Require(RedLungeReach >= RedLungeRange, TEXT("RedLungeReach must be at least RedLungeRange"), OutErrors);
	Require(AssistParryWindow >= ParryWindow, TEXT("AssistParryWindow must be at least ParryWindow"), OutErrors);

	return OutErrors.Num() == Before;
}

GP::Waves::FEndlessRule UGPTuning::GetEndlessRule() const
{
	GP::Waves::FEndlessRule Rule;
	Rule.StandardCredits = EndlessStandardCredits;
	Rule.BossEvery = EndlessBossEvery;
	Rule.BossesPerBossWave = EndlessBossesPerBossWave;
	Rule.MaxAlive = EndlessMaxAlive;
	Rule.AttackSlots = EndlessAttackSlots;
	return Rule;
}

#if WITH_EDITOR
EDataValidationResult UGPTuning::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	TArray<FString> Errors;
	if (!Validate(Errors))
	{
		for (const FString& Error : Errors)
		{
			Context.AddError(FText::FromString(Error));
		}
		Result = EDataValidationResult::Invalid;
	}
	return Result;
}
#endif
