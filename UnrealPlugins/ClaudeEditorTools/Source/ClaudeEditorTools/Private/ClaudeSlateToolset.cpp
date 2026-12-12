#include "ClaudeSlateToolset.h"

#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWindow.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Layout/WidgetPath.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Kismet/KismetSystemLibrary.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ClaudeSlateToolset)

namespace ClaudeSlatePrivate
{
	static TMap<FString, TWeakPtr<SWidget>> GHandles;
	static int32 GNextHandle = 1;

	static FString Register(const TSharedRef<SWidget>& Widget)
	{
		if (GHandles.Num() > 50000)
		{
			GHandles.Reset();
		}
		const FString Id = FString::Printf(TEXT("w%d"), GNextHandle++);
		GHandles.Add(Id, Widget);
		return Id;
	}

	static TSharedPtr<SWidget> Resolve(const FString& Id)
	{
		if (const TWeakPtr<SWidget>* Found = GHandles.Find(Id))
		{
			if (TSharedPtr<SWidget> Pinned = Found->Pin())
			{
				return Pinned;
			}
			UKismetSystemLibrary::RaiseScriptError(FString::Printf(TEXT("Widget %s no longer exists. Search again."), *Id));
			return nullptr;
		}
		UKismetSystemLibrary::RaiseScriptError(FString::Printf(TEXT("Unknown widget handle %s. Use FindWidgets first."), *Id));
		return nullptr;
	}

	static bool IsType(const TSharedRef<SWidget>& W, const TCHAR* TypeName)
	{
		return W->GetType() == FName(TypeName);
	}

	// Children as laid out. SInvalidationPanel returns no children from GetChildren() while it
	// caches, so use GetAllChildren(); but a widget switcher's GetAllChildren() includes hidden pages.
	static FChildren* Kids(const TSharedRef<SWidget>& W)
	{
		if (IsType(W, TEXT("SWidgetSwitcher")))
		{
			return W->GetChildren();
		}
		return W->GetAllChildren();
	}

	static FString OwnText(const TSharedRef<SWidget>& W)
	{
		if (IsType(W, TEXT("STextBlock")))
		{
			return StaticCastSharedRef<STextBlock>(W)->GetText().ToString();
		}
		if (IsType(W, TEXT("SEditableTextBox")))
		{
			return StaticCastSharedRef<SEditableTextBox>(W)->GetText().ToString();
		}
		if (IsType(W, TEXT("SEditableText")))
		{
			return StaticCastSharedRef<SEditableText>(W)->GetText().ToString();
		}
		if (IsType(W, TEXT("SMultiLineEditableTextBox")))
		{
			return StaticCastSharedRef<SMultiLineEditableTextBox>(W)->GetText().ToString();
		}
		return FString();
	}

	static bool IsVisibleWidget(const TSharedRef<SWidget>& W)
	{
		return W->GetVisibility().IsVisible();
	}

	static void CollectText(const TSharedRef<SWidget>& W, int32 DepthLeft, TArray<FString>& Out)
	{
		const FString T = OwnText(W);
		if (!T.IsEmpty())
		{
			Out.Add(T);
			return;
		}
		if (DepthLeft <= 0 || Out.Num() >= 6)
		{
			return;
		}
		if (FChildren* Children = Kids(W))
		{
			for (int32 i = 0; i < Children->Num() && Out.Num() < 6; ++i)
			{
				TSharedRef<SWidget> C = Children->GetChildAt(i);
				if (IsVisibleWidget(C))
				{
					CollectText(C, DepthLeft - 1, Out);
				}
			}
		}
	}

	static bool IsInteractiveType(const FString& Type)
	{
		return Type.Contains(TEXT("Button")) || Type.Contains(TEXT("CheckBox")) || Type.Contains(TEXT("TableRow"))
			|| Type.Contains(TEXT("ComboBox")) || Type.Contains(TEXT("MenuEntry")) || Type.Contains(TEXT("Hyperlink"))
			|| Type.Contains(TEXT("TreeItem")) || Type.Contains(TEXT("Tab"));
	}

	static FString Label(const TSharedRef<SWidget>& W)
	{
		FString T = OwnText(W);
		if (T.IsEmpty() && IsInteractiveType(W->GetTypeAsString()))
		{
			TArray<FString> Parts;
			CollectText(W, 8, Parts);
			T = FString::Join(Parts, TEXT(" | "));
		}
		T.ReplaceInline(TEXT("\r"), TEXT(" "));
		T.ReplaceInline(TEXT("\n"), TEXT(" "));
		return T.Left(160);
	}

	static FClaudeWidgetInfo MakeInfo(const TSharedRef<SWidget>& W, const FString& WindowTitle, int32 Depth)
	{
		FClaudeWidgetInfo Info;
		Info.Id = Register(W);
		Info.Type = W->GetTypeAsString();
		Info.Label = Label(W);
		Info.Tag = W->GetTag().ToString();
		Info.Window = WindowTitle;
		const FGeometry& G = W->GetTickSpaceGeometry();
		const FVector2D Pos = FVector2D(G.GetAbsolutePosition());
		const FVector2D Size = FVector2D(G.GetAbsoluteSize());
		Info.Rect = FVector4(Pos.X, Pos.Y, Size.X, Size.Y);
		Info.bEnabled = W->IsEnabled();
		Info.Depth = Depth;
		Info.NumChildren = Kids(W) ? Kids(W)->Num() : 0;
		return Info;
	}

	static void GatherWindows(TArray<TSharedRef<SWindow>>& Out)
	{
		TArray<TSharedRef<SWindow>> Stack = FSlateApplication::Get().GetTopLevelWindows();
		while (Stack.Num() > 0)
		{
			TSharedRef<SWindow> W = Stack.Pop();
			Out.Add(W);
			Stack.Append(W->GetChildWindows());
		}
	}

	static FString WindowTitle(const TSharedRef<SWindow>& W)
	{
		FString T = W->GetTitle().ToString();
		return T.IsEmpty() ? FString(TEXT("[menu]")) : T;
	}

	static bool Matches(const FString& Hay, const FString& Needle)
	{
		return Needle.IsEmpty() || Hay.Contains(Needle, ESearchCase::IgnoreCase);
	}

	static void Search(const TSharedRef<SWidget>& W, int32 Depth, const FString& WindowTitle, const FString& Text, const FString& TypeFilter, int32 MaxResults, TArray<FClaudeWidgetInfo>& Out)
	{
		if (Out.Num() >= MaxResults || !IsVisibleWidget(W))
		{
			return;
		}
		const FString Type = W->GetTypeAsString();
		if (Matches(Type, TypeFilter))
		{
			const FString L = Label(W);
			const FString Tag = W->GetTag().ToString();
			if (Text.IsEmpty() || Matches(L, Text) || Matches(Tag, Text) || Matches(Type, Text))
			{
				Out.Add(MakeInfo(W, WindowTitle, Depth));
			}
		}
		if (FChildren* Children = Kids(W))
		{
			for (int32 i = 0; i < Children->Num() && Out.Num() < MaxResults; ++i)
			{
				Search(Children->GetChildAt(i), Depth + 1, WindowTitle, Text, TypeFilter, MaxResults, Out);
			}
		}
	}

	static void ListChildren(const TSharedRef<SWidget>& W, int32 Depth, int32 MaxDepth, const FString& WindowTitle, int32 MaxResults, TArray<FClaudeWidgetInfo>& Out)
	{
		if (Depth > MaxDepth || Out.Num() >= MaxResults)
		{
			return;
		}
		if (FChildren* Children = Kids(W))
		{
			for (int32 i = 0; i < Children->Num() && Out.Num() < MaxResults; ++i)
			{
				TSharedRef<SWidget> C = Children->GetChildAt(i);
				if (!IsVisibleWidget(C))
				{
					continue;
				}
				Out.Add(MakeInfo(C, WindowTitle, Depth));
				ListChildren(C, Depth + 1, MaxDepth, WindowTitle, MaxResults, Out);
			}
		}
	}

	static TSharedPtr<SWidget> FindDescendant(const TSharedRef<SWidget>& W, TFunctionRef<bool(const TSharedRef<SWidget>&)> Pred, int32 MaxDepth)
	{
		TArray<TPair<TSharedRef<SWidget>, int32>> Queue;
		Queue.Emplace(W, 0);
		for (int32 Index = 0; Index < Queue.Num(); ++Index)
		{
			TSharedRef<SWidget> Cur = Queue[Index].Key;
			const int32 D = Queue[Index].Value;
			if (Pred(Cur))
			{
				return Cur;
			}
			if (D >= MaxDepth)
			{
				continue;
			}
			if (FChildren* Children = Kids(Cur))
			{
				for (int32 i = 0; i < Children->Num(); ++i)
				{
					Queue.Emplace(Children->GetChildAt(i), D + 1);
				}
			}
		}
		return nullptr;
	}

	static bool BuildPath(const TSharedRef<SWidget>& W, FWidgetPath& OutPath)
	{
		return FSlateApplication::Get().FindPathToWidget(W, OutPath, EVisibility::Visible);
	}

	static FString WindowOf(const TSharedRef<SWidget>& W)
	{
		FWidgetPath Path;
		if (BuildPath(W, Path) && Path.IsValid())
		{
			return WindowTitle(Path.GetWindow());
		}
		return FString();
	}
}

TArray<FString> UClaudeSlateToolset::ListWindows()
{
	using namespace ClaudeSlatePrivate;
	TArray<FString> Result;
	TArray<TSharedRef<SWindow>> Windows;
	GatherWindows(Windows);
	for (const TSharedRef<SWindow>& W : Windows)
	{
		if (W->IsVisible())
		{
			Result.Add(WindowTitle(W));
		}
	}
	return Result;
}

TArray<FClaudeWidgetInfo> UClaudeSlateToolset::FindWidgets(const FString& Text, const FString& TypeFilter, const FString& WindowFilter, int32 MaxResults)
{
	using namespace ClaudeSlatePrivate;
	TArray<FClaudeWidgetInfo> Result;
	const int32 Limit = MaxResults > 0 ? MaxResults : 50;
	TArray<TSharedRef<SWindow>> Windows;
	GatherWindows(Windows);
	for (const TSharedRef<SWindow>& W : Windows)
	{
		if (!W->IsVisible())
		{
			continue;
		}
		const FString Title = WindowTitle(W);
		if (!Matches(Title, WindowFilter))
		{
			continue;
		}
		Search(W, 0, Title, Text, TypeFilter, Limit, Result);
		if (Result.Num() >= Limit)
		{
			break;
		}
	}
	return Result;
}

TArray<FClaudeWidgetInfo> UClaudeSlateToolset::GetWidgetChildren(const FString& Id, int32 MaxDepth, int32 MaxResults)
{
	using namespace ClaudeSlatePrivate;
	TArray<FClaudeWidgetInfo> Result;
	TSharedPtr<SWidget> W = Resolve(Id);
	if (!W.IsValid())
	{
		return Result;
	}
	ListChildren(W.ToSharedRef(), 1, FMath::Max(1, MaxDepth), WindowOf(W.ToSharedRef()), MaxResults > 0 ? MaxResults : 200, Result);
	return Result;
}

FString UClaudeSlateToolset::ActivateWidget(const FString& Id)
{
	using namespace ClaudeSlatePrivate;
	TSharedPtr<SWidget> W = Resolve(Id);
	if (!W.IsValid())
	{
		return FString();
	}
	TSharedPtr<SWidget> Target = FindDescendant(W.ToSharedRef(), [](const TSharedRef<SWidget>& C)
	{
		return IsType(C, TEXT("SButton")) || IsType(C, TEXT("SCheckBox"));
	}, 12);
	if (!Target.IsValid())
	{
		UKismetSystemLibrary::RaiseScriptError(FString::Printf(TEXT("%s (%s) is not and does not contain an SButton or SCheckBox"), *Id, *W->GetTypeAsString()));
		return FString();
	}
	if (!Target->IsEnabled())
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("The button is disabled"));
		return FString();
	}
	if (IsType(Target.ToSharedRef(), TEXT("SCheckBox")))
	{
		StaticCastSharedPtr<SCheckBox>(Target)->ToggleCheckedState();
	}
	else
	{
		StaticCastSharedPtr<SButton>(Target)->SimulateClick();
	}
	return Target->GetTypeAsString();
}

FString UClaudeSlateToolset::SetWidgetText(const FString& Id, const FString& NewText, bool bCommit)
{
	using namespace ClaudeSlatePrivate;
	TSharedPtr<SWidget> W = Resolve(Id);
	if (!W.IsValid())
	{
		return FString();
	}
	TSharedPtr<SWidget> Box = FindDescendant(W.ToSharedRef(), [](const TSharedRef<SWidget>& C)
	{
		return IsType(C, TEXT("SEditableTextBox")) || IsType(C, TEXT("SMultiLineEditableTextBox")) || IsType(C, TEXT("SEditableText"));
	}, 12);
	if (!Box.IsValid())
	{
		UKismetSystemLibrary::RaiseScriptError(FString::Printf(TEXT("%s does not contain an editable text widget"), *Id));
		return FString();
	}
	const FText Value = FText::FromString(NewText);
	if (IsType(Box.ToSharedRef(), TEXT("SEditableTextBox")))
	{
		StaticCastSharedPtr<SEditableTextBox>(Box)->SetText(Value);
	}
	else if (IsType(Box.ToSharedRef(), TEXT("SMultiLineEditableTextBox")))
	{
		StaticCastSharedPtr<SMultiLineEditableTextBox>(Box)->SetText(Value);
	}
	else
	{
		StaticCastSharedPtr<SEditableText>(Box)->SetText(Value);
	}

	if (bCommit)
	{
		TSharedPtr<SWidget> Inner = FindDescendant(Box.ToSharedRef(), [](const TSharedRef<SWidget>& C)
		{
			return IsType(C, TEXT("SEditableText")) || IsType(C, TEXT("SMultiLineEditableText"));
		}, 12);
		TSharedRef<SWidget> KeyTarget = Inner.IsValid() ? Inner.ToSharedRef() : Box.ToSharedRef();
		const FKeyEvent Enter(EKeys::Enter, FModifierKeysState(), 0, false, 13, 13);
		KeyTarget->OnKeyDown(KeyTarget->GetTickSpaceGeometry(), Enter);
		KeyTarget->OnKeyUp(KeyTarget->GetTickSpaceGeometry(), Enter);
	}
	return OwnText(Box.ToSharedRef());
}

FString UClaudeSlateToolset::SendMouseClick(const FString& Id, const FString& Button, bool bDoubleClick)
{
	using namespace ClaudeSlatePrivate;
	TSharedPtr<SWidget> W = Resolve(Id);
	if (!W.IsValid())
	{
		return FString();
	}
	FKey Key = EKeys::LeftMouseButton;
	if (Button.Equals(TEXT("Right"), ESearchCase::IgnoreCase))
	{
		Key = EKeys::RightMouseButton;
	}
	else if (Button.Equals(TEXT("Middle"), ESearchCase::IgnoreCase))
	{
		Key = EKeys::MiddleMouseButton;
	}

	FWidgetPath Path;
	if (!BuildPath(W.ToSharedRef(), Path) || !Path.IsValid())
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("The widget is not on screen"));
		return FString();
	}
	const FArrangedWidget& Leaf = Path.Widgets.Last();
	const FVector2D Center = FVector2D(Leaf.Geometry.GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f)));
	const uint32 Pointer = FSlateApplication::CursorPointerIndex;
	TSet<FKey> Pressed;
	Pressed.Add(Key);
	const FPointerEvent Down(Pointer, Center, Center, Pressed, Key, 0.0f, FModifierKeysState());
	const FPointerEvent Up(Pointer, Center, Center, TSet<FKey>(), Key, 0.0f, FModifierKeysState());

	int32 Handler = INDEX_NONE;
	for (int32 i = Path.Widgets.Num() - 1; i >= 0; --i)
	{
		const FArrangedWidget& AW = Path.Widgets[i];
		const FReply Reply = bDoubleClick ? AW.Widget->OnMouseButtonDoubleClick(AW.Geometry, Down) : AW.Widget->OnMouseButtonDown(AW.Geometry, Down);
		if (Reply.IsEventHandled())
		{
			Handler = i;
			break;
		}
	}
	FString HandledBy = Handler != INDEX_NONE ? Path.Widgets[Handler].Widget->GetTypeAsString() : FString();
	const int32 UpStart = Handler != INDEX_NONE ? Handler : Path.Widgets.Num() - 1;
	for (int32 i = UpStart; i >= 0; --i)
	{
		const FArrangedWidget& AW = Path.Widgets[i];
		const FReply Reply = AW.Widget->OnMouseButtonUp(AW.Geometry, Up);
		if (Reply.IsEventHandled())
		{
			if (HandledBy.IsEmpty())
			{
				HandledBy = AW.Widget->GetTypeAsString();
			}
			break;
		}
	}
	return HandledBy;
}

FString UClaudeSlateToolset::SendKey(const FString& Id, const FString& KeyName, bool bCtrl, bool bShift, bool bAlt)
{
	using namespace ClaudeSlatePrivate;
	TSharedPtr<SWidget> W = Resolve(Id);
	if (!W.IsValid())
	{
		return FString();
	}
	const FKey Key(*KeyName);
	if (!Key.IsValid())
	{
		UKismetSystemLibrary::RaiseScriptError(FString::Printf(TEXT("Unknown key %s"), *KeyName));
		return FString();
	}
	FWidgetPath Path;
	if (!BuildPath(W.ToSharedRef(), Path) || !Path.IsValid())
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("The widget is not on screen"));
		return FString();
	}
	const FModifierKeysState Mods(bShift, false, bCtrl, false, bAlt, false, false, false, false);
	const FKeyEvent Event(Key, Mods, 0, false, 0, 0);
	for (int32 i = Path.Widgets.Num() - 1; i >= 0; --i)
	{
		const FArrangedWidget& AW = Path.Widgets[i];
		if (AW.Widget->OnKeyDown(AW.Geometry, Event).IsEventHandled())
		{
			AW.Widget->OnKeyUp(AW.Geometry, Event);
			return AW.Widget->GetTypeAsString();
		}
	}
	return FString();
}

void UClaudeSlateToolset::DismissMenus()
{
	FSlateApplication::Get().DismissAllMenus();
}
