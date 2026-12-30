#pragma once

#include "CoreMinimal.h"
#include "GameAnimationSample/Animation/WcBoneHitReactionCaculate.h"

struct FWcHitBoneReading
{
	FName Bone;
	double PeakTime = 0.;
	double Peak = 0.;
	double Current = 0.;
	double InheritedPoseAngle = 0.;
	double SignedRadians = 0.;
	bool bAtLimit = false;
	bool bLimited = false;
	bool bMissing = false;
};

// One immutable hit. Seek samples a copy because the runtime calculator removes expired impulses.
struct FWcBoneHitPreview
{
	static int32 FindRegion(const USkeletalMesh* Mesh, const UWcBoneHitReactionConfig& Config, FName Bone);
	void Build(const USkeletalMeshComponent& Source, const UWcBoneHitReactionConfig& Config,
		int32 Index, FName HitBone, const FVector& Point, const FVector& Force, EHitImpact Impact);
	void Seek(double Seconds, USkeletalMeshComponent& Source, class UPoseableMeshComponent& Output);

	TArray<FWcHitBoneReading> Readings;
	TMap<FName, FWcBoneHitReactionCaculate::FJointDebug> Joints;
	FString Warning;
	double Duration = 0.;
	double Position = 0.;
	double PeakTime = 0.;

private:
	FWcBoneHitReactionCaculate Hit;
	float Limit = 0.f;
};
