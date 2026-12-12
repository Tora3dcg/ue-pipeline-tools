#include "ClaudeAutoPivot.h"

#include "Editor.h"
#include "LevelEditorViewport.h"
#include "Slate/SceneViewport.h"
#include "SceneView.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "HAL/IConsoleManager.h"
#include "Framework/Application/SlateApplication.h"

static TAutoConsoleVariable<int32> CVarClaudeAutoPivot(
	TEXT("claude.AutoPivot"),
	1,
	TEXT("1: camera moves in level viewports pick the subject under the cursor automatically (Maya-like center of interest). 0: off."),
	ECVF_Default);

// 2026-11-27 (user: "F で固定しなきゃいけねえだろ"): the center that F sets must stay.
// Before, every Alt+click, right click and wheel step moved the look-at to whatever was under the cursor, so a tumble
// that started over a far object swung around that object instead of the one framed with F.
// Now Alt+mouse (tumble / dolly / pan) and the wheel never touch the look-at: they always use the center from F
// (or from the last fly). Only the start of a right-mouse fly (right button without Alt) picks the object under the
// cursor, because flying moves the camera away from the old center anyway.
bool FClaudeAutoPivotInputProcessor::HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent)
{
	const bool bAlt = MouseEvent.IsAltDown();
	const bool bRight = MouseEvent.GetEffectingButton() == EKeys::RightMouseButton;
	if (bRight && !bAlt)
	{
		UpdatePivotUnderCursor(MouseEvent.GetScreenSpacePosition());
	}
	return false; // never consume: UE handles the camera move itself
}

bool FClaudeAutoPivotInputProcessor::HandleMouseWheelOrGestureEvent(FSlateApplication& SlateApp, const FPointerEvent& WheelEvent, const FPointerEvent* GestureEvent)
{
	return false; // keep the center from F (see above)
}

void FClaudeAutoPivotInputProcessor::UpdatePivotUnderCursor(const FVector2D& ScreenPos)
{
	if (CVarClaudeAutoPivot.GetValueOnGameThread() == 0 || !GEditor)
	{
		return;
	}

	for (FLevelEditorViewportClient* Client : GEditor->GetLevelViewportClients())
	{
		if (!Client || !Client->Viewport || !Client->IsPerspective())
		{
			continue;
		}
		FSceneViewport* SceneViewport = static_cast<FSceneViewport*>(Client->Viewport);
		const FGeometry& Geometry = SceneViewport->GetCachedGeometry();
		if (!Geometry.IsUnderLocation(ScreenPos))
		{
			continue;
		}

		const FVector2D LocalSize = Geometry.GetLocalSize();
		const FIntPoint PixelSize = SceneViewport->GetSizeXY();
		if (LocalSize.X <= 0 || LocalSize.Y <= 0 || PixelSize.X <= 0 || PixelSize.Y <= 0)
		{
			return;
		}
		const FVector2D Local = Geometry.AbsoluteToLocal(ScreenPos);
		const FVector2D Pixel(Local.X * PixelSize.X / LocalSize.X, Local.Y * PixelSize.Y / LocalSize.Y);

		UWorld* World = Client->GetWorld();
		if (!World)
		{
			return;
		}

		FSceneViewFamilyContext ViewFamily(FSceneViewFamily::ConstructionValues(
			Client->Viewport, Client->GetScene(), Client->EngineShowFlags).SetRealtimeUpdate(true));
		FSceneView* View = Client->CalcSceneView(&ViewFamily);
		if (!View)
		{
			return;
		}

		FVector RayOrigin, RayDir;
		View->DeprojectFVector2D(Pixel, RayOrigin, RayDir);

		FCollisionQueryParams Params(SCENE_QUERY_STAT(ClaudeAutoPivot), true);
		FHitResult Hit;
		const FVector RayEnd = RayOrigin + RayDir * 10000000.0;
		if (!World->LineTraceSingleByChannel(Hit, RayOrigin, RayEnd, ECC_Visibility, Params))
		{
			return; // nothing under the cursor (sky): keep the current look-at
		}

		// Put the look-at on the view axis at the subject's depth, so the view never jumps.
		const FVector ViewLocation = Client->GetViewLocation();
		const FVector Forward = Client->GetViewRotation().Vector();
		const double Depth = FVector::DotProduct(Hit.Location - ViewLocation, Forward);
		if (Depth > 1.0)
		{
			Client->GetViewTransform().SetLookAt(ViewLocation + Forward * Depth);
		}
		return;
	}
}
