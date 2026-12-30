#include "WcBoneHitReactionCaculate.h"

#include "WcBoneHitReactionConfig.h"
#include "BonePose.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"

FVector FWcBoneHitReactionCaculate::GetAttackDirection(const FDamageHitContext& Context, const AActor& Target)
{
	const FHitResult& Hit = Context.Hit;
	FVector Direction = Hit.TraceEnd - Hit.TraceStart;
	if (Direction.IsNearlyZero() && IsValid(Context.Attacker))
	{
		Direction = Target.GetActorLocation() - Context.Attacker->GetActorLocation();
	}
	return Direction.GetSafeNormal(UE_SMALL_NUMBER, -Hit.ImpactNormal);
}

void FWcBoneHitReactionCaculate::AddHit(const USkeletalMeshComponent& Mesh, const UWcBoneHitReactionConfig& Config,
	FName Bone, const FVector& Point, const FVector& Direction, EHitImpact Impact, double Time
#if WITH_EDITOR
	, TMap<FName, FJointDebug>* DebugJoints
#endif
)
{
	const float Scale = Config.ImpactScales.FindRef(Impact);
	if (Scale <= 0.f || Direction.IsNearlyZero() || Mesh.GetBoneIndex(Bone) == INDEX_NONE)
	{
		return;
	}

	const FWcBoneHitRegion* Region = nullptr;
	for (FName Parent = Bone; !Parent.IsNone() && !Region; Parent = Mesh.GetParentBone(Parent))
	{
		Region = Config.Regions.FindByPredicate([Parent](const FWcBoneHitRegion& Item)
		{
			return Item.HitBones.Contains(Parent);
		});
	}
	if (!Region || Region->RecoveryTime <= 0.f || Region->PeakAngle <= 0.f) return;

	// 首次重叠时 ImpactPoint 可能位于检测体中心，限制力臂以避免极端扭转。
	const FVector Up = Mesh.GetUpVector();
	const FVector Forward = Mesh.GetOwner() ? Mesh.GetOwner()->GetActorForwardVector() : Mesh.GetRightVector();
	const FVector Force = Direction.GetSafeNormal();
	const FVector Bend = FVector::CrossProduct(Up, Force) + FVector::CrossProduct(Forward, Up) * FVector::DotProduct(Force, Up);
	const double Angle = FMath::DegreesToRadians(Region->PeakAngle * Scale);
	Impulses.RemoveAllSwap([Time](const FImpulse& I) { return Time >= I.Start + I.Duration; });

	for (const FWcBoneHitLink& Link : Region->Links)
	{
		if (Link.Weight <= 0.f || Mesh.GetBoneIndex(Link.Bone) == INDEX_NONE) continue;
		const FVector Lever = (Point - Mesh.GetBoneLocation(Link.Bone)).GetClampedToMaxSize(25.0);
		const FVector Torque = FVector::CrossProduct(Lever, Force) / 25.0;
		const FVector Axis = Mesh.GetComponentTransform().InverseTransformVectorNoScale((Bend + Torque * .65).GetSafeNormal());
#if WITH_EDITOR
		if (DebugJoints) DebugJoints->Add(Link.Bone, FJointDebug{Lever, Axis});
#endif
		Impulses.Add({Link.Bone, Axis * (Angle * Link.Weight), Time + Link.Delay, Region->RecoveryTime});
	}
}

void FWcBoneHitReactionCaculate::Sample(double Time, float MaxBoneAngle, FWcBoneHitRotations& OutRotations)
{
	OutRotations.Reset();
	for (int32 Index = Impulses.Num() - 1; Index >= 0; --Index)
	{
		const FImpulse& I = Impulses[Index];
		const double Age = Time - I.Start;
		if (Age >= I.Duration)
		{
			Impulses.RemoveAtSwap(Index, 1, EAllowShrinking::No);
			continue;
		}
		if (Age <= 0.0) continue;

		// 欠阻尼弹簧的解析响应。峰值约为 1，结束点回到 0，不依赖帧率或求值次数。
		const double Phase = 3.0 * UE_DOUBLE_PI * Age / I.Duration;
		const double Weight = 2.36 * FMath::Exp(-.7 * Phase) * FMath::Sin(Phase);
		OutRotations.FindOrAdd(I.Bone, FVector::ZeroVector) += I.Rotation * Weight;
	}
	const double Limit = FMath::DegreesToRadians(FMath::Clamp(MaxBoneAngle, 0.f, 90.f));
	for (auto& Pair : OutRotations)
	{
		Pair.Value = Pair.Value.GetClampedToMaxSize(Limit);
	}
}

void FWcBoneHitReactionCaculate::ApplyToPose(FCompactPose& Pose, const FWcBoneHitRotations& Rotations, float Alpha)
{
	if (Rotations.IsEmpty() || Alpha <= 0.f) return;

	const FBoneContainer& Bones = Pose.GetBoneContainer();
	// 先改子骨骼，求父空间时读取的仍是原始姿势。遍历紧凑姿势会自动跳过 LOD 裁掉的骨骼。
	for (const FCompactPoseBoneIndex Index : Pose.ForEachBoneIndexReverse())
	{
		const FName Name = Bones.GetReferenceSkeleton().GetBoneName(Bones.MakeMeshPoseIndex(Index).GetInt());
		const FVector* Rotation = Rotations.Find(Name);
		if (!Rotation || Rotation->IsNearlyZero()) continue;

		FQuat ParentRotation = FQuat::Identity;
		for (auto Parent = Pose.GetParentBoneIndex(Index); Parent.IsValid(); Parent = Pose.GetParentBoneIndex(Parent))
		{
			ParentRotation = Pose[Parent].GetRotation() * ParentRotation;
		}
		const double Angle = Rotation->Size();
		const FVector LocalAxis = ParentRotation.UnrotateVector(*Rotation / Angle);
		const FQuat Delta(LocalAxis, Angle * FMath::Min(Alpha, 1.f));
		Pose[Index].SetRotation((Delta * Pose[Index].GetRotation()).GetNormalized());
	}
}
