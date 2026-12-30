#pragma once

#include "CoreMinimal.h"
#include "GameAnimationSample/HitSystem/DamageHitTypes.h"

class UWcBoneHitReactionConfig;
struct FCompactPose;

/** 组件空间的旋转向量，长度为弧度。快照不持有 UObject。 */
struct FWcBoneHitDeltas
{
	using FRotations = TMap<FName, FVector>;
	FRotations Direct;
	// 按截断节点、原始受力骨骼分别记录本级扣除量。不同部位可共用同一受力骨骼。
	TMap<FName, FRotations> Removed;
};

struct FWcBoneHitRotations : FWcBoneHitDeltas
{
	using FWeights = TMap<FName, float>;
	struct FPositionLayer : FWcBoneHitDeltas
	{
		TSharedPtr<const FWeights> Weights;
	};
	TArray<FPositionLayer> PositionLayers;
	bool bHasUnrestrictedHits = false;
	double Limit = UE_DOUBLE_PI;

	void Reset() { Direct.Reset(); Removed.Reset(); PositionLayers.Reset(); bHasUnrestrictedHits = false; }
};

class GAMEANIMATIONSAMPLE_API FWcBoneHitReactionCaculate
{
public:
#if WITH_EDITOR
	/** Optional per-joint measurements for the configuration preview. */
	struct FJointDebug
	{
		FVector Lever;
		FVector Axis;
	};
#endif
	static FVector GetAttackDirection(const FDamageHitContext& Context, const AActor& Target);
	void AddHit(const USkeletalMeshComponent& Mesh, const UWcBoneHitReactionConfig& Config,
		FName Bone, const FVector& Point, const FVector& Direction, EHitImpact Impact, double Time
#if WITH_EDITOR
		, TMap<FName, FJointDebug>* DebugJoints = nullptr
#endif
	);
	void Sample(double Time, float MaxBoneAngle, FWcBoneHitRotations& OutRotations, bool bDirectOnly = false);
	void Reset() { Impulses.Reset(); }

	static void ApplyToPose(FCompactPose& Pose, const FWcBoneHitRotations& Rotations, float Alpha);

private:
	struct FImpulse
	{
		FName Bone;
		FVector Rotation;
		double Start;
		float Duration;
		TArray<TPair<FName, float>> Reductions = {};
		TSharedPtr<const FWcBoneHitRotations::FWeights> PositionWeights = nullptr;
	};

	TArray<FImpulse> Impulses;
};
