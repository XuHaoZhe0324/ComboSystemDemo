#include "DamageShapeComponent.h"

#include "CollisionShape.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DamageHitProcessComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameAnimationSample/Character/WcCharacter.h"
#if WITH_EDITOR
#include "PrimitiveDrawingUtils.h"
#endif

struct UDamageShapeComponent::FResolvedDamageBody
{
	FVector Position;
	FQuat Rotation;
	FCollisionShape Collision;
};

// Use identical geometry for Chaos, runtime debug drawing and Persona.
bool UDamageShapeComponent::ResolveBody(const USkeletalMeshComponent& Mesh, const FDamageTraceBody& Body, FResolvedDamageBody& Out)
{
	if (!Body.SocketName.IsNone() && !Mesh.DoesSocketExist(Body.SocketName))
	{
		return false;
	}
	const FTransform Parent = Body.SocketName.IsNone() ? Mesh.GetComponentTransform() : Mesh.GetSocketTransform(Body.SocketName);
	const FTransform World = Body.LocalTransform * Parent;
	Out.Position = World.GetLocation();
	Out.Rotation = World.GetRotation();
	const FVector Scale = World.GetScale3D().GetAbs();
	switch (Body.Shape)
	{
	case EDamageTraceShape::Box:
		Out.Collision = FCollisionShape::MakeBox((Body.BoxExtent.GetAbs() * Scale).ComponentMax(FVector(0.1)));
		break;
	case EDamageTraceShape::Capsule:
	{
		const float Radius = FMath::Max(0.1, Body.Radius * FMath::Max(Scale.X, Scale.Y));
		Out.Collision = FCollisionShape::MakeCapsule(Radius, FMath::Max(double(Radius), Body.HalfHeight * Scale.Z));
		break;
	}
	default:
		Out.Collision = FCollisionShape::MakeSphere(FMath::Max(0.1, Body.Radius * Scale.GetMax()));
	}
	return true;
}

UDamageShapeComponent::UDamageShapeComponent()
{
	ObjectTypes.Add(UEngineTypes::ConvertToObjectType(ECC_Pawn));
}

void UDamageShapeComponent::BeginShapeTrace(const FWindowKey& Key, FName HitEffectId, float InlineDamage, float HitRefreshInterval)
{
	for (auto It = Windows.CreateIterator(); It; ++It)
	{
		if (!It.Key().Get<0>().IsValid() || !It.Key().Get<1>().IsValid())
		{
			It.RemoveCurrent();
		}
	}
	auto Window = MakeShared<FWindow>();
	Window->HitEffectId = HitEffectId;
	Window->InlineDamage = InlineDamage;
	Window->HitRefreshInterval = HitRefreshInterval;
	Windows.Add(Key, Window);
}

void UDamageShapeComponent::UpdateShapeTrace(const FWindowKey& Key, const TArray<FDamageTraceBody>& Shapes, float FrameDeltaTime)
{
	USkeletalMeshComponent* Mesh = Key.Get<0>().Get();
	AActor* OwnerActor = GetOwner();
	if (!Mesh || !IsValid(OwnerActor) || Mesh->GetOwner() != OwnerActor || !OwnerActor->HasAuthority() ||
		!GetWorld() || !GetWorld()->IsGameWorld() || ObjectTypes.IsEmpty())
	{
		return;
	}

	// Reactions can stop a montage and remove a window during ProcessHit.
	const TSharedPtr<FWindow> Window = Windows.FindRef(Key);
	if (!Window)
	{
		return;
	}

	// 首次 Tick 只建立扫掠起点并检测命中，后续 Tick 才累计两次检测之间的时间。
	const double Interval = Window->HitRefreshInterval;
	if (Interval > 0.0 && FrameDeltaTime > 0.f && !Window->Previous.IsEmpty())
	{
		Window->HitRefreshElapsed += FrameDeltaTime;
		// 容忍 float 帧时长累加的舍入误差，避免恰好到达间隔时延后一帧。
		const double Periods = FMath::FloorToDouble(Window->HitRefreshElapsed / Interval + 1.e-6);
		if (Periods >= 1.0)
		{
			// 保留余量，跨过多个间隔时也只检测一次，不补算历史伤害。
			Window->HitRefreshElapsed = FMath::Max(0.0, Window->HitRefreshElapsed - Periods * Interval);
			Window->HitActors.Reset();
		}
	}

	Window->Previous.SetNum(Shapes.Num());
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DamageShape), false, OwnerActor);
	Params.bFindInitialOverlaps = true;
	const FCollisionObjectQueryParams Objects(ObjectTypes);
	TArray<FHitResult> Hits;
	for (int32 Index = 0; Index < Shapes.Num(); ++Index)
	{
		const FDamageTraceBody& Body = Shapes[Index];
		FResolvedDamageBody Pose;
		auto& Previous = Window->Previous[Index];
		if (!ResolveBody(*Mesh, Body, Pose))
		{
			Previous.Reset();
			continue;
		}
		const FVector Start = Previous.Get(Pose.Position);
		Previous = Pose.Position;
		Hits.Reset();
		GetWorld()->SweepMultiByObjectType(Hits, Start, Pose.Position, Pose.Rotation, Objects, Pose.Collision, Params);

#if ENABLE_DRAW_DEBUG
		if (bDrawDebug)
		{
			const FColor Color = Body.Color.ToFColor(true);
			DrawDebugLine(GetWorld(), Start, Pose.Position, Color);
			switch (Body.Shape)
			{
			case EDamageTraceShape::Box:
				DrawDebugBox(GetWorld(), Pose.Position, Pose.Collision.GetBox(), Pose.Rotation, Color);
				break;
			case EDamageTraceShape::Capsule:
				DrawDebugCapsule(GetWorld(), Pose.Position, Pose.Collision.GetCapsuleHalfHeight(), Pose.Collision.GetCapsuleRadius(), Pose.Rotation, Color);
				break;
			default:
				DrawDebugSphere(GetWorld(), Pose.Position, Pose.Collision.GetSphereRadius(), 24, Color);
			}
		}
#endif
		for (const FHitResult& Result : Hits)
		{
			AWcCharacter* Target = Cast<AWcCharacter>(Result.GetActor());
			// 移动胶囊不参与伤害判定，避免先占用命中名额而丢失后续 Mesh 的骨骼信息。
			if (!IsValid(Target) || Result.GetComponent() == Target->GetCapsuleComponent() ||
				Window->HitActors.Contains(Target) || !IsValid(Target->DamageHitProcessComponent))
			{
				continue;
			}

			Window->HitActors.Add(Target);
			FDamageHitContext Context;
			Context.Attacker = OwnerActor;
			Context.Hit = Result;
			Context.HitEffectId = Window->HitEffectId;
			Context.BaseDamage = Window->InlineDamage;
			Target->DamageHitProcessComponent->ProcessHit(Context);
			if (!IsValid(this) || !IsValid(Mesh) || !IsValid(OwnerActor) || Windows.FindRef(Key) != Window)
			{
				return;
			}
		}
	}
}

void UDamageShapeComponent::EndShapeTrace(const FWindowKey& Key)
{
	Windows.Remove(Key);
}

void UDamageShapeComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	Windows.Reset();
	Super::EndPlay(Reason);
}

#if WITH_EDITOR
void UDamageShapeComponent::DrawShapePreview(FPrimitiveDrawInterface* PDI, USkeletalMeshComponent* Mesh, const TArray<FDamageTraceBody>& Shapes)
{
	for (const FDamageTraceBody& Body : Shapes)
	{
		FResolvedDamageBody Pose;
		if (!ResolveBody(*Mesh, Body, Pose))
		{
			continue;
		}
		const auto& Shape = Pose.Collision;
		const FQuat& Q = Pose.Rotation;
		switch (Body.Shape)
		{
		case EDamageTraceShape::Box:
			DrawWireBox(PDI, FTransform(Q, Pose.Position).ToMatrixNoScale(), FBox(-Shape.GetBox(), Shape.GetBox()), Body.Color, SDPG_Foreground, 1.5f);
			break;
		case EDamageTraceShape::Capsule:
			DrawWireCapsule(PDI, Pose.Position, Q.GetAxisX(), Q.GetAxisY(), Q.GetAxisZ(), Body.Color,
				Shape.GetCapsuleRadius(), Shape.GetCapsuleHalfHeight(), 24, SDPG_Foreground, 1.5f);
			break;
		default:
			DrawWireSphere(PDI, Pose.Position, Body.Color, Shape.GetSphereRadius(), 24, SDPG_Foreground, 1.5f);
		}
	}
}
#endif
