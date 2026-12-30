#include "BoneHitReactionPreview.h"

#include "BonePose.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameAnimationSample/Animation/WcBoneHitReactionConfig.h"

// Route the editor selection to the same nearest configured ancestor as AddHit.
int32 FWcBoneHitPreview::FindRegion(const USkeletalMesh* Mesh, const UWcBoneHitReactionConfig& Config, FName Bone)
{
	if (!Mesh) return INDEX_NONE;
	const auto& Ref = Mesh->GetRefSkeleton();
	for (int32 Id = Ref.FindBoneIndex(Bone); Id != INDEX_NONE; Id = Ref.GetParentIndex(Id))
	{
		const FName Parent = Ref.GetBoneName(Id);
		const int32 Index = Config.Regions.IndexOfByPredicate([Parent](const auto& R) { return R.HitBones.Contains(Parent); });
		if (Index != INDEX_NONE) return Index;
	}
	return INDEX_NONE;
}

void FWcBoneHitPreview::Build(const USkeletalMeshComponent& Source, const UWcBoneHitReactionConfig& Config,
	int32 Index, FName HitBone, const FVector& Point, const FVector& Force, EHitImpact Impact)
{
	*this = FWcBoneHitPreview();
	if (!Config.Regions.IsValidIndex(Index))
	{
		Warning = TEXT("请先添加受击部位");
		return;
	}
	const auto& Region = Config.Regions[Index];
	if (HitBone.IsNone() || Source.GetBoneIndex(HitBone) == INDEX_NONE)
	{
		Warning = TEXT("请在 Hit Bones 中指定模型上存在的骨骼");
		return;
	}
	const int32 Match = FindRegion(Source.GetSkeletalMeshAsset(), Config, HitBone);
	if (Match != Index)
	{
		Warning = Match == INDEX_NONE ? TEXT("该骨骼及其父级未配置命中部位")
			: FString::Printf(TEXT("命中骨骼重复，运行时优先使用 Regions [%d]"), Match);
		return;
	}

	Limit = Config.MaxBoneAngle;
	Hit.AddHit(Source, Config, HitBone, Point, Force, Impact, 0., &Joints);
	for (const auto& Link : Region.Links)
	{
		if (Readings.ContainsByPredicate([&](const auto& Row) { return Row.Bone == Link.Bone; })) continue;
		auto& Row = Readings.AddDefaulted_GetRef();
		Row.Bone = Link.Bone;
		Row.bMissing = Source.GetBoneIndex(Link.Bone) == INDEX_NONE;
	}

	// Measure the runtime response, including coincident links. Sample each link's own
	// interval so long delays cannot hide a short response. No duplicate spring equation.
	FWcBoneHitRotations Raw, Clamped;
	auto Measure = [&](double Time)
	{
		auto Copy = Hit;
		Copy.Sample(Time, 90.f, Raw);
		Copy = Hit;
		Copy.Sample(Time, Limit, Clamped);
		for (auto& Row : Readings)
		{
			const double Angle = FMath::RadiansToDegrees(Clamped.FindRef(Row.Bone, FVector::ZeroVector).Size());
			Row.bLimited |= FMath::RadiansToDegrees(Raw.FindRef(Row.Bone, FVector::ZeroVector).Size()) > Angle + 1.e-4;
			if (Angle > Row.Peak + 1.e-6 || (Angle > 0. && FMath::IsNearlyEqual(Angle, Row.Peak, 1.e-6) && Time < Row.PeakTime))
			{
				Row.Peak = Angle;
				Row.PeakTime = Time;
			}
		}
	};
	TSet<float> Delays;
	for (const auto& Link : Region.Links)
	{
		if (Link.Weight <= 0 || Source.GetBoneIndex(Link.Bone) == INDEX_NONE || Region.RecoveryTime <= 0) continue;
		if (Delays.Contains(Link.Delay)) continue;
		Delays.Add(Link.Delay);
		Duration = FMath::Max(Duration, double(Link.Delay) + Region.RecoveryTime);
		constexpr int32 Samples = 256;
		for (int32 Step = 0; Step < Samples; ++Step)
		{
			Measure(Link.Delay + double(Region.RecoveryTime) * Step / Samples);
		}
	}
	double Largest = 0.;
	for (const auto& Row : Readings)
	{
		if (Row.Peak > Largest)
		{
			Largest = Row.Peak;
			PeakTime = Row.PeakTime;
		}
	}
	if (Largest <= 0.) Warning = TEXT("当前无旋转，请检查冲击倍率、角度上限和骨骼权重");
}

void FWcBoneHitPreview::Seek(double Seconds, USkeletalMeshComponent& Source, UPoseableMeshComponent& Output)
{
	Position = FMath::Clamp(Seconds, 0., Duration);
	if (!Output.RequiredBones.IsValid()) return;
	FWcBoneHitRotations Rotations;
	auto Copy = Hit;
	Copy.Sample(Position, Limit, Rotations);
	FMemMark Mark(FMemStack::Get());
	FCompactPose Pose;
	Pose.SetBoneContainer(&Output.RequiredBones);
	const auto Base = Source.GetBoneSpaceTransformsView();
	if (Base.Num() != Output.BoneSpaceTransforms.Num() || Base.Num() != Pose.GetNumBones()) return;
	// UPoseableMeshComponent's RequiredBones contains every mesh bone in mesh order.
	for (const auto Bone : Pose.ForEachBoneIndex()) Pose[Bone] = Base[Bone.GetInt()];
	FWcBoneHitReactionCaculate::ApplyToPose(Pose, Rotations, 1.f);
	for (const auto Bone : Pose.ForEachBoneIndex()) Output.BoneSpaceTransforms[Bone.GetInt()] = Pose[Bone];
	Output.RefreshBoneTransforms();

	for (auto& Row : Readings)
	{
		if (Row.bMissing) continue;
		const FVector Rotation = Rotations.FindRef(Row.Bone, FVector::ZeroVector);
		Row.Current = FMath::RadiansToDegrees(Rotation.Size());
		Row.bAtLimit = Row.bLimited && FMath::IsNearlyEqual(Row.Current, double(Limit), 1.e-4);
		if (const auto* Joint = Joints.Find(Row.Bone))
		{
			Row.SignedRadians = FVector::DotProduct(Rotation, Joint->Axis);
		}
		const int32 Bone = Source.GetBoneIndex(Row.Bone);
		const FQuat Original = Source.GetComponentSpaceTransforms()[Bone].GetRotation();
		Row.InheritedPoseAngle = FMath::RadiansToDegrees(Original.AngularDistance(Output.GetComponentSpaceTransforms()[Bone].GetRotation()));
	}
}
