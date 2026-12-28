#pragma once

#include "CoreMinimal.h"
#include "WcCameraShakeTypes.generated.h"

/** 单次播放使用的相机震动参数。 */
USTRUCT(BlueprintType)
struct GAMEANIMATIONSAMPLE_API FWcCameraShakeOverride
{
	GENERATED_BODY()

	/** 振荡时长（秒）。负值表示持续振荡，0 表示不振荡。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera|Camera Shake", meta=(Units="s"))
	float OscillationDuration = 1.f;

	/** 振荡淡入时间（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera|Camera Shake", meta=(ClampMin="0", Units="s"))
	float OscillationBlendInTime = 0.1f;

	/** 振荡淡出时间（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera|Camera Shake", meta=(ClampMin="0", Units="s"))
	float OscillationBlendOutTime = 0.2f;

	/** 震动强度倍率，1 表示原始强度。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera|Camera Shake")
	float Scale = 1.f;
};
