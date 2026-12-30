#include "SBoneHitPanel.h"

#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"
#include "IDetailsView.h"
#include "ISinglePropertyView.h"
#include "PropertyCustomizationHelpers.h"
#include "PropertyEditorModule.h"
#include "PropertyPath.h"
#include "SBoneHitTree.h"
#include "SBoneHitViewport.h"
#include "ScopedTransaction.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace WcHitPanel
{
static FText Text(const TCHAR* Value) { return FText::FromString(Value); }

static TSharedRef<SWidget> Label(const TCHAR* Value)
{
	return SNew(STextBlock).Text(Text(Value)).ColorAndOpacity(FSlateColor::UseSubduedForeground());
}

static TSharedRef<SWidget> Choice(const TCHAR* Value, TFunction<bool()> IsSelected, TFunction<void()> Select)
{
	return SNew(SCheckBox)
		.Style(FAppStyle::Get(), "ToggleButtonCheckbox")
		.IsChecked_Lambda([IsSelected] { return IsSelected() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
		.OnCheckStateChanged_Lambda([Select](ECheckBoxState) { Select(); })
		[ SNew(STextBlock).Text(Text(Value)).Justification(ETextJustify::Center) ];
}

static FArrayProperty* RegionsProperty()
{
	return FindFProperty<FArrayProperty>(UWcBoneHitReactionConfig::StaticClass(),
		GET_MEMBER_NAME_CHECKED(UWcBoneHitReactionConfig, Regions));
}
}

void SBoneHitPanel::Construct(const FArguments&, UWcBoneHitReactionConfig* InConfig)
{
	using namespace WcHitPanel;
	Config = InConfig;
	FDetailsViewArgs Args;
	Args.bHideSelectionTip = true;
	Args.NameAreaSettings = FDetailsViewArgs::HideNameArea;
	Details = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor").CreateDetailView(Args);
	Details->SetIsPropertyVisibleDelegate(FIsPropertyVisible::CreateLambda([](const FPropertyAndParent& Field)
	{
		return !Field.Property.HasAnyPropertyFlags(CPF_EditorOnly);
	}));
	Details->SetObject(InConfig);
	View = SNew(SBoneHitViewport);
	View->OnPick.BindSP(this, &SBoneHitPanel::PickContact);
	View->OnDirection.BindSP(this, &SBoneHitPanel::SetDirection);
	ChildSlot
	[
		SNew(SSplitter)
		+ SSplitter::Slot().Value(.19f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6, 4)[PreviewSettings()]
			+ SVerticalBox::Slot().FillHeight(1)[SkeletonPanel()]
		]
		+ SSplitter::Slot().Value(.48f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6)[Selectors()]
			+ SVerticalBox::Slot().FillHeight(1)[View.ToSharedRef()]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 4)[ForceControls()]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 6)[Transport()]
		]
		+ SSplitter::Slot().Value(.33f)
		[
			SNew(SSplitter).Orientation(Orient_Vertical)
			+ SSplitter::Slot().Value(.63f)[Details.ToSharedRef()]
			+ SSplitter::Slot().Value(.37f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(8, 5)
				[
					SNew(STextBlock).Text(Text(TEXT("骨骼旋转   ·   点击骨骼定格到自身峰值")))
						.Font(FAppStyle::GetFontStyle("NormalFontBold"))
						.ToolTipText(Text(TEXT("自身为本帧局部附加旋转，合成为含父级传导的组件空间姿势角差。峰值按单次命中采样，各骨骼不一定同时达峰。")))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(8, 0)
				[
					SNew(STextBlock).ColorAndOpacity(FLinearColor(1.f,.18f,.15f))
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					.Visibility_Lambda([this] { return MissingBones.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
					.Text_Lambda([this] { return FText::FromString(MissingBones); })
					.ToolTipText_Lambda([this] { return FText::FromString(MissingBones); })
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(8, 0)
				[
					SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(FLinearColor(1.f, .55f, .15f))
					.Visibility_Lambda([this] { return View->GetPreview().Warning.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
					.Text_Lambda([this] { return FText::FromString(View->GetPreview().Warning); })
				]
				+ SVerticalBox::Slot().FillHeight(1)
				[
					SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(Rows, SVerticalBox)]
				]
			]
		]
	];
	FCoreUObjectDelegates::OnObjectPropertyChanged.AddSP(this, &SBoneHitPanel::OnChanged);
	SelectRegion(0);
}

SBoneHitPanel::~SBoneHitPanel()
{
	FCoreUObjectDelegates::OnObjectPropertyChanged.RemoveAll(this);
}

FText SBoneHitPanel::RegionName(int32 Index) const
{
	if (!Config.IsValid() || !Config->Regions.IsValidIndex(Index)) return FText::FromString(TEXT("无部位"));
	const auto& Bones = Config->Regions[Index].HitBones;
	const FName First = Bones.IsEmpty() ? NAME_None : Bones[0];
	static const TMap<FName, FString> Names = {
		{TEXT("head"), TEXT("头颈")}, {TEXT("spine_05"), TEXT("胸部")}, {TEXT("spine_02"), TEXT("腰部")},
		{TEXT("pelvis"), TEXT("骨盆")}, {TEXT("clavicle_l"), TEXT("左肩")}, {TEXT("clavicle_r"), TEXT("右肩")},
		{TEXT("lowerarm_l"), TEXT("左前臂")}, {TEXT("lowerarm_r"), TEXT("右前臂")},
		{TEXT("thigh_l"), TEXT("左大腿")}, {TEXT("thigh_r"), TEXT("右大腿")},
		{TEXT("calf_l"), TEXT("左小腿")}, {TEXT("calf_r"), TEXT("右小腿")}
	};
	const FString Name = Names.FindRef(First, First.IsNone() ? FString(TEXT("未配置")) : First.ToString());
	return FText::FromString(FString::Printf(TEXT("[%d]  %s"), Index, *Name));
}

TSharedRef<SWidget> SBoneHitPanel::RegionMenu()
{
	FMenuBuilder Menu(true, nullptr);
	if (Config.IsValid())
	{
		for (int32 Index = 0; Index < Config->Regions.Num(); ++Index)
		{
			Menu.AddMenuEntry(RegionName(Index), FText(), FSlateIcon(),
				FUIAction(FExecuteAction::CreateSP(this, &SBoneHitPanel::SelectRegion, Index)));
		}
	}
	return Menu.MakeWidget();
}

TSharedRef<SWidget> SBoneHitPanel::BoneMenu()
{
	FMenuBuilder Menu(true, nullptr);
	if (Config.IsValid() && Config->Regions.IsValidIndex(Region))
	{
		for (const FName Name : Config->Regions[Region].HitBones)
		{
			Menu.AddMenuEntry(FText::FromName(Name), FText(), FSlateIcon(),
				FUIAction(FExecuteAction::CreateSPLambda(this, [this, Name] { View->SetContact(); Bone = Name; Refresh(); })));
		}
	}
	return Menu.MakeWidget();
}

void SBoneHitPanel::SelectRegion(int32 Index)
{
	Region = Index;
	Bone = NAME_None;
	View->SetContact();
	SelectionMessage.Reset();
	Refresh();
	ScrollToRegion();
}

void SBoneHitPanel::ScrollToRegion()
{
	if (!Config.IsValid() || !Config->Regions.IsValidIndex(Region)) return;
	auto* Array = WcHitPanel::RegionsProperty();
	FPropertyPath Path;
	Path.AddProperty(FPropertyInfo(Array));
	Path.AddProperty(FPropertyInfo(Array->Inner, Region));
	Details->ScrollPropertyIntoView(Path, true);
}

void SBoneHitPanel::OnChanged(UObject* Object, FPropertyChangedEvent& Change)
{
	if (Object != Config.Get() || !Config.IsValid()) return;
	const int32 Index = Change.GetArrayIndex(WcHitPanel::RegionsProperty());
	if (Config->Regions.IsValidIndex(Index)) Region = Index;
	Refresh();
}

void SBoneHitPanel::Refresh()
{
	if (!Config.IsValid()) return;
	View->SetBasePose(*Config);
	BoneTree->SetModel(View->GetModel());
	UpdateMissingBones();
	Region = Config->Regions.IsEmpty() ? INDEX_NONE : FMath::Clamp(Region, 0, Config->Regions.Num() - 1);
	if (Region != INDEX_NONE)
	{
		const auto& Bones = Config->Regions[Region].HitBones;
		if (Bone.IsNone() || (!Bones.Contains(Bone) && FWcBoneHitPreview::FindRegion(View->GetModel(), *Config, Bone) != Region))
		{
			Bone = Bones.IsEmpty() ? NAME_None : Bones[0];
		}
	}
	else Bone = NAME_None;
	View->UpdateHit(*Config, Region, Bone, Direction, Impact);
	PopulateRows();
}

TSharedRef<SWidget> SBoneHitPanel::Selectors()
{
	using namespace WcHitPanel;
	// The driver mesh faces +Y. Directions name the attacker's side, not the push vector.
	auto Forces = SNew(SUniformGridPanel).SlotPadding(FMargin(1));
	int32 Column = 0;
	auto AddForce = [&](const TCHAR* Name, FVector Force)
	{
		Forces->AddSlot(Column++, 0)[Choice(Name, [this, Force] { return Direction.Equals(Force, .001); },
			[this, Force] { SetDirection(Force); })];
	};
	AddForce(TEXT("正面"), -FVector::RightVector);
	AddForce(TEXT("背面"), FVector::RightVector);
	AddForce(TEXT("左侧"), -FVector::ForwardVector);
	AddForce(TEXT("右侧"), FVector::ForwardVector);
	AddForce(TEXT("上挑"), FVector::UpVector);
	AddForce(TEXT("下劈"), -FVector::UpVector);

	auto Levels = SNew(SUniformGridPanel).SlotPadding(FMargin(1));
	Column = 0;
	auto AddLevel = [&](const TCHAR* Name, EHitImpact Level)
	{
		Levels->AddSlot(Column++, 0)[Choice(Name, [this, Level] { return Impact == Level; },
			[this, Level] { Impact = Level; Refresh(); })];
	};
	AddLevel(TEXT("轻击"), EHitImpact::Light);
	AddLevel(TEXT("中击"), EHitImpact::Medium);
	AddLevel(TEXT("重击"), EHitImpact::Heavy);

	return SNew(SVerticalBox)
	+ SVerticalBox::Slot().AutoHeight().Padding(2, 3)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0)[Label(TEXT("部位"))]
		+ SHorizontalBox::Slot().FillWidth(1)[SNew(SComboButton).OnGetMenuContent(this, &SBoneHitPanel::RegionMenu)
			.ButtonContent()[SNew(STextBlock).Text_Lambda([this] { return RegionName(Region); })]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0)[Label(TEXT("命中骨骼"))]
		+ SHorizontalBox::Slot().FillWidth(1)[SNew(SComboButton).OnGetMenuContent(this, &SBoneHitPanel::BoneMenu)
			.ToolTipText(Text(TEXT("在此选择骨骼将使用骨骼原点。单击模型可指定碰撞接触点。")))
			.ButtonContent()[SNew(STextBlock).Text_Lambda([this] { return FText::FromName(Bone); })]]
		+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0).VAlign(VAlign_Center)
		[SNew(SCheckBox).OnCheckStateChanged_Lambda([this](ECheckBoxState State) { View->ShowOriginal(State == ECheckBoxState::Checked); })
			[SNew(STextBlock).Text(Text(TEXT("原始姿势")))]]
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SButton).Text(Text(TEXT("重置视角")))
			.OnClicked_Lambda([this] { View->Frame(); return FReply::Handled(); })]
	]
	+ SVerticalBox::Slot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(2)[Forces]
		+ SHorizontalBox::Slot().FillWidth(1).Padding(10, 0, 0, 0)[Levels]
	];
}

bool SBoneHitPanel::PickContact(FName Name, FVector Local)
{
	if (!Config.IsValid()) return false;
	const int32 Match = FWcBoneHitPreview::FindRegion(View->GetModel(), *Config, Name);
	if (Match == INDEX_NONE) return false;
	Region = Match;
	Bone = Name;
	SelectionMessage.Reset();
	View->SetContact(Name, Local);
	Refresh();
	ScrollToRegion();
	return true;
}

void SBoneHitPanel::SetDirection(FVector Value)
{
	if (!Config.IsValid() || Value.IsNearlyZero() || Direction.Equals(Value, 1.e-6)) return;
	Direction = Value.GetSafeNormal();
	View->UpdateHit(*Config, Region, Bone, Direction, Impact);
	PopulateRows();
}

TSharedRef<SWidget> SBoneHitPanel::ForceControls()
{
	using namespace WcHitPanel;
	auto Toggles = SNew(SHorizontalBox);
	auto Toggle = [&](const TCHAR* Name, const TCHAR* Tip, FLinearColor Color, bool SBoneHitViewport::* Field)
	{
		Toggles->AddSlot().AutoWidth().Padding(0, 0, 9, 0)
		[
			SNew(SCheckBox).ToolTipText(Text(Tip))
			.IsChecked_Lambda([this, Field] { return (*View).*Field ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([this, Field](ECheckBoxState State)
			{
				(*View).*Field = State == ECheckBoxState::Checked;
				View->RefreshViewport();
			})
			[SNew(STextBlock).Text(Text(Name)).ColorAndOpacity(Color)]
		];
	};
	Toggle(TEXT("命中点"), TEXT("黄点为基础姿势上的接触位置"), FLinearColor(1.f,.76f,.12f), &SBoneHitViewport::bShowPoint);
	Toggle(TEXT("方向"), TEXT("拖动红色圆柄，横向旋转，纵向调节仰角"), FLinearColor(1.f,.24f,.19f), &SBoneHitViewport::bShowDirection);
	Toggle(TEXT("力臂"), TEXT("从关节到命中点的有效力臂，使用实际计算长度"), FLinearColor(1.f,.47f,.12f), &SBoneHitViewport::bShowLevers);
	Toggle(TEXT("旋转轴"), TEXT("蓝色箭头为冲量旋转轴。选中骨骼后仅显示选中项的细节"), FLinearColor(.24f,.63f,1.f), &SBoneHitViewport::bShowAxes);
	Toggle(TEXT("转角"), TEXT("紫色弧线为当前帧的局部附加转角，圆点标记终点"), FLinearColor(.87f,.46f,1.f), &SBoneHitViewport::bShowAngles);
	Toggle(TEXT("受影响"), TEXT("绿色为受影响骨骼，当前帧达到上限时标红"), FLinearColor(.22f,.93f,.61f), &SBoneHitViewport::bShowAffected);
	return SNew(SVerticalBox)
	+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[Toggles]
	+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
		[SNew(STextBlock).Text(View.Get(), &SBoneHitViewport::HitStatus).AutoWrapText(true)]
		+ SHorizontalBox::Slot().AutoWidth()
		[SNew(SButton).Text(Text(TEXT("还原骨骼原点")))
			.OnClicked_Lambda([this] { View->SetContact(); Refresh(); return FReply::Handled(); })]
	]
	+ SVerticalBox::Slot().AutoHeight()
	[Label(TEXT("单击模型指定命中点   ·   拖动红色圆柄改变方向   ·   从骨骼树选择关节查看受力细节"))];
}

TSharedRef<SWidget> SBoneHitPanel::PreviewSettings()
{
	using namespace WcHitPanel;
	auto& Module = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
	FSinglePropertyParams Params;
	Params.NamePlacement = EPropertyNamePlacement::Hidden;
	Params.bHideAssetThumbnail = true;
	auto Mesh = Module.CreateSingleProperty(Config.Get(), GET_MEMBER_NAME_CHECKED(UWcBoneHitReactionConfig, PreviewMesh), Params);
	AnimationProperty = Module.CreateSingleProperty(Config.Get(), GET_MEMBER_NAME_CHECKED(UWcBoneHitReactionConfig, PreviewAnimation), Params);
	auto Time = Module.CreateSingleProperty(Config.Get(), GET_MEMBER_NAME_CHECKED(UWcBoneHitReactionConfig, PreviewTime), Params);
	return SNew(SVerticalBox)
	+ SVerticalBox::Slot().AutoHeight().Padding(0, 3)[Label(TEXT("预览模型"))]
	+ SVerticalBox::Slot().AutoHeight()[Mesh.ToSharedRef()]
	+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 3)[Label(TEXT("基础动画"))]
	+ SVerticalBox::Slot().AutoHeight()
	[
		SNew(SObjectPropertyEntryBox).AllowedClass(UAnimSequence::StaticClass())
		.PropertyHandle(AnimationProperty->GetPropertyHandle()).DisplayThumbnail(false)
		.OnShouldFilterAsset_Lambda([Weak = TWeakPtr<SBoneHitViewport>(View)](const FAssetData& Data)
		{
			const auto Pinned = Weak.Pin();
			const auto* Model = Pinned ? Pinned->GetModel() : nullptr;
			return Model && Model->GetSkeleton()->ShouldFilterAsset(Data);
		})
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(0, 6)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,6,0)[Label(TEXT("采样时间"))]
		+ SHorizontalBox::Slot().FillWidth(1)[Time.ToSharedRef()]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[SNew(STextBlock).Text_Lambda([this] { return Text(*FString::Printf(TEXT(" / %.2fs"), View->GetAnimLength())); })]
	]
	+ SVerticalBox::Slot().AutoHeight()
	[
		SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(FLinearColor(1.f,.6f,.18f))
		.Visibility_Lambda([this]
		{
			return !View->GetPoseMessage().IsEmpty() || (Config.IsValid() && Config->PreviewTime > View->GetAnimLength())
				? EVisibility::Visible : EVisibility::Collapsed;
		})
		.Text_Lambda([this]
		{
			if (!View->GetPoseMessage().IsEmpty()) return FText::FromString(View->GetPoseMessage());
			return Config.IsValid() && Config->PreviewTime > View->GetAnimLength() ? Text(TEXT("超出动画时长，预览末帧")) : FText();
		})
	];
}

TSharedRef<SWidget> SBoneHitPanel::SkeletonPanel()
{
	using namespace WcHitPanel;
	return SNew(SVerticalBox)
	+ SVerticalBox::Slot().AutoHeight().Padding(6, 4)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
		[SNew(STextBlock).Font(FAppStyle::GetFontStyle("NormalFontBold")).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			.Text_Lambda([this] { return View->GetModel() ? FText::FromName(View->GetModel()->GetSkeleton()->GetFName()) : Text(TEXT("无骨架")); })]
		+ SHorizontalBox::Slot().AutoWidth()
		[SNew(SCheckBox).OnCheckStateChanged_Lambda([this](ECheckBoxState S) { View->bShowBones = S == ECheckBoxState::Checked; View->RefreshViewport(); })
			[SNew(STextBlock).Text(Text(TEXT("显示骨架"))) ]]
	]
	+ SVerticalBox::Slot().FillHeight(1)
	[
		SAssignNew(BoneTree, SBoneHitTree)
		.OnHighlight_Lambda([this](const TArray<FName>& Names) { SelectionMessage.Reset(); View->Highlight(Names); })
		.OnPreview(this, &SBoneHitPanel::PreviewBone)
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(6, 4)
	[
		SNew(STextBlock).AutoWrapText(true)
		.Text_Lambda([this] { return SelectionMessage.IsEmpty() ? Text(TEXT("Ctrl 多选  ·  Shift 连选  ·  双击预览")) : FText::FromString(SelectionMessage); })
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(4)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).Padding(1)
		[SNew(SButton).Text(Text(TEXT("+ 命中骨骼"))).HAlign(HAlign_Center)
			.ToolTipText(Text(TEXT("将所有选中骨骼加入当前部位 Hit Bones，跳过已配置的骨骼。")))
			.IsEnabled_Lambda([this] { return CanAddBone(false); })
			.OnClicked_Lambda([this] { AddSelectedBones(false); return FReply::Handled(); })]
		+ SHorizontalBox::Slot().FillWidth(1).Padding(1)
		[SNew(SButton).Text(Text(TEXT("+ 受影响骨骼"))).HAlign(HAlign_Center)
			.ToolTipText(Text(TEXT("将所有选中骨骼加入当前部位 Links，跳过已有条目。新条目使用默认权重和延迟。")))
			.IsEnabled_Lambda([this] { return CanAddBone(true); })
			.OnClicked_Lambda([this] { AddSelectedBones(true); return FReply::Handled(); })]
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(6, 4)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
		[SNew(STextBlock).AutoWrapText(true).Text_Lambda([this]
		{
			const auto& Names = BoneTree->GetSelected();
			if (Names.IsEmpty()) return FText::FromString(TEXT("当前部位   ") + RegionName(Region).ToString());
			FString Summary = Names.Num() == 1 ? Names[0].ToString() : FString::Printf(TEXT("已选 %d 根"), Names.Num());
			const int32 Hidden = BoneTree->GetFilteredCount();
			if (Hidden) Summary += FString::Printf(TEXT("（含 %d 根已筛除）"), Hidden);
			return FText::FromString(Summary + TEXT("  →  ") + RegionName(Region).ToString());
		}).ToolTipText_Lambda([this]
		{
			return FText::FromString(FString::JoinBy(BoneTree->GetSelected(), TEXT(", "), [](FName Name) { return Name.ToString(); }));
		})]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[SNew(SButton).Text(Text(TEXT("清空选择")))
			.IsEnabled_Lambda([this] { return !BoneTree->GetSelected().IsEmpty(); })
			.OnClicked_Lambda([this] { BoneTree->ClearSelection(); return FReply::Handled(); })]
	];
}

void SBoneHitPanel::PreviewBone(FName Name)
{
	if (!PickContact(Name, FVector::ZeroVector))
	{
		SelectionMessage = FString::Printf(TEXT("%s 及其父级未配置命中部位"), *Name.ToString());
		return;
	}
	View->SetContact();
}

bool SBoneHitPanel::CanAddName(FName Name, bool bLink) const
{
	if (!Config.IsValid() || !Config->Regions.IsValidIndex(Region) || !View->GetModel()) return false;
	if (Name.IsNone() || View->GetModel()->GetRefSkeleton().FindBoneIndex(Name) == INDEX_NONE) return false;
	if (bLink) return !Config->Regions[Region].Links.ContainsByPredicate([Name](const auto& Link) { return Link.Bone == Name; });
	return !Config->Regions.ContainsByPredicate([Name](const auto& R) { return R.HitBones.Contains(Name); });
}

bool SBoneHitPanel::CanAddBone(bool bLink) const
{
	return BoneTree->GetSelected().ContainsByPredicate([this, bLink](FName Name) { return CanAddName(Name, bLink); });
}

void SBoneHitPanel::AddSelectedBones(bool bLink)
{
	const auto Pending = BoneTree->GetSelected().FilterByPredicate([this, bLink](FName Name) { return CanAddName(Name, bLink); });
	if (Pending.IsEmpty()) return;
	const FScopedTransaction Transaction(FText::FromString(bLink ? TEXT("添加受影响骨骼") : TEXT("添加命中骨骼")));
	auto* Property = WcHitPanel::RegionsProperty();
	Config->Modify();
	Config->PreEditChange(Property);
	auto& Target = Config->Regions[Region];
	if (bLink)
	{
		for (FName Name : Pending) Target.Links.AddDefaulted_GetRef().Bone = Name;
	}
	else
	{
		Target.HitBones.Append(Pending);
		Bone = Pending[0];
	}
	const int32 Skipped = BoneTree->GetSelected().Num() - Pending.Num();
	SelectionMessage = FString::Printf(TEXT("已添加 %d 根，跳过 %d 根"), Pending.Num(), Skipped);
	FPropertyChangedEvent Edit(Property, EPropertyChangeType::ArrayAdd);
	Config->PostEditChangeProperty(Edit);
	Details->ForceRefresh();
	ScrollToRegion();
}

void SBoneHitPanel::UpdateMissingBones()
{
	MissingBones.Reset();
	if (!View->GetModel()) return;
	const auto& Ref = View->GetModel()->GetRefSkeleton();
	TArray<FString> Missing;
	auto Check = [&](FName Name)
	{
		if (Ref.FindBoneIndex(Name) == INDEX_NONE) Missing.AddUnique(Name.ToString());
	};
	for (const auto& R : Config->Regions)
	{
		for (FName Name : R.HitBones) Check(Name);
		for (const auto& Link : R.Links) Check(Link.Bone);
	}
	if (!Missing.IsEmpty()) MissingBones = TEXT("模型缺少骨骼   ") + FString::Join(Missing, TEXT(", "));
}

TSharedRef<SWidget> SBoneHitPanel::Transport()
{
	using namespace WcHitPanel;
	auto Speeds = SNew(SUniformGridPanel).SlotPadding(FMargin(1));
	int32 Column = 0;
	for (float Speed : { .1f, .25f, .5f, 1.f })
	{
		Speeds->AddSlot(Column++, 0)[Choice(*FString::Printf(TEXT("%gx"), Speed),
			[this, Speed] { return View->Rate == Speed; }, [this, Speed] { View->Rate = Speed; })];
	}
	return SNew(SVerticalBox)
	+ SVerticalBox::Slot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(2, 0)
		[SNew(SButton).Text_Lambda([this] { return Text(View->IsPlaying() ? TEXT("暂停") : TEXT("播放")); })
			.OnClicked_Lambda([this] { View->TogglePlay(); return FReply::Handled(); })]
		+ SHorizontalBox::Slot().AutoWidth().Padding(2, 0)
		[SNew(SButton).Text(Text(TEXT("峰值定格")))
			.ToolTipText(Text(TEXT("定格到自身旋转最大的骨骼达峰时刻，修改参数时跟随新峰值")))
			.ButtonColorAndOpacity_Lambda([this] { return View->IsTracking(NAME_None) ? FLinearColor(.08f,.5f,.7f) : FLinearColor::White; })
			.OnClicked_Lambda([this] { View->HoldPeak(); return FReply::Handled(); })]
		+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0).VAlign(VAlign_Center)
		[SNew(SCheckBox).IsChecked(ECheckBoxState::Checked)
			.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { View->bLoop = State == ECheckBoxState::Checked; })
			[SNew(STextBlock).Text(Text(TEXT("循环")))]]
		+ SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Right)[Speeds]
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(0, 5)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
		[SNew(SSlider).StepSize(.001f)
			.Value_Lambda([this] { const auto& P = View->GetPreview(); return P.Duration > 0. ? float(P.Position / P.Duration) : 0.f; })
			.OnValueChanged_Lambda([this](float Value) { View->Scrub(View->GetPreview().Duration * Value); })]
		+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0)
		[SNew(STextBlock).Text_Lambda([this]
		{
			const auto& P = View->GetPreview();
			return Text(*FString::Printf(TEXT("%.1f / %.1f ms"), P.Position * 1000., P.Duration * 1000.));
		})]
	];
}

void SBoneHitPanel::PopulateRows()
{
	using namespace WcHitPanel;
	Rows->ClearChildren();
	auto AddCell = [](const TSharedRef<SHorizontalBox>& Line, float Width, TSharedRef<SWidget> Widget)
	{
		Line->AddSlot().FillWidth(Width).VAlign(VAlign_Center).Padding(2, 2)[Widget];
	};
	auto Header = SNew(SHorizontalBox);
	AddCell(Header, 1.65f, Label(TEXT("骨骼")));
	for (const auto* Name : { TEXT("自身"), TEXT("合成"), TEXT("峰值"), TEXT("限幅") }) AddCell(Header, 1.f, Label(Name));
	Rows->AddSlot().AutoHeight().Padding(6, 0)[Header];
	for (const auto& Reading : View->GetPreview().Readings)
	{
		const FName Name = Reading.Bone;
		auto Line = SNew(SHorizontalBox);
		AddCell(Line, 1.65f, SNew(SButton).Text(FText::FromName(Name)).IsEnabled(Reading.Peak > 0.)
			.ButtonColorAndOpacity_Lambda([this, Name] { return View->IsTracking(Name) ? FLinearColor(.08f,.5f,.7f) : FLinearColor::White; })
			.ToolTipText(Text(*FString::Printf(TEXT("%s   %.1f ms"), *Name.ToString(), Reading.PeakTime * 1000.)))
			.OnClicked_Lambda([this, Name] { View->HoldPeak(Name); return FReply::Handled(); }));
		for (auto Field : { &FWcHitBoneReading::Current, &FWcHitBoneReading::InheritedPoseAngle, &FWcHitBoneReading::Peak })
		{
			AddCell(Line, 1.f, SNew(STextBlock).Text_Lambda([this, Name, Field]
			{
				const auto* Row = View->GetPreview().Readings.FindByPredicate([Name](const auto& R) { return R.Bone == Name; });
				return Row && !Row->bMissing ? Text(*FString::Printf(TEXT("%.2f°"), Row->*Field)) : Text(TEXT("—"));
			}));
		}
		AddCell(Line, 1.f, SNew(STextBlock)
			.ColorAndOpacity(Reading.bLimited || Reading.bMissing ? FLinearColor(1.f, .55f, .15f) : FLinearColor(.4f, .8f, .7f))
			.Text(Text(Reading.bMissing ? TEXT("缺失") : Reading.bLimited ? TEXT("已限幅") : TEXT("正常"))));
		Rows->AddSlot().AutoHeight().Padding(6, 0)[Line];
	}
}
