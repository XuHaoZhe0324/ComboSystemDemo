#pragma once

#include "CoreMinimal.h"

class IAssetTypeActions;

TSharedRef<IAssetTypeActions> MakeBoneHitReactionAssetActions(uint32 Category);
