#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "DamageShapeComponent.h"
#include "AnimNotifyState_ShapeTrace.generated.h"

UCLASS(meta=(DisplayName="ShapeTrace (组合伤害检测)"))
class GAMEANIMATIONSAMPLE_API UAnimNotifyState_ShapeTrace : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UAnimNotifyState_ShapeTrace();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="ShapeTrace", meta=(TitleProperty="{Shape} | {SocketName}"))
	TArray<FDamageTraceBody> Shapes;

	/** 从首次检测开始计时，每隔指定秒数清空已命中列表。0 表示整个窗口对每个目标只命中一次。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="ShapeTrace", meta=(DisplayName="命中刷新间隔", ClampMin="0", Units="s"))
	float HitRefreshInterval = 0.f;

	// None keeps the original inline damage and light impact.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="ShapeTrace", meta=(GetOptions="GetHitEffectIds"))
	FName HitEffectId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="ShapeTrace", meta=(ClampMin="0", DisplayName="Base Damage (Hit Effect ID = None)"))
	float BaseDamage = 10.f;

	UFUNCTION()
	TArray<FString> GetHitEffectIds() const;

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;

#if WITH_EDITOR
	void DrawPreviewAtTime(FPrimitiveDrawInterface* PDI, USkeletalMeshComponent* MeshComp, const FAnimNotifyEvent& NotifyEvent, float Time) const;
	virtual void DrawInEditor(FPrimitiveDrawInterface* PDI, USkeletalMeshComponent* MeshComp, const UAnimSequenceBase* Animation, const FAnimNotifyEvent& NotifyEvent) const override;
#endif

private:
	static UDamageShapeComponent* FindTraceManager(USkeletalMeshComponent* Mesh);
};
