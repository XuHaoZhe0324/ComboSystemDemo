#include "BoneHitReactionAssetEditor.h"

#include "AssetTypeActions_Base.h"
#include "GameAnimationSample/Animation/WcBoneHitReactionConfig.h"
#include "SBoneHitPanel.h"
#include "Toolkits/AssetEditorToolkit.h"
#include "Widgets/Docking/SDockTab.h"

namespace WcHitEditor
{
static const FName TabId(TEXT("WcBoneHitReaction.Preview"));

class FToolkit final : public FAssetEditorToolkit
{
public:
	void Open(UWcBoneHitReactionConfig* Config, TSharedPtr<IToolkitHost> Host)
	{
		Asset = Config;
		auto Layout = FTabManager::NewLayout("WcBoneHit_Config_v1")
			->AddArea(FTabManager::NewPrimaryArea()->Split(
				FTabManager::NewStack()->AddTab(TabId, ETabState::OpenedTab)->SetHideTabWell(true)));
		InitAssetEditor(EToolkitMode::Standalone, Host, GetToolkitFName(), Layout, true, true, Config);
	}

	virtual FName GetToolkitFName() const override { return TEXT("WcBoneHitReactionEditor"); }
	virtual FText GetBaseToolkitName() const override { return FText::FromString(TEXT("骨骼受击编辑器")); }
	virtual FString GetWorldCentricTabPrefix() const override { return TEXT("骨骼受击"); }
	virtual FLinearColor GetWorldCentricTabColorScale() const override { return FLinearColor(0.08f, 0.52f, 0.63f); }
	virtual void RegisterTabSpawners(const TSharedRef<FTabManager>& Manager) override
	{
		FAssetEditorToolkit::RegisterTabSpawners(Manager);
		Manager->RegisterTabSpawner(TabId, FOnSpawnTab::CreateSP(this, &FToolkit::Spawn)).SetDisplayName(GetBaseToolkitName());
	}
	virtual void UnregisterTabSpawners(const TSharedRef<FTabManager>& Manager) override
	{
		Manager->UnregisterTabSpawner(TabId);
		FAssetEditorToolkit::UnregisterTabSpawners(Manager);
	}

private:
	TSharedRef<SDockTab> Spawn(const FSpawnTabArgs&)
	{
		return SNew(SDockTab)[SNew(SBoneHitPanel, Asset.Get())];
	}
	TWeakObjectPtr<UWcBoneHitReactionConfig> Asset;
};

class FActions final : public FAssetTypeActions_Base
{
public:
	explicit FActions(uint32 InCategory) : Category(InCategory) {}
	virtual FText GetName() const override { return FText::FromString(TEXT("骨骼受击配置")); }
	virtual FColor GetTypeColor() const override { return FColor(38, 163, 184); }
	virtual UClass* GetSupportedClass() const override { return UWcBoneHitReactionConfig::StaticClass(); }
	virtual uint32 GetCategories() override { return Category; }
	virtual void OpenAssetEditor(const TArray<UObject*>& Objects, TSharedPtr<IToolkitHost> Host) override
	{
		for (UObject* Object : Objects)
		{
			if (auto* Config = Cast<UWcBoneHitReactionConfig>(Object)) MakeShared<FToolkit>()->Open(Config, Host);
		}
	}
private:
	uint32 Category;
};
}

TSharedRef<IAssetTypeActions> MakeBoneHitReactionAssetActions(uint32 Category)
{
	return MakeShared<WcHitEditor::FActions>(Category);
}
