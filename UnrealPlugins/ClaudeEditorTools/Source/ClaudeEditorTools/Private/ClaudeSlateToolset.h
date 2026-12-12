#pragma once

#include "CoreMinimal.h"
#include "ToolsetRegistry/ToolsetDefinition.h"

#include "ClaudeSlateToolset.generated.h"

/// One Slate widget found by FindWidgets / GetWidgetChildren.
USTRUCT(BlueprintType)
struct FClaudeWidgetInfo
{
	GENERATED_BODY()

	/// Handle to pass to the action tools. Valid until the next FindWidgets/GetWidgetChildren call replaces it or the widget is destroyed.
	UPROPERTY(BlueprintReadWrite, Category = "Slate")
	FString Id;

	/// Slate type, e.g. SButton, STextBlock, SEditableTextBox, SCheckBox, STableRow<...>.
	UPROPERTY(BlueprintReadWrite, Category = "Slate")
	FString Type;

	/// Visible text of the widget, or of its text children (shortened).
	UPROPERTY(BlueprintReadWrite, Category = "Slate")
	FString Label;

	/// Widget tag, if any.
	UPROPERTY(BlueprintReadWrite, Category = "Slate")
	FString Tag;

	/// Title of the window that contains the widget.
	UPROPERTY(BlueprintReadWrite, Category = "Slate")
	FString Window;

	/// Absolute screen rectangle from the last paint: X, Y, Width, Height.
	UPROPERTY(BlueprintReadWrite, Category = "Slate")
	FVector4 Rect = FVector4(0, 0, 0, 0);

	/// Whether the widget is enabled.
	UPROPERTY(BlueprintReadWrite, Category = "Slate")
	bool bEnabled = true;

	/// Depth below the window root.
	UPROPERTY(BlueprintReadWrite, Category = "Slate")
	int32 Depth = 0;

	/// Number of direct children.
	UPROPERTY(BlueprintReadWrite, Category = "Slate")
	int32 NumChildren = 0;
};

/// Operates editor UI widgets from inside the editor, without OS mouse or keyboard input.
/// Buttons are pressed with SButton::SimulateClick, check boxes are toggled directly, text is set
/// directly, and mouse/key events are delivered straight to the target widget (and its parents),
/// never through the OS cursor, the Slate cursor position, or the focused window.
UCLASS(BlueprintType, Hidden)
class UClaudeSlateToolset : public UToolsetDefinition
{
	GENERATED_BODY()

public:
	/**
	 * Lists the open editor windows (top level and child windows such as menus and dialogs).
	 * @return Window titles in Z order, with "[menu]" for untitled popup windows.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Read"), Category = "Slate")
	static TArray<FString> ListWindows();

	/**
	 * Searches visible widgets.
	 * @param Text Case-insensitive substring to match against the label, type or tag. Empty matches all.
	 * @param TypeFilter Case-insensitive substring of the Slate type, e.g. "SButton". Empty matches all.
	 * @param WindowFilter Case-insensitive substring of the window title. Empty searches all windows.
	 * @param MaxResults Maximum number of results.
	 * @return Matching widgets with handles for the action tools.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Read"), Category = "Slate")
	static TArray<FClaudeWidgetInfo> FindWidgets(const FString& Text, const FString& TypeFilter, const FString& WindowFilter, int32 MaxResults);

	/**
	 * Lists the visible descendants of a widget down to a given depth.
	 * @param Id Handle from FindWidgets or an earlier GetWidgetChildren call.
	 * @param MaxDepth How many levels below the widget to list.
	 * @param MaxResults Maximum number of results.
	 * @return Descendant widgets with handles.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Read"), Category = "Slate")
	static TArray<FClaudeWidgetInfo> GetWidgetChildren(const FString& Id, int32 MaxDepth, int32 MaxResults);

	/**
	 * Presses a button or toggles a check box without any input: SButton::SimulateClick or
	 * SCheckBox::ToggleCheckedState. Menu entries are buttons too.
	 * @param Id Handle of an SButton, SCheckBox, or a widget that contains exactly one of them.
	 * @return The type of the widget that was activated.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Execute"), Category = "Slate")
	static FString ActivateWidget(const FString& Id);

	/**
	 * Sets the text of an SEditableTextBox / SEditableText / SMultiLineEditableTextBox directly.
	 * @param Id Handle of the text widget (or a widget containing exactly one).
	 * @param NewText The text to set.
	 * @param bCommit When true, delivers an Enter key event straight to the text widget afterwards so it commits.
	 * @return The text read back from the widget.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Execute"), Category = "Slate")
	static FString SetWidgetText(const FString& Id, const FString& NewText, bool bCommit);

	/**
	 * Delivers a synthetic mouse click straight to a widget (bubbling to its parents like Slate does),
	 * at the widget's center. The OS cursor and the Slate cursor are not moved. Use "Right" to open
	 * context menus, then FindWidgets + ActivateWidget on the menu entry.
	 * @param Id Handle of the widget to click.
	 * @param Button "Left", "Right" or "Middle".
	 * @param bDoubleClick Sends a double click instead.
	 * @return Type of the widget that handled the click, or empty if nothing handled it.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Execute"), Category = "Slate")
	static FString SendMouseClick(const FString& Id, const FString& Button, bool bDoubleClick);

	/**
	 * Delivers a synthetic key press straight to a widget (bubbling to its parents), never to the
	 * focused window. Use for keys a widget handles itself, e.g. Delete on a selected list row.
	 * @param Id Handle of the widget.
	 * @param KeyName Slate key name, e.g. "Enter", "Escape", "Delete", "F2", "A".
	 * @param bCtrl Hold Ctrl.
	 * @param bShift Hold Shift.
	 * @param bAlt Hold Alt.
	 * @return Type of the widget that handled the key, or empty if nothing handled it.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Execute"), Category = "Slate")
	static FString SendKey(const FString& Id, const FString& KeyName, bool bCtrl, bool bShift, bool bAlt);

	/**
	 * Closes all open popup menus (context menus, dropdowns) without any input.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Execute"), Category = "Slate")
	static void DismissMenus();
};
