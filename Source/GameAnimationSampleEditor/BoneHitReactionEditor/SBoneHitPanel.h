#pragma once

#include "CoreMinimal.h"
#include "EditorUndoClient.h"
#include "GameAnimationSample/Animation/WcBoneHitReactionConfig.h"
#include "Widgets/SCompoundWidget.h"

class IDetailsView;
class SBoneHitViewport;
class SBoneHitTree;
class ISinglePropertyView;

class SBoneHitPanel final : public SCompoundWidget, public FSelfRegisteringEditorUndoClient
{
public:
	SLATE_BEGIN_ARGS(SBoneHitPanel) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&, UWcBoneHitReactionConfig* InConfig);
	virtual ~SBoneHitPanel() override;

private:
	friend class FWcBoneHitEditorTest;
	TSharedRef<SWidget> Selectors();
	TSharedRef<SWidget> ForceControls();
	bool PickContact(FName Name, FVector Local);
	void SetDirection(FVector Value);
	TSharedRef<SWidget> PreviewSettings();
	TSharedRef<SWidget> SkeletonPanel();
	void PreviewBone(FName Name);
	void AddSelectedBones(bool bLink);
	bool CanEditInheritance() const;
	enum class EChannel { Rotation, Position, Both };
	TSharedRef<SWidget> InheritanceRow(EChannel Channel);
	TOptional<float> SelectedWeight(EChannel Channel = EChannel::Rotation) const;
	void SetInheritance(TOptional<float> Weight, EChannel Channel = EChannel::Rotation);
	TSharedPtr<SWidget> InheritanceMenu();
	bool CanAddName(FName Name, bool bLink) const;
	bool CanAddBone(bool bLink) const;
	void UpdateMissingBones();
	TSharedRef<SWidget> Transport();
	TSharedRef<SWidget> RegionMenu();
	TSharedRef<SWidget> BoneMenu();
	FText RegionName(int32 Index) const;
	void SelectRegion(int32 Index);
	void ScrollToRegion();
	void Refresh();
	void PopulateRows();
	void OnChanged(UObject* Object, FPropertyChangedEvent& Change);
	virtual void PostUndo(bool bSuccess) override { if (bSuccess) Refresh(); }
	virtual void PostRedo(bool bSuccess) override { PostUndo(bSuccess); }

	TWeakObjectPtr<UWcBoneHitReactionConfig> Config;
	TSharedPtr<IDetailsView> Details;
	TSharedPtr<SBoneHitViewport> View;
	TSharedPtr<SBoneHitTree> BoneTree;
	TSharedPtr<ISinglePropertyView> AnimationProperty;
	FString MissingBones;
	FString SelectionMessage;
	TSharedPtr<SVerticalBox> Rows;
	int32 Region = 0;
	FName Bone;
	EHitImpact Impact = EHitImpact::Medium;
	FVector Direction = -FVector::RightVector;
};
