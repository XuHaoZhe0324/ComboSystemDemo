#include "WcCameraManager.h"
#include "Camera/CameraModifier_CameraShake.h"
#include "CameraShake/WcCameraShake.h"
#include "FocusCameraModify.h"
#include "GameAnimationSample/Character/WcPlayerCharacter.h"
#include "GameFramework/PlayerController.h"

namespace
{
	UCameraShakeBase* ResolveActiveShake(const TWeakObjectPtr<UCameraShakeBase>& WeakShake)
	{
		// 引擎会缓存已结束的实例，弱引用有效并不代表仍在播放。
		UCameraShakeBase* Shake = WeakShake.Get();
		return Shake && Shake->IsActive() ? Shake : nullptr;
	}
}

AWcCameraManager::AWcCameraManager()
{
	FocusCameraModify = CreateDefaultSubobject<UFocusCameraModify>(TEXT("FocusCameraModify"));
}

UCameraShakeBase* AWcCameraManager::StartCameraShake(TSubclassOf<UCameraShakeBase> ShakeClass, const FAddCameraShakeParams& Params)
{
	UCameraShakeBase* Instance = Super::StartCameraShake(ShakeClass, Params);
	if (Instance)
	{
		// 单实例震动可能直接重启，移到末尾以反映最新触发顺序。
		ActiveCameraShakes.RemoveSingle(Instance);
		ActiveCameraShakes.Add(Instance);
	}
	return Instance;
}

void AWcCameraManager::ApplyCameraModifiers(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	Super::ApplyCameraModifiers(DeltaTime, InOutPOV);
	// 震动修改器在本次更新中完成自然结束和淡出，保留剩余实例的触发顺序。
	ActiveCameraShakes.RemoveAll([](const TWeakObjectPtr<UCameraShakeBase>& Shake)
	{
		return !ResolveActiveShake(Shake);
	});
}

TArray<UCameraShakeBase*> AWcCameraManager::GetActiveCameraShakes() const
{
	TArray<UCameraShakeBase*> Result;
	Result.Reserve(ActiveCameraShakes.Num());
	for (const TWeakObjectPtr<UCameraShakeBase>& WeakShake : ActiveCameraShakes)
	{
		if (UCameraShakeBase* Shake = ResolveActiveShake(WeakShake))
		{
			Result.Add(Shake);
		}
	}
	return Result;
}

UWcCameraShake* AWcCameraManager::GetCurrentCameraShake() const
{
	for (int32 Index = ActiveCameraShakes.Num() - 1; Index >= 0; --Index)
	{
		if (UWcCameraShake* Shake = Cast<UWcCameraShake>(ResolveActiveShake(ActiveCameraShakes[Index])))
		{
			return Shake;
		}
	}
	return nullptr;
}

UWcCameraShake* AWcCameraManager::PlayCameraShake(TSubclassOf<UWcCameraShake> ShakeClass, float Scale)
{
	return Cast<UWcCameraShake>(StartCameraShake(ShakeClass, Scale));
}

UWcCameraShake* AWcCameraManager::PlayCameraShakeOverride(TSubclassOf<UWcCameraShake> ShakeClass, const FWcCameraShakeOverride& Overrides)
{
	FAddCameraShakeParams Params(Overrides.Scale);
	// LegacyCameraShake 在启动时读取振荡参数，必须在实例启动前赋值。
	Params.Initializer.BindLambda([Overrides](UCameraShakeBase* Instance)
	{
		UWcCameraShake* Shake = CastChecked<UWcCameraShake>(Instance);
		Shake->OscillationDuration = Overrides.OscillationDuration;
		Shake->OscillationBlendInTime = FMath::Max(0.f, Overrides.OscillationBlendInTime);
		Shake->OscillationBlendOutTime = FMath::Max(0.f, Overrides.OscillationBlendOutTime);
	});

	return Cast<UWcCameraShake>(StartCameraShake(ShakeClass, Params));
}

void AWcCameraManager::StopWcCameraShake(UWcCameraShake* ShakeInstance, bool bImmediately)
{
	StopCameraShake(ShakeInstance, bImmediately);
}

void AWcCameraManager::StopCurrentCameraShake(bool bImmediately)
{
	if (UWcCameraShake* Shake = GetCurrentCameraShake())
	{
		StopWcCameraShake(Shake, bImmediately);
	}
}

void AWcCameraManager::StopAllWcCameraShakes(bool bImmediately)
{
	StopAllCameraShakes(bImmediately);
}

void AWcCameraManager::ProcessViewRotation(float DeltaTime, FRotator& OutViewRotation, FRotator& OutDeltaRot)
{
	// 只更新当前控制的主角，过场镜头和其他观察对象沿用引擎逻辑。
	const auto* PC = GetOwningPlayerController();
	const auto* Player = Cast<AWcPlayerCharacter>(GetViewTarget());
	if (IsValid(PC) && IsValid(Player) && PC->GetPawn() == Player)
	{
		FocusCameraModify->UpdateControlRotation(*Player, DeltaTime, OutViewRotation, OutDeltaRot);
	}
	else
	{
		FocusCameraModify->ResetFraming();
	}
	// 由引擎统一叠加剩余输入并应用视角限制。
	Super::ProcessViewRotation(DeltaTime, OutViewRotation, OutDeltaRot);
}

void AWcCameraManager::UpdateViewTargetInternal(FTViewTarget& OutVT, float DeltaTime)
{
	// 先读蓝图本帧的基础机位，再做构图。震屏、后处理和视点混合仍由引擎执行。
	Super::UpdateViewTargetInternal(OutVT, DeltaTime);
	const auto* PC = GetOwningPlayerController();
	const auto* Player = Cast<AWcPlayerCharacter>(OutVT.Target);
	if (IsValid(PC) && IsValid(Player) && PC->GetPawn() == Player)
	{
		FocusCameraModify->UpdateFraming(*Player, DeltaTime, OutVT.POV);
	}
}
