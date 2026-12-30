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

	TMap<FName, float> Inheritance;
	TSharedPtr<FWcBoneHitRotations::FWeights> Positions;
	for (const auto& Rule : Region->InheritanceOverrides)
	{
		if (Rule.Bone.IsNone() || Inheritance.Contains(Rule.Bone) || Mesh.GetBoneIndex(Rule.Bone) == INDEX_NONE) continue;
		Inheritance.Add(Rule.Bone, FMath::Clamp(Rule.InheritWeight, 0.f, 1.f));
		if (Rule.PositionInheritWeight < 1.f)
		{
			if (!Positions) Positions = MakeShared<FWcBoneHitRotations::FWeights>();
			Positions->Add(Rule.Bone, FMath::Max(0.f, Rule.PositionInheritWeight));
		}
	}
	for (const FWcBoneHitLink& Link : Region->Links)
	{
		if (Link.Weight <= 0.f || Mesh.GetBoneIndex(Link.Bone) == INDEX_NONE) continue;
		const FVector Lever = (Point - Mesh.GetBoneLocation(Link.Bone)).GetClampedToMaxSize(25.0);
		const FVector Torque = FVector::CrossProduct(Lever, Force) / 25.0;
		const FVector Axis = Mesh.GetComponentTransform().InverseTransformVectorNoScale((Bend + Torque * .65).GetSafeNormal());
#if WITH_EDITOR
		if (DebugJoints) DebugJoints->Add(Link.Bone, FJointDebug{Lever, Axis});
#endif
		auto& Impulse = Impulses.Add_GetRef({Link.Bone, Axis * (Angle * Link.Weight), Time + Link.Delay, Region->RecoveryTime});
		Impulse.PositionWeights = Positions;
		// Freeze the rule on this hit. A rule at the source itself cannot suppress its own motion.
		for (const auto& Rule : Inheritance)
		{
			if (Rule.Key == Link.Bone || Rule.Value >= 1.f) continue;
			float Removed = 1.f - Rule.Value;
			FName Parent = Mesh.GetParentBone(Rule.Key);
			while (Removed > 0.f && !Parent.IsNone() && Parent != Link.Bone)
			{
				Removed *= Inheritance.FindRef(Parent, 1.f);
				Parent = Mesh.GetParentBone(Parent);
			}
			if (Parent == Link.Bone && Removed > 0.f) Impulse.Reductions.Emplace(Rule.Key, Removed);
		}
	}
}

void FWcBoneHitReactionCaculate::Sample(double Time, float MaxBoneAngle, FWcBoneHitRotations& OutRotations, bool bDirectOnly)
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
		const FVector Rotation = I.Rotation * Weight;
		auto Accumulate = [&](FWcBoneHitDeltas& Deltas)
		{
			Deltas.Direct.FindOrAdd(I.Bone, FVector::ZeroVector) += Rotation;
			if (bDirectOnly) return;
			for (const auto& Reduction : I.Reductions)
			{
				Deltas.Removed.FindOrAdd(Reduction.Key).FindOrAdd(I.Bone, FVector::ZeroVector) += Rotation * Reduction.Value;
			}
		};
		Accumulate(OutRotations);
		if (!I.PositionWeights) OutRotations.bHasUnrestrictedHits = true;
		if (!bDirectOnly && I.PositionWeights)
		{
			auto* Layer = OutRotations.PositionLayers.FindByPredicate([&](const auto& Item)
			{
				return Item.Weights == I.PositionWeights || Item.Weights->OrderIndependentCompareEqual(*I.PositionWeights);
			});
			if (!Layer)
			{
				Layer = &OutRotations.PositionLayers.AddDefaulted_GetRef();
				Layer->Weights = I.PositionWeights;
			}
			Accumulate(*Layer);
		}
	}
	const double Limit = FMath::DegreesToRadians(FMath::Clamp(MaxBoneAngle, 0.f, 90.f));
	OutRotations.Limit = Limit;
	for (auto& Pair : OutRotations.Direct)
	{
		// Apply the same limiting ratio to each hit's share of this joint.
		if ((!OutRotations.Removed.IsEmpty() || !OutRotations.PositionLayers.IsEmpty()) && Pair.Value.SizeSquared() > Limit * Limit)
		{
			const double Ratio = Limit / Pair.Value.Size();
			auto ScaleRemoved = [&](FWcBoneHitDeltas& Deltas)
			{
				for (auto& Rule : Deltas.Removed)
					if (auto* Value = Rule.Value.Find(Pair.Key)) *Value *= Ratio;
			};
			ScaleRemoved(OutRotations);
			for (auto& Layer : OutRotations.PositionLayers)
			{
				if (auto* Value = Layer.Direct.Find(Pair.Key)) *Value *= Ratio;
				ScaleRemoved(Layer);
			}
		}
		Pair.Value = Pair.Value.GetClampedToMaxSize(Limit);
	}
}

namespace
{
void ApplyHitRotations(FCompactPose& Pose, const FWcBoneHitRotations& Rotations, float Alpha)
{
	if (Rotations.Direct.IsEmpty() || Alpha <= 0.f) return;

	const FBoneContainer& Bones = Pose.GetBoneContainer();
	const auto BoneName = [&](FCompactPoseBoneIndex Index)
	{
		return Bones.GetReferenceSkeleton().GetBoneName(Bones.MakeMeshPoseIndex(Index).GetInt());
	};
	const auto Delta = [Scale = double(FMath::Min(Alpha, 1.f)), Limit = Rotations.Limit](FVector V)
	{
		if (V.IsNearlyZero()) return FQuat::Identity;
		const double Angle = V.Size();
		return FQuat(V / Angle, FMath::Min(Angle, Limit) * Scale);
	};
	// 先改子骨骼，求父空间时读取的仍是原始姿势。遍历紧凑姿势会自动跳过 LOD 裁掉的骨骼。
	for (const FCompactPoseBoneIndex Index : Pose.ForEachBoneIndexReverse())
	{
		const FName Name = BoneName(Index);
		const FVector* Rotation = Rotations.Direct.Find(Name);
		const auto* Rule = Rotations.Removed.IsEmpty() ? nullptr : Rotations.Removed.Find(Name);
		if (!Rule && (!Rotation || Rotation->IsNearlyZero())) continue;

		FQuat ParentRotation = FQuat::Identity;
		FQuat Incoming = FQuat::Identity, Filtered = FQuat::Identity;
		FWcBoneHitRotations::FRotations Upstream;
		for (auto Parent = Pose.GetParentBoneIndex(Index); Parent.IsValid(); Parent = Pose.GetParentBoneIndex(Parent))
		{
			ParentRotation = Pose[Parent].GetRotation() * ParentRotation;
			if (!Rule) continue;
			// Reconstruct both parent deltas in the same root-to-leaf order, even
			// when different axes or overlapping hits make rotations non-commutative.
			const FName Ancestor = BoneName(Parent);
			if (const FVector* Direct = Rotations.Direct.Find(Ancestor))
			{
				const FVector Passed = *Direct - Upstream.FindRef(Ancestor, FVector::ZeroVector);
				Incoming = Delta(Passed) * Incoming;
				Filtered = Delta(Passed - Rule->FindRef(Ancestor, FVector::ZeroVector)) * Filtered;
			}
			if (const auto* Previous = Rotations.Removed.Find(Ancestor))
			{
				for (const auto& Pair : *Previous) Upstream.FindOrAdd(Pair.Key, FVector::ZeroVector) += Pair.Value;
			}
		}
		FQuat Local = FQuat::Identity;
		if (Rotation && !Rotation->IsNearlyZero())
		{
			const double Angle = Rotation->Size();
			const FVector LocalAxis = ParentRotation.UnrotateVector(*Rotation / Angle);
			Local = FQuat(LocalAxis, Angle * FMath::Min(Alpha, 1.f));
		}
		if (Rule)
		{
			const FQuat Correction = Incoming.Inverse() * Filtered;
			Local = ParentRotation.Inverse() * Correction * ParentRotation * Local;
		}
		Pose[Index].SetRotation((Local * Pose[Index].GetRotation()).GetNormalized());
	}
}

// Evaluate the same rotation solver with a subset of hit sources removed. A
// rotation about a moving parent cannot be isolated by adding world offsets.
struct FPositionPose
{
	TArray<int32> Excluded;
	TArray<FTransform> Components;
};

void BuildComponents(const FCompactPose& Local, TArray<FTransform>& Components)
{
	Components.SetNumUninitialized(Local.GetNumBones());
	for (const auto Index : Local.ForEachBoneIndex())
	{
		const auto Parent = Local.GetParentBoneIndex(Index);
		Components[Index.GetInt()] = Parent.IsValid() ? Local[Index] * Components[Parent.GetInt()] : Local[Index];
	}
}
}

void FWcBoneHitReactionCaculate::ApplyToPose(FCompactPose& Pose, const FWcBoneHitRotations& Rotations, float Alpha)
{
	if (Rotations.Direct.IsEmpty() || Alpha <= 0.f) return;
	const auto& Layers = Rotations.PositionLayers;
	if (Layers.IsEmpty())
	{
		ApplyHitRotations(Pose, Rotations, Alpha);
		return;
	}

	const auto& Bones = Pose.GetBoneContainer();
	TMap<int32, TArray<float>> Gates;
	for (int32 L = 0; L < Layers.Num(); ++L)
	{
		for (const auto& Rule : *Layers[L].Weights)
		{
			const int32 MeshIndex = Bones.GetReferenceSkeleton().FindBoneIndex(Rule.Key);
			if (MeshIndex == INDEX_NONE) continue;
			const auto Index = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
			if (!Index.IsValid() || !Pose.GetParentBoneIndex(Index).IsValid()) continue;
			auto& Weights = Gates.FindOrAdd(Index.GetInt());
			if (Weights.IsEmpty()) Weights.Init(1.f, Layers.Num());
			Weights[L] = Rule.Value;
		}
	}
	if (Gates.IsEmpty())
	{
		ApplyHitRotations(Pose, Rotations, Alpha);
		return;
	}

	FCompactPose Base;
	Base.SetBoneContainer(&Bones);
	Base.CopyBonesFrom(Pose);
	ApplyHitRotations(Pose, Rotations, Alpha);
	TArray<FTransform> Full;
	BuildComponents(Pose, Full);
	TArray<FPositionPose> Cache;
	auto ComponentsFor = [&](const TArray<int32>& Excluded) -> const TArray<FTransform>&
	{
		if (Excluded.IsEmpty()) return Full;
		for (const auto& Item : Cache)
			if (Item.Excluded == Excluded) return Item.Components;

		auto& Item = Cache.AddDefaulted_GetRef();
		Item.Excluded = Excluded;
		// The common single-hit case excludes every impulse. No second solve is needed.
		if (!Rotations.bHasUnrestrictedHits && Excluded.Num() == Layers.Num())
		{
			BuildComponents(Base, Item.Components);
			return Item.Components;
		}
		FWcBoneHitRotations Filtered;
		Filtered.Direct = Rotations.Direct;
		Filtered.Removed = Rotations.Removed;
		Filtered.Limit = Rotations.Limit;
		for (int32 L : Excluded)
		{
			for (const auto& Pair : Layers[L].Direct) Filtered.Direct[Pair.Key] -= Pair.Value;
			for (const auto& Rule : Layers[L].Removed)
				for (const auto& Pair : Rule.Value) Filtered.Removed[Rule.Key][Pair.Key] -= Pair.Value;
		}
		for (auto& Pair : Filtered.Direct)
		{
			const double Size = Pair.Value.Size();
			if (Size <= Filtered.Limit) continue;
			const double Ratio = Filtered.Limit / Size;
			Pair.Value *= Ratio;
			for (auto& Rule : Filtered.Removed)
				if (auto* Value = Rule.Value.Find(Pair.Key)) *Value *= Ratio;
		}
		FCompactPose Scratch;
		Scratch.SetBoneContainer(&Bones);
		Scratch.CopyBonesFrom(Base);
		ApplyHitRotations(Scratch, Filtered, Alpha);
		BuildComponents(Scratch, Item.Components);
		return Item.Components;
	};

	// Blend component-space segment vectors. With one layer this is simply
	// Lerp(filtered, full, weight). Equal weights share a pose, so simultaneous
	// hits are independent of arrival order. Upstream gates affect earlier
	// segments only, preserving displacement generated below each gate.
	TArray<FVector> Offsets;
	Offsets.Init(FVector::ZeroVector, Pose.GetNumBones());
	TArray<float> Weights;
	TArray<int32> Excluded;
	for (const auto Index : Pose.ForEachBoneIndex())
	{
		const int32 Id = Index.GetInt();
		const auto Parent = Pose.GetParentBoneIndex(Index);
		if (!Parent.IsValid()) continue;
		const int32 ParentId = Parent.GetInt();
		Offsets[Id] = Offsets[ParentId];
		const auto* Gate = Gates.Find(Id);
		if (!Gate) continue;
		Weights = *Gate;
		FVector Target = FVector::ZeroVector;
		int32 End = Id;
		for (auto Ancestor = Parent; Ancestor.IsValid(); Ancestor = Pose.GetParentBoneIndex(Ancestor))
		{
			const int32 Start = Ancestor.GetInt();
			const auto* Previous = Gates.Find(Start);
			if (!Previous && Pose.GetParentBoneIndex(Ancestor).IsValid()) continue;
			float Low = 0.f;
			while (Low < 1.f)
			{
				float High = 1.f;
				Excluded.Reset();
				for (int32 L = 0; L < Layers.Num(); ++L)
				{
					if (Weights[L] <= Low) Excluded.Add(L);
					else High = FMath::Min(High, Weights[L]);
				}
				const auto& CS = ComponentsFor(Excluded);
				Target += (CS[End].GetLocation() - CS[Start].GetLocation()) * (double(High) - Low);
				Low = High;
			}
			if (!Previous)
			{
				Target += Full[Start].GetLocation();
				break;
			}
			for (int32 L = 0; L < Layers.Num(); ++L) Weights[L] *= (*Previous)[L];
			End = Start;
		}
		const FVector Correction = Target - Full[Id].GetLocation() - Offsets[ParentId];
		if (Correction.IsNearlyZero()) continue;
		const FVector Local = Full[ParentId].InverseTransformVector(Correction);
		Pose[Index].AddToTranslation(Local);
		Offsets[Id] += Full[ParentId].TransformVector(Local);
	}
}
