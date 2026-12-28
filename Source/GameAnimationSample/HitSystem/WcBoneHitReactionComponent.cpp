#include "WcBoneHitReactionComponent.h"

#include "DamageHitProcessComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameAnimationSample/Animation/WcBoneHitReactionConfig.h"
#include "GameAnimationSample/Character/WcCharacter.h"

UWcBoneHitReactionComponent::UWcBoneHitReactionComponent()
{
	bAutoActivate = true;
}

void UWcBoneHitReactionComponent::BeginPlay()
{
	Super::BeginPlay();
	const AWcCharacter* Character = Cast<AWcCharacter>(GetOwner());
	if (Character && IsValid(Character->DamageHitProcessComponent))
	{
		HitProcessor = Character->DamageHitProcessComponent;
		HitProcessor->OnHitReaction.AddUniqueDynamic(this, &ThisClass::HandleHit);
	}
}

void UWcBoneHitReactionComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (HitProcessor.IsValid())
	{
		HitProcessor->OnHitReaction.RemoveDynamic(this, &ThisClass::HandleHit);
	}
	HitProcessor.Reset();
	ResetReactions();
	Super::EndPlay(Reason);
}

const UWcBoneHitReactionConfig& UWcBoneHitReactionComponent::GetConfig() const
{
	return IsValid(Config) ? *Config : *GetDefault<UWcBoneHitReactionConfig>();
}

void UWcBoneHitReactionComponent::HandleHit(const FDamageHitContext& Context)
{
	if (!IsActive() || Context.Hit.BoneName.IsNone())
	{
		return;
	}

	const AWcCharacter* Character = Cast<AWcCharacter>(GetOwner());
	if (!IsValid(Character) || !IsValid(Character->GetMesh()) || !GetWorld())
	{
		return;
	}

	Caculate.AddHit(*Character->GetMesh(), GetConfig(), Context.Hit.BoneName, Context.Hit.ImpactPoint,
		FWcBoneHitReactionCaculate::GetAttackDirection(Context, *Character), Context.Impact, GetWorld()->GetTimeSeconds());
}

void UWcBoneHitReactionComponent::GetPoseSnapshot(FWcBoneHitRotations& OutRotations)
{
	check(IsInGameThread());
	if (!IsActive() || !GetWorld())
	{
		OutRotations.Reset();
		return;
	}
	Caculate.Sample(GetWorld()->GetTimeSeconds(), GetConfig().MaxBoneAngle, OutRotations);
}

void UWcBoneHitReactionComponent::ResetReactions()
{
	Caculate.Reset();
}
