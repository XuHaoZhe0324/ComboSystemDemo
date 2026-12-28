#include "DamageHitProcessComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameAnimationSample/Camera/CameraShake/WcCameraShake.h"
#include "GameAnimationSample/Camera/WcCameraManager.h"
#include "GameAnimationSample/Character/WcCharacter.h"
#include "GameAnimationSample/Character/WcPlayerController.h"
#include "GameAnimationSample/Data/TableDefine.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHitCameraShakeTest, "GameAnimationSample.Camera.HitEffect",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHitCameraShakeTest::RunTest(const FString& Parameters)
{
	FHitEffectTableRow Row;
	auto& Entry = Row.HitCameraShakes.AddDefaulted_GetRef();
	TestFalse(TEXT("No shake class"), Row.HasHitEffects());
	Entry.ShakeClass = UWcCameraShake::StaticClass();
	Entry.Overrides.Scale = 0.f;
	TestFalse(TEXT("Zero scale"), Row.HasHitEffects());
	Entry.Overrides.Scale = 0.5f;
	Entry.Overrides.OscillationDuration = 0.35f;
	TestTrue(TEXT("Shake alone triggers presentation"), Row.HasHitEffects());

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto* PC = World->SpawnActor<AWcPlayerController>();
	auto* Victim = World->SpawnActor<AWcCharacter>();
	if (!PC || !Victim || !Victim->DamageHitProcessComponent) return false;
	PC->SetAsLocalPlayerController();
	World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	ON_SCOPE_EXIT { World->SetGameInstance(nullptr); };
	auto* Camera = Cast<AWcCameraManager>(PC->PlayerCameraManager);
	if (!TestNotNull(TEXT("Local player's camera"), Camera)) return false;

	auto& Second = Row.HitCameraShakes.AddDefaulted_GetRef();
	Second.ShakeClass = UWcCameraShake::StaticClass();
	Second.Overrides.OscillationDuration = 0.6f;
	Row.HitCameraShakes.AddDefaulted();
	Victim->DamageHitProcessComponent->PlayHitEffects(Row, FTransform::Identity);
	const auto Shakes = Camera->GetActiveCameraShakes();
	if (!TestEqual(TEXT("Two valid layers"), Shakes.Num(), 2)) return false;
	TestEqual(TEXT("First duration"), CastChecked<UWcCameraShake>(Shakes[0])->OscillationDuration, 0.35f);
	TestEqual(TEXT("First scale"), Shakes[0]->ShakeScale, 0.5f);
	TestEqual(TEXT("Second duration"), CastChecked<UWcCameraShake>(Shakes[1])->OscillationDuration, 0.6f);
	Camera->StopAllWcCameraShakes();
	return true;
}

#endif
