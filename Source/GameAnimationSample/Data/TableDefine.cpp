#include "TableDefine.h"

#include "GameAnimationSample/Camera/CameraShake/WcCameraShake.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"

bool FHitSFXEntry::CanPlay() const
{
	// Anonymous hit sounds have no later release event.
	return IsValid(Sound) && (Duration > 0.f || Sound->IsOneShot());
}

bool FHitCameraShakeEntry::CanPlay() const
{
	return ShakeClass && Overrides.Scale > 0.f;
}

bool FHitEffectTableRow::HasHitEffects() const
{
	return HitVFXs.ContainsByPredicate([](const FHitVFXEntry& Entry) { return IsValid(Entry.System); })
		|| HitSFXs.ContainsByPredicate([](const FHitSFXEntry& Entry) { return Entry.CanPlay(); })
		|| HitCameraShakes.ContainsByPredicate([](const FHitCameraShakeEntry& Entry) { return Entry.CanPlay(); });
}
