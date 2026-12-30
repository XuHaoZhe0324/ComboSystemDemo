#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameAnimationSample/HitSystem/DamageHitTypes.h"
#include "WcBoneHitReactionConfig.generated.h"

class UAnimSequence;
class USkeletalMesh;

USTRUCT(BlueprintType)
struct GAMEANIMATIONSAMPLE_API FWcBoneHitLink
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Reaction")
	FName Bone = NAME_None;

	/** 这一节的局部旋转贡献，父骨骼的旋转还会传递给子骨骼。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Reaction", meta=(ClampMin="0", ClampMax="1"))
	float Weight = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Reaction", meta=(ClampMin="0", Units="s"))
	float Delay = 0.f;
};

USTRUCT(BlueprintType)
struct GAMEANIMATIONSAMPLE_API FWcBoneHitRegion
{
	GENERATED_BODY()

	/** 从命中骨骼向父级查找，使用最近匹配的部位。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Reaction")
	TArray<FName> HitBones;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Reaction", meta=(TitleProperty="Bone"))
	TArray<FWcBoneHitLink> Links;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Reaction", meta=(ClampMin="0", Units="deg"))
	float PeakAngle = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Reaction", meta=(ClampMin="0.01", Units="s"))
	float RecoveryTime = 0.3f;
};

/** 未指定资产时使用 UEFN Mannequin 的默认配置。 */
UCLASS(BlueprintType)
class GAMEANIMATIONSAMPLE_API UWcBoneHitReactionConfig : public UDataAsset
{
	GENERATED_BODY()

public:
	UWcBoneHitReactionConfig();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Reaction")
	TMap<EHitImpact, float> ImpactScales;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Reaction")
	TArray<FWcBoneHitRegion> Regions;

	/** 连续受击时，单根骨骼叠加旋转的上限。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Reaction", meta=(ClampMin="0", ClampMax="90", Units="deg"))
	float MaxBoneAngle = 15.f;

#if WITH_EDITORONLY_DATA
	/** 仅用于受击配置编辑器。清空后使用默认人偶。 */
	UPROPERTY(EditAnywhere, Category="Preview", meta=(DisplayName="预览模型"))
	TSoftObjectPtr<USkeletalMesh> PreviewMesh;

	/** 清空或骨架不兼容时使用模型的参考姿势。 */
	UPROPERTY(EditAnywhere, Category="Preview", meta=(DisplayName="基础动画"))
	TSoftObjectPtr<UAnimSequence> PreviewAnimation;

	/** 基础动画采样时间，独立于受击时间轴。 */
	UPROPERTY(EditAnywhere, Category="Preview", meta=(DisplayName="采样时间", ClampMin="0", Units="s"))
	float PreviewTime = 0.f;
#endif
};
