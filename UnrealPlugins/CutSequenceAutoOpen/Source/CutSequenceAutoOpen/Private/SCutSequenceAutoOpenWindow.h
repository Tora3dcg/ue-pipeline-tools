// Cut Sequence Auto Open: the table window (Tools > Cut Sequence Auto Open).
// One row per level sequence; each row lists the cameras that open it ("Add Camera" adds another camera).
// A camera can be in only one row: choosing a camera that another row already uses is refused with a message.
// Changes are kept in the window until Apply writes them to the table (Config/DefaultEditor.ini).
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Types/SlateEnums.h"

class SVerticalBox;
class SScrollBox;
struct FAssetData;

class SCutSequenceAutoOpenWindow : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SCutSequenceAutoOpenWindow) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	/** A row being edited: a sequence and its cameras (an empty path is a slot with no camera chosen yet). */
	struct FRow
	{
		FSoftObjectPath Sequence;
		TArray<FSoftObjectPath> Cameras;
	};

	/** A camera in the open level, offered in the camera lists. */
	struct FCameraOption
	{
		FSoftObjectPath Path;
		FString Label;
	};

	void LoadFromTable();
	void RefreshCameraOptions();
	void RequestRebuild();
	EActiveTimerReturnType HandleRebuild(double InCurrentTime, float InDeltaTime);
	void RebuildRows();
	TSharedRef<SWidget> MakeRowWidget(int32 RowIndex);
	TSharedRef<SWidget> MakeCameraSlot(int32 RowIndex, int32 CameraIndex);
	TSharedRef<SWidget> MakeIconButton(FName IconName, const FText& Label, const FText& ToolTip, FOnClicked OnClicked) const;

	FString DescribeCamera(const FSoftObjectPath& Path) const;
	static FString DescribeSequence(const FSoftObjectPath& Path);
	/** Row that already holds this camera (ignoring one slot), or INDEX_NONE. */
	int32 FindRowUsingCamera(const FSoftObjectPath& Camera, int32 IgnoreRow, int32 IgnoreCamera) const;
	int32 FindRowUsingSequence(const FSoftObjectPath& Sequence, int32 IgnoreRow) const;

	void OnSequenceChosen(const FAssetData& AssetData, int32 RowIndex);
	void OnCameraChosen(TSharedPtr<FCameraOption> Option, ESelectInfo::Type SelectInfo, int32 RowIndex, int32 CameraIndex);
	FReply OnAddSequence();
	FReply OnRemoveRow(int32 RowIndex);
	FReply OnAddCamera(int32 RowIndex);
	FReply OnRemoveCamera(int32 RowIndex, int32 CameraIndex);
	FReply OnApply();

	void ShowMessage(const FText& Text, bool bError, bool bNotify);
	void MarkChanged();

	TArray<FRow> Rows;
	TArray<TSharedPtr<FCameraOption>> CameraOptions;
	TSharedPtr<SVerticalBox> RowsBox;
	TSharedPtr<SScrollBox> RowsScrollBox;
	FText MessageText;
	bool bMessageIsError = false;
	bool bChanged = false;
	bool bRebuildPending = false;
	/** Set by Add Sequence: after the rebuild, scroll down so the new row is in view. */
	bool bScrollToEndAfterRebuild = false;
};
