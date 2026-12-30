#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "CameraShake/WcCameraShakeTypes.h"
#include "WcCameraManager.generated.h"

class UFocusCameraModify;
class UWcCameraShake;

UCLASS(Blueprintable)
class GAMEANIMATIONSAMPLE_API AWcCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

public:
	AWcCameraManager();

	
	/*
	 * CameraShake 
	 */
	using APlayerCameraManager::StartCameraShake;
	virtual UCameraShakeBase* StartCameraShake(TSubclassOf<UCameraShakeBase> ShakeClass, const FAddCameraShakeParams& Params) override;

	/** 按触发顺序从早到晚返回当前相机上的所有活跃震动，包含淡出中的实例。 */
	UFUNCTION(BlueprintPure, Category="Camera|Camera Shake")
	TArray<UCameraShakeBase*> GetActiveCameraShakes() const;

	/** 返回仍在播放的项目震动中最近触发的一个，包含淡出中的实例。 */
	UFUNCTION(BlueprintPure, Category="Camera|Camera Shake")
	UWcCameraShake* GetCurrentCameraShake() const;

	/** 播放相机震动。Scale 为 1 时使用原始强度，播放失败时返回空指针。 */
	UFUNCTION(BlueprintCallable, Category="Camera|Camera Shake")
	UWcCameraShake* PlayCameraShake(TSubclassOf<UWcCameraShake> ShakeClass, float Scale = 1.f);
	/** 使用指定的振荡时长、淡入淡出时间和强度播放震动，仅影响本次播放。 */
	UFUNCTION(BlueprintCallable, Category="Camera|Camera Shake")
	UWcCameraShake* PlayCameraShakeOverride(TSubclassOf<UWcCameraShake> ShakeClass, const FWcCameraShakeOverride& Overrides);
	/** 停止 PlayCameraShake 返回的震动实例。bImmediately 为 false 时按震动配置淡出。 */
	UFUNCTION(BlueprintCallable, Category="Camera|Camera Shake")
	void StopWcCameraShake(UWcCameraShake* ShakeInstance, bool bImmediately = true);
	/** 仅停止当前记录的震动。bImmediately 为 false 时按震动配置淡出。 */
	UFUNCTION(BlueprintCallable, Category="Camera|Camera Shake")
	void StopCurrentCameraShake(bool bImmediately = true);
	/** 停止当前相机上的所有震动。bImmediately 为 false 时按各自的震动配置淡出。 */
	UFUNCTION(BlueprintCallable, Category="Camera|Camera Shake")
	void StopAllWcCameraShakes(bool bImmediately = true);

	virtual void ApplyCameraModifiers(float DeltaTime, FMinimalViewInfo& InOutPOV) override;
	virtual void ProcessViewRotation(float DeltaTime, FRotator& OutViewRotation, FRotator& OutDeltaRot) override;
	const UFocusCameraModify* GetFocusCameraModify() const { return FocusCameraModify.Get(); }

protected:
	virtual void UpdateViewTargetInternal(FTViewTarget& OutVT, float DeltaTime) override;

private:
	/** 引擎管理实例生命周期。每个实例只记录一次，最近触发的排在末尾。 */
	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<UCameraShakeBase>> ActiveCameraShakes;

	/** 每个相机管理器持有独立的锁定相机逻辑对象。 */
	UPROPERTY()
	TObjectPtr<class UFocusCameraModify> FocusCameraModify;
};
