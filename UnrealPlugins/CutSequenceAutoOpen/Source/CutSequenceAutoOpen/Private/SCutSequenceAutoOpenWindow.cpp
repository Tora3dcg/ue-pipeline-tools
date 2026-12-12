#include "SCutSequenceAutoOpenWindow.h"

#include "CutSequenceAutoOpenLog.h"
#include "CutSequenceAutoOpenTable.h"

#include "Camera/CameraActor.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "Framework/Notifications/NotificationManager.h"
#include "LevelSequence.h"
#include "PropertyCustomizationHelpers.h"
#include "Styling/AppStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "CutSequenceAutoOpenWindow"

namespace CutSequenceAutoOpenWindowColors
{
	static const FLinearColor ErrorColor(1.0f, 0.35f, 0.3f);
	static const FLinearColor OkColor(0.4f, 0.85f, 0.45f);
	static const FLinearColor PendingColor(1.0f, 0.75f, 0.25f);
	static const FLinearColor DimColor(0.55f, 0.55f, 0.55f);
}

void SCutSequenceAutoOpenWindow::Construct(const FArguments& InArgs)
{

	LoadFromTable();
	RefreshCameraOptions();

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		.Padding(8.0f)
		[
			SNew(SVerticalBox)

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 0.0f, 0.0f, 8.0f)
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.Text(LOCTEXT("Intro", "Each row is a level sequence and the cameras that open it. When a level viewport is set to look through one of these cameras (the viewport's camera menu), the sequence opens in Sequencer. A camera can belong to only one sequence. Press Apply to use the table."))
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(6.0f, 0.0f, 6.0f, 4.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SBox)
					.WidthOverride(340.0f)
					[
						SNew(STextBlock)
						.Font(FAppStyle::GetFontStyle("NormalFontBold"))
						.Text(LOCTEXT("SequenceHeader", "Sequence"))
					]
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.Padding(12.0f, 0.0f, 0.0f, 0.0f)
				[
					SNew(STextBlock)
					.Font(FAppStyle::GetFontStyle("NormalFontBold"))
					.Text(LOCTEXT("CamerasHeader", "Cameras"))
				]
			]

			+ SVerticalBox::Slot()
			.FillHeight(1.0f)
			[
				SAssignNew(RowsScrollBox, SScrollBox)
				+ SScrollBox::Slot()
				[
					SAssignNew(RowsBox, SVerticalBox)
				]
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 8.0f, 0.0f, 0.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					MakeIconButton(TEXT("Icons.Plus"), LOCTEXT("AddSequence", "Add Sequence"),
						LOCTEXT("AddSequenceTip", "Add a row for another level sequence."),
						FOnClicked::CreateSP(this, &SCutSequenceAutoOpenWindow::OnAddSequence))
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.VAlign(VAlign_Center)
				.Padding(12.0f, 0.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(STextBlock)
						.AutoWrapText(true)
						.Visibility_Lambda([this]() { return MessageText.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
						.Text_Lambda([this]() { return MessageText; })
						.ColorAndOpacity_Lambda([this]() { return FSlateColor(bMessageIsError ? CutSequenceAutoOpenWindowColors::ErrorColor : CutSequenceAutoOpenWindowColors::OkColor); })
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(STextBlock)
						.Visibility_Lambda([this]() { return bChanged ? EVisibility::Visible : EVisibility::Collapsed; })
						.Text(LOCTEXT("NotApplied", "Changes are not applied yet. Press Apply."))
						.ColorAndOpacity(FSlateColor(CutSequenceAutoOpenWindowColors::PendingColor))
					]
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(SButton)
					.ToolTipText(LOCTEXT("ApplyTip", "Use this table and save it in the project's Config/DefaultEditor.ini."))
					.OnClicked(FOnClicked::CreateSP(this, &SCutSequenceAutoOpenWindow::OnApply))
					[
						SNew(STextBlock)
						.Text(LOCTEXT("Apply", "Apply"))
					]
				]
			]
		]
	];

	RebuildRows();
}

void SCutSequenceAutoOpenWindow::LoadFromTable()
{
	Rows.Reset();
	for (const FCutSequenceCameraEntry& Entry : GetDefault<UCutSequenceAutoOpenTable>()->Entries)
	{
		FRow& Row = Rows.AddDefaulted_GetRef();
		Row.Sequence = Entry.Sequence.ToSoftObjectPath();
		for (const TSoftObjectPtr<ACameraActor>& Camera : Entry.Cameras)
		{
			Row.Cameras.Add(Camera.ToSoftObjectPath());
		}
	}
}

void SCutSequenceAutoOpenWindow::RefreshCameraOptions()
{
	CameraOptions.Reset();
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World)
	{
		return;
	}
	for (TActorIterator<ACameraActor> It(World); It; ++It)
	{
		ACameraActor* Camera = *It;
		// Skip cameras that only exist for the moment (e.g. spawned by an open sequence): they cannot be stored.
		if (!IsValid(Camera) || Camera->HasAnyFlags(RF_Transient))
		{
			continue;
		}
		TSharedPtr<FCameraOption> Option = MakeShared<FCameraOption>();
		Option->Path = FSoftObjectPath(Camera);
		Option->Label = Camera->GetActorLabel();
		CameraOptions.Add(Option);
	}
	CameraOptions.Sort([](const TSharedPtr<FCameraOption>& A, const TSharedPtr<FCameraOption>& B)
	{
		return A->Label < B->Label;
	});
}

void SCutSequenceAutoOpenWindow::RequestRebuild()
{
	// Widgets are rebuilt on the next tick: the button or list that reported the change is still running.
	if (!bRebuildPending)
	{
		bRebuildPending = true;
		RegisterActiveTimer(0.0f, FWidgetActiveTimerDelegate::CreateSP(this, &SCutSequenceAutoOpenWindow::HandleRebuild));
	}
}

EActiveTimerReturnType SCutSequenceAutoOpenWindow::HandleRebuild(double InCurrentTime, float InDeltaTime)
{
	bRebuildPending = false;
	RebuildRows();
	if (bScrollToEndAfterRebuild)
	{
		// The new row has no size until the next layout pass, so scroll a moment later,
		// once it has been measured; scrolling now would stop one row short.
		RegisterActiveTimer(0.05f, FWidgetActiveTimerDelegate::CreateSPLambda(this, [this](double, float)
		{
			if (RowsScrollBox.IsValid())
			{
				RowsScrollBox->ScrollToEnd();
			}
			return EActiveTimerReturnType::Stop;
		}));
	}
	bScrollToEndAfterRebuild = false;
	return EActiveTimerReturnType::Stop;
}

void SCutSequenceAutoOpenWindow::RebuildRows()
{
	if (!RowsBox.IsValid())
	{
		return;
	}
	RowsBox->ClearChildren();
	if (Rows.Num() == 0)
	{
		RowsBox->AddSlot()
		.AutoHeight()
		.Padding(6.0f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("Empty", "No sequences yet. Press Add Sequence."))
			.ColorAndOpacity(FSlateColor(CutSequenceAutoOpenWindowColors::DimColor))
		];
	}
	for (int32 RowIndex = 0; RowIndex < Rows.Num(); ++RowIndex)
	{
		RowsBox->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 4.0f)
		[
			MakeRowWidget(RowIndex)
		];
	}
}

TSharedRef<SWidget> SCutSequenceAutoOpenWindow::MakeRowWidget(int32 RowIndex)
{
	TSharedRef<SVerticalBox> CameraBox = SNew(SVerticalBox);
	for (int32 CameraIndex = 0; CameraIndex < Rows[RowIndex].Cameras.Num(); ++CameraIndex)
	{
		CameraBox->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 2.0f)
		[
			MakeCameraSlot(RowIndex, CameraIndex)
		];
	}
	CameraBox->AddSlot()
	.AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		[
			MakeIconButton(TEXT("Icons.Plus"), LOCTEXT("AddCamera", "Add Camera"),
				LOCTEXT("AddCameraTip", "Add another camera that opens this sequence."),
				FOnClicked::CreateSP(this, &SCutSequenceAutoOpenWindow::OnAddCamera, RowIndex))
		]
	];

	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
		.Padding(6.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Top)
			[
				SNew(SBox)
				.WidthOverride(340.0f)
				[
					SNew(SObjectPropertyEntryBox)
					.AllowedClass(ULevelSequence::StaticClass())
					.ObjectPath_Lambda([this, RowIndex]()
					{
						return Rows.IsValidIndex(RowIndex) ? Rows[RowIndex].Sequence.ToString() : FString();
					})
					.OnObjectChanged_Lambda([this, RowIndex](const FAssetData& AssetData)
					{
						OnSequenceChosen(AssetData, RowIndex);
					})
					.AllowClear(true)
					.DisplayUseSelected(true)
					.DisplayBrowse(true)
					.DisplayThumbnail(false)
				]
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.Padding(12.0f, 0.0f, 0.0f, 0.0f)
			[
				CameraBox
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Top)
			.Padding(8.0f, 0.0f, 0.0f, 0.0f)
			[
				MakeIconButton(TEXT("Icons.Delete"), FText::GetEmpty(),
					LOCTEXT("RemoveRowTip", "Remove this sequence and its cameras from the table."),
					FOnClicked::CreateSP(this, &SCutSequenceAutoOpenWindow::OnRemoveRow, RowIndex))
			]
		];
}

TSharedRef<SWidget> SCutSequenceAutoOpenWindow::MakeCameraSlot(int32 RowIndex, int32 CameraIndex)
{
	using FComboType = SComboBox<TSharedPtr<FCameraOption>>;

	// The list of cameras is read again every time a list is opened, so cameras added to the level show up.
	TSharedRef<TWeakPtr<FComboType>> ComboHolder = MakeShared<TWeakPtr<FComboType>>();
	TSharedRef<FComboType> Combo = SNew(FComboType)
		.OptionsSource(&CameraOptions)
		.OnComboBoxOpening_Lambda([this, ComboHolder]()
		{
			RefreshCameraOptions();
			if (TSharedPtr<FComboType> Pinned = ComboHolder->Pin())
			{
				Pinned->RefreshOptions();
			}
		})
		.OnGenerateWidget_Lambda([this, RowIndex](TSharedPtr<FCameraOption> Option) -> TSharedRef<SWidget>
		{
			FText Note;
			const int32 UsedBy = Option.IsValid() ? FindRowUsingCamera(Option->Path, INDEX_NONE, INDEX_NONE) : INDEX_NONE;
			if (UsedBy == RowIndex)
			{
				Note = LOCTEXT("InThisRow", "(in this row)");
			}
			else if (UsedBy != INDEX_NONE)
			{
				Note = FText::Format(LOCTEXT("InOtherRow", "(used by {0})"), FText::FromString(DescribeSequence(Rows[UsedBy].Sequence)));
			}
			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(STextBlock)
					.Text(FText::FromString(Option.IsValid() ? Option->Label : FString()))
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(8.0f, 0.0f, 0.0f, 0.0f)
				[
					SNew(STextBlock)
					.Text(Note)
					.ColorAndOpacity(FSlateColor(CutSequenceAutoOpenWindowColors::DimColor))
				];
		})
		.OnSelectionChanged_Lambda([this, RowIndex, CameraIndex](TSharedPtr<FCameraOption> Option, ESelectInfo::Type SelectInfo)
		{
			OnCameraChosen(Option, SelectInfo, RowIndex, CameraIndex);
		})
		[
			SNew(STextBlock)
			.Text_Lambda([this, RowIndex, CameraIndex]()
			{
				if (!Rows.IsValidIndex(RowIndex) || !Rows[RowIndex].Cameras.IsValidIndex(CameraIndex))
				{
					return FText::GetEmpty();
				}
				const FSoftObjectPath& Path = Rows[RowIndex].Cameras[CameraIndex];
				return Path.IsNull() ? LOCTEXT("ChooseCamera", "Choose a camera...") : FText::FromString(DescribeCamera(Path));
			})
		];
	*ComboHolder = Combo;

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		[
			Combo
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.Padding(4.0f, 0.0f, 0.0f, 0.0f)
		[
			MakeIconButton(TEXT("Icons.Minus"), FText::GetEmpty(),
				LOCTEXT("RemoveCameraTip", "Remove this camera from the row."),
				FOnClicked::CreateSP(this, &SCutSequenceAutoOpenWindow::OnRemoveCamera, RowIndex, CameraIndex))
		];
}

TSharedRef<SWidget> SCutSequenceAutoOpenWindow::MakeIconButton(FName IconName, const FText& Label, const FText& ToolTip, FOnClicked OnClicked) const
{
	TSharedRef<SHorizontalBox> Content = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			SNew(SImage)
			.Image(FAppStyle::GetBrush(IconName))
			.ColorAndOpacity(FSlateColor::UseForeground())
		];
	if (!Label.IsEmpty())
	{
		Content->AddSlot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(4.0f, 0.0f, 0.0f, 0.0f)
		[
			SNew(STextBlock)
			.Text(Label)
		];
	}
	return SNew(SButton)
		.ToolTipText(ToolTip)
		.OnClicked(OnClicked)
		[
			Content
		];
}

FString SCutSequenceAutoOpenWindow::DescribeCamera(const FSoftObjectPath& Path) const
{
	if (const AActor* Actor = Cast<AActor>(Path.ResolveObject()))
	{
		return Actor->GetActorLabel();
	}
	FString Name = Path.GetSubPathString();
	int32 Dot = INDEX_NONE;
	if (Name.FindLastChar(TEXT('.'), Dot))
	{
		Name = Name.Mid(Dot + 1);
	}
	if (Name.IsEmpty())
	{
		Name = Path.ToString();
	}
	return FText::Format(LOCTEXT("CameraNotInLevel", "{0} (not in the open level)"), FText::FromString(Name)).ToString();
}

FString SCutSequenceAutoOpenWindow::DescribeSequence(const FSoftObjectPath& Path)
{
	return Path.IsNull() ? LOCTEXT("NoSequence", "(no sequence)").ToString() : Path.GetAssetName();
}

int32 SCutSequenceAutoOpenWindow::FindRowUsingCamera(const FSoftObjectPath& Camera, int32 IgnoreRow, int32 IgnoreCamera) const
{
	if (Camera.IsNull())
	{
		return INDEX_NONE;
	}
	for (int32 RowIndex = 0; RowIndex < Rows.Num(); ++RowIndex)
	{
		for (int32 CameraIndex = 0; CameraIndex < Rows[RowIndex].Cameras.Num(); ++CameraIndex)
		{
			if (RowIndex == IgnoreRow && CameraIndex == IgnoreCamera)
			{
				continue;
			}
			if (Rows[RowIndex].Cameras[CameraIndex] == Camera)
			{
				return RowIndex;
			}
		}
	}
	return INDEX_NONE;
}

int32 SCutSequenceAutoOpenWindow::FindRowUsingSequence(const FSoftObjectPath& Sequence, int32 IgnoreRow) const
{
	if (Sequence.IsNull())
	{
		return INDEX_NONE;
	}
	for (int32 RowIndex = 0; RowIndex < Rows.Num(); ++RowIndex)
	{
		if (RowIndex != IgnoreRow && Rows[RowIndex].Sequence == Sequence)
		{
			return RowIndex;
		}
	}
	return INDEX_NONE;
}

void SCutSequenceAutoOpenWindow::OnSequenceChosen(const FAssetData& AssetData, int32 RowIndex)
{
	if (!Rows.IsValidIndex(RowIndex))
	{
		return;
	}
	const FSoftObjectPath NewPath = AssetData.IsValid() ? AssetData.GetSoftObjectPath() : FSoftObjectPath();
	if (NewPath == Rows[RowIndex].Sequence)
	{
		return;
	}
	const int32 OtherRow = FindRowUsingSequence(NewPath, RowIndex);
	if (OtherRow != INDEX_NONE)
	{
		ShowMessage(FText::Format(LOCTEXT("SequenceTaken", "{0} already has a row (row {1}). Add the cameras to that row."),
			FText::FromString(DescribeSequence(NewPath)), FText::AsNumber(OtherRow + 1)), true, true);
		RequestRebuild();
		return;
	}
	Rows[RowIndex].Sequence = NewPath;
	MarkChanged();
	RequestRebuild();
}

void SCutSequenceAutoOpenWindow::OnCameraChosen(TSharedPtr<FCameraOption> Option, ESelectInfo::Type SelectInfo, int32 RowIndex, int32 CameraIndex)
{
	if (!Option.IsValid() || SelectInfo == ESelectInfo::OnNavigation)
	{
		return;
	}
	if (!Rows.IsValidIndex(RowIndex) || !Rows[RowIndex].Cameras.IsValidIndex(CameraIndex))
	{
		return;
	}
	if (Rows[RowIndex].Cameras[CameraIndex] == Option->Path)
	{
		return;
	}
	const int32 UsedBy = FindRowUsingCamera(Option->Path, RowIndex, CameraIndex);
	if (UsedBy != INDEX_NONE)
	{
		// One camera, one sequence: refuse and say where the camera already is.
		const FText Text = (UsedBy == RowIndex)
			? FText::Format(LOCTEXT("CameraInThisRow", "{0} is already in this row."), FText::FromString(Option->Label))
			: FText::Format(LOCTEXT("CameraTaken", "{0} is already used by {1}. A camera can open only one sequence: remove it from {1} first."),
				FText::FromString(Option->Label), FText::FromString(DescribeSequence(Rows[UsedBy].Sequence)));
		ShowMessage(Text, true, true);
		RequestRebuild();
		return;
	}
	Rows[RowIndex].Cameras[CameraIndex] = Option->Path;
	MarkChanged();
	RequestRebuild();
}

FReply SCutSequenceAutoOpenWindow::OnAddSequence()
{
	FRow& Row = Rows.AddDefaulted_GetRef();
	Row.Cameras.AddDefaulted();
	MarkChanged();
	bScrollToEndAfterRebuild = true;
	RequestRebuild();
	return FReply::Handled();
}

FReply SCutSequenceAutoOpenWindow::OnRemoveRow(int32 RowIndex)
{
	if (Rows.IsValidIndex(RowIndex))
	{
		Rows.RemoveAt(RowIndex);
		MarkChanged();
		RequestRebuild();
	}
	return FReply::Handled();
}

FReply SCutSequenceAutoOpenWindow::OnAddCamera(int32 RowIndex)
{
	if (Rows.IsValidIndex(RowIndex))
	{
		Rows[RowIndex].Cameras.AddDefaulted();
		MarkChanged();
		RequestRebuild();
	}
	return FReply::Handled();
}

FReply SCutSequenceAutoOpenWindow::OnRemoveCamera(int32 RowIndex, int32 CameraIndex)
{
	if (Rows.IsValidIndex(RowIndex) && Rows[RowIndex].Cameras.IsValidIndex(CameraIndex))
	{
		Rows[RowIndex].Cameras.RemoveAt(CameraIndex);
		MarkChanged();
		RequestRebuild();
	}
	return FReply::Handled();
}

FReply SCutSequenceAutoOpenWindow::OnApply()
{
	TArray<FCutSequenceCameraEntry> NewEntries;
	TMap<FSoftObjectPath, int32> CameraRows;
	for (int32 RowIndex = 0; RowIndex < Rows.Num(); ++RowIndex)
	{
		const FRow& Row = Rows[RowIndex];
		TArray<FSoftObjectPath> Cameras;
		for (const FSoftObjectPath& Camera : Row.Cameras)
		{
			if (!Camera.IsNull())
			{
				Cameras.AddUnique(Camera);
			}
		}
		if (Row.Sequence.IsNull())
		{
			if (Cameras.Num() > 0)
			{
				ShowMessage(FText::Format(LOCTEXT("RowWithoutSequence", "Row {0} has cameras but no sequence. Choose a sequence or remove the row. Nothing was applied."),
					FText::AsNumber(RowIndex + 1)), true, true);
				return FReply::Handled();
			}
			continue;
		}
		const int32 OtherRow = FindRowUsingSequence(Row.Sequence, RowIndex);
		if (OtherRow != INDEX_NONE)
		{
			ShowMessage(FText::Format(LOCTEXT("SequenceTwice", "{0} is in rows {1} and {2}. Keep one row. Nothing was applied."),
				FText::FromString(DescribeSequence(Row.Sequence)), FText::AsNumber(FMath::Min(RowIndex, OtherRow) + 1), FText::AsNumber(FMath::Max(RowIndex, OtherRow) + 1)), true, true);
			return FReply::Handled();
		}
		for (const FSoftObjectPath& Camera : Cameras)
		{
			if (const int32* PreviousRow = CameraRows.Find(Camera))
			{
				ShowMessage(FText::Format(LOCTEXT("CameraTwice", "{0} is in both {1} and {2}. A camera can open only one sequence. Nothing was applied."),
					FText::FromString(DescribeCamera(Camera)), FText::FromString(DescribeSequence(Rows[*PreviousRow].Sequence)), FText::FromString(DescribeSequence(Row.Sequence))), true, true);
				return FReply::Handled();
			}
			CameraRows.Add(Camera, RowIndex);
		}
		FCutSequenceCameraEntry& Entry = NewEntries.AddDefaulted_GetRef();
		Entry.Sequence = TSoftObjectPtr<ULevelSequence>(Row.Sequence);
		for (const FSoftObjectPath& Camera : Cameras)
		{
			Entry.Cameras.Add(TSoftObjectPtr<ACameraActor>(Camera));
		}
	}

	UCutSequenceAutoOpenTable* Table = GetMutableDefault<UCutSequenceAutoOpenTable>();
	Table->Entries = MoveTemp(NewEntries);
	const bool bSaved = Table->SaveToProjectConfig();

	bChanged = false;
	LoadFromTable();
	RequestRebuild();
	if (bSaved)
	{
		ShowMessage(FText::Format(LOCTEXT("Applied", "Applied: {0} sequences, {1} cameras. Saved in Config/DefaultEditor.ini."),
			FText::AsNumber(Table->Entries.Num()), FText::AsNumber(CameraRows.Num())), false, false);
	}
	else
	{
		ShowMessage(LOCTEXT("AppliedNotSaved", "Applied for this session, but Config/DefaultEditor.ini could not be written (is it read-only?)."), true, true);
	}
	return FReply::Handled();
}

void SCutSequenceAutoOpenWindow::ShowMessage(const FText& Text, bool bError, bool bNotify)
{
	MessageText = Text;
	bMessageIsError = bError;
	UE_LOG(LogCutSequenceAutoOpen, Display, TEXT("Table window: %s"), *Text.ToString());
	if (bNotify)
	{
		FNotificationInfo Info(Text);
		Info.ExpireDuration = 5.0f;
		Info.bFireAndForget = true;
		TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info);
		if (Item.IsValid())
		{
			Item->SetCompletionState(bError ? SNotificationItem::CS_Fail : SNotificationItem::CS_Success);
		}
	}
}

void SCutSequenceAutoOpenWindow::MarkChanged()
{
	bChanged = true;
	MessageText = FText::GetEmpty();
}

#undef LOCTEXT_NAMESPACE
