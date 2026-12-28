#pragma once

#include "CoreMinimal.h"
#include "GameAnimationSample/HitSystem/DamageHitTypes.h"

class UWcBoneHitReactionConfig;
struct FCompactPose;

/** 组件空间的旋转向量，长度为弧度。快照不持有 UObject。 */
using FWcBoneHitRotations = TMap<FName, FVector>;

class GAMEANIMATIONSAMPLE_API FWcBoneHitReactionCaculate
{
public:
	static FVector GetAttackDirection(const FDamageHitContext& Context, const AActor& Target);
	void AddHit(const USkeletalMeshComponent& Mesh, const UWcBoneHitReactionConfig& Config,
		FName Bone, const FVector& Point, const FVector& Direction, EHitImpact Impact, double Time);
	void Sample(double Time, float MaxBoneAngle, FWcBoneHitRotations& OutRotations);
	void Reset() { Impulses.Reset(); }

	static void ApplyToPose(FCompactPose& Pose, const FWcBoneHitRotations& Rotations, float Alpha);

private:
	struct FImpulse
	{
		FName Bone;
		FVector Rotation;
		double Start;
		float Duration;
	};

	TArray<FImpulse> Impulses;
};
