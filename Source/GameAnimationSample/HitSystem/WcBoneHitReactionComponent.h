#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameAnimationSample/Animation/WcBoneHitReactionCaculate.h"
#include "WcBoneHitReactionComponent.generated.h"

class UDamageHitProcessComponent;
class UWcBoneHitReactionConfig;

UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class GAMEANIMATIONSAMPLE_API UWcBoneHitReactionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWcBoneHitReactionComponent();

	/** 留空使用 UEFN Mannequin 默认配置。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Bone Hit Reaction")
	TObjectPtr<UWcBoneHitReactionConfig> Config;

	UFUNCTION(BlueprintCallable, Category="Bone Hit Reaction")
	void ResetReactions();

	/** 仅在动画 PreUpdate 的游戏线程中调用。 */
	void GetPoseSnapshot(FWcBoneHitRotations& OutRotations);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UFUNCTION()
	void HandleHit(const FDamageHitContext& Context);

	const UWcBoneHitReactionConfig& GetConfig() const;
	TWeakObjectPtr<UDamageHitProcessComponent> HitProcessor;
	FWcBoneHitReactionCaculate Caculate;
};
