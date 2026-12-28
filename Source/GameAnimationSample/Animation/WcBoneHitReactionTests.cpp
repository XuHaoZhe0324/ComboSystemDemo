#include "WcBoneHitReactionCaculate.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "WcBoneHitReactionConfig.h"
#include "BonePose.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameAnimationSample/Character/WcCharacter.h"
#include "GameAnimationSample/HitSystem/DamageHitProcessComponent.h"
#include "GameAnimationSample/HitSystem/WcBoneHitReactionComponent.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWcBoneHitReactionTest, "GameAnimationSample.Animation.BoneHitReaction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWcBoneHitReactionTest::RunTest(const FString& Parameters)
{
	auto* Asset = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin.SKM_UEFN_Mannequin"));
	if (!TestNotNull(TEXT("Driver skeleton"), Asset)) return false;
	auto* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto* Victim = World->SpawnActor<AWcCharacter>();
	if (!Victim || !TestNotNull(TEXT("Reaction component"), Victim->BoneHitReactionComponent.Get())) return false;
	auto& Mesh = *Victim->GetMesh();
	Mesh.SetSkeletalMesh(Asset);
	const auto& Config = *GetDefault<UWcBoneHitReactionConfig>();
	const FName Head = TEXT("head");
	const FVector Point = Mesh.GetBoneLocation(Head);
	const FVector Force = FVector::ForwardVector;
	FWcBoneHitReactionCaculate Calc;
	FWcBoneHitRotations Rotations;
	Calc.AddHit(Mesh, Config, NAME_None, Point, Force, EHitImpact::Light, 0.);
	Calc.Sample(.03, Config.MaxBoneAngle, Rotations);
	TestTrue(TEXT("No bone, no reaction"), Rotations.IsEmpty());

	Calc.AddHit(Mesh, Config, Head, Point, Force, EHitImpact::Medium, 1.);
	Calc.Sample(1.004, Config.MaxBoneAngle, Rotations);
	TestTrue(TEXT("Head reacts before spine"), Rotations.Contains(Head) && !Rotations.Contains(TEXT("spine_05")));
	Calc.Sample(1.03, Config.MaxBoneAngle, Rotations);
	if (!TestTrue(TEXT("Neck and spine follow"), Rotations.Num() == 4 && Rotations.Contains(Head))) return false;
	const FVector First = Rotations.FindRef(Head);
	TestTrue(TEXT("Head moved"), First.Size() > 0.05);
	Calc.AddHit(Mesh, Config, Head, Point, Force, EHitImpact::Medium, 1.);
	Calc.Sample(1.03, 90.f, Rotations);
	TestTrue(TEXT("Overlapping hits add"), Rotations.FindRef(Head).Equals(First * 2.0));
	Calc.Sample(1.03, 3.f, Rotations);
	TestTrue(TEXT("Rotation limited"), FMath::IsNearlyEqual(Rotations.FindRef(Head).Size(), FMath::DegreesToRadians(3.0), 1.e-6));

	FMemMark Mark(FMemStack::Get());
	TArray<FBoneIndexType> Required;
	for (int32 Index = 0; Index < Asset->GetRefSkeleton().GetNum(); ++Index) Required.Add(Index);
	FBoneContainer Bones(Required, UE::Anim::FCurveFilterSettings(), *Asset);
	FCompactPose Pose;
	Pose.SetBoneContainer(&Bones);
	Pose.ResetToRefPose();
	const FCompactPoseBoneIndex HeadIndex = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Mesh.GetBoneIndex(Head)));
	const FTransform Original = Pose[HeadIndex];
	FWcBoneHitReactionCaculate::ApplyToPose(Pose, Rotations, 0.f);
	TestTrue(TEXT("Alpha zero bypasses"), Original.Equals(Pose[HeadIndex]));
	FWcBoneHitReactionCaculate::ApplyToPose(Pose, Rotations, 1.f);
	TestTrue(TEXT("Pose rotated"), !Original.GetRotation().Equals(Pose[HeadIndex].GetRotation()));
	TestTrue(TEXT("Translation preserved"), Original.GetTranslation().Equals(Pose[HeadIndex].GetTranslation()));
	Calc.Sample(1.4, Config.MaxBoneAngle, Rotations);
	TestTrue(TEXT("Rest pose after recovery"), Rotations.IsEmpty());

	// 测试世界未执行关卡初始化，按游戏顺序先激活组件再分发 BeginPlay。
	if (!Victim->IsActorInitialized()) Victim->InitializeComponents();
	Victim->DispatchBeginPlay();
	TestTrue(TEXT("Component auto-activated"), Victim->BoneHitReactionComponent->IsActive());
	TestTrue(TEXT("Bound to victim"), Victim->DamageHitProcessComponent->OnHitReaction.IsBound());
	FDamageHitContext Context;
	Context.Hit = FHitResult(Victim, &Mesh, Point, -Force);
	Context.Hit.BoneName = Head;
	Context.Hit.TraceStart = Point - Force * 10.0;
	Context.Hit.TraceEnd = Point;
	TestTrue(TEXT("Hit target"), Context.Hit.GetActor() == Victim);
	Context.BaseDamage = 0.f;
	Victim->DamageHitProcessComponent->ProcessHit(Context);
	World->TimeSeconds += .03;
	Victim->BoneHitReactionComponent->GetPoseSnapshot(Rotations);
	TestTrue(TEXT("Accepted hit reaches local pose snapshot"), Rotations.Contains(Head));
	Victim->BoneHitReactionComponent->ResetReactions();
	Victim->DamageHitProcessComponent->bInvulnerable = true;
	Victim->DamageHitProcessComponent->ProcessHit(Context);
	World->TimeSeconds += .03;
	Victim->BoneHitReactionComponent->GetPoseSnapshot(Rotations);
	TestTrue(TEXT("Reset and rejected hit leave no motion"), Rotations.IsEmpty());
	return true;
}

#endif
