#pragma once

#include "CoreMinimal.h"
#include "Framework/Application/IInputProcessor.h"

/**
 * Maya-like "automatic center of interest" for the level editor viewports.
 *
 * When the user starts a camera move in a perspective level viewport (Alt + any mouse button,
 * the mouse wheel, or right mouse button for fly mode), the object under the mouse cursor is
 * traced and the viewport's look-at point is moved onto the view axis at that object's depth.
 * UE's "distance-scaled camera speed" then makes dolly / pan / fly speed proportional to the
 * distance to the subject, and Alt+LMB tumbles around a point at the subject's depth, without
 * pressing F and without changing the camera speed setting.
 *
 * The view itself is never moved here: only the look-at point, and only along the view axis,
 * so the picture does not jump. Toggle with the console variable claude.AutoPivot (1/0).
 */
class FClaudeAutoPivotInputProcessor : public IInputProcessor
{
public:
	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}
	virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override;
	virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication& SlateApp, const FPointerEvent& WheelEvent, const FPointerEvent* GestureEvent) override;
	virtual const TCHAR* GetDebugName() const override { return TEXT("ClaudeAutoPivot"); }

private:
	void UpdatePivotUnderCursor(const FVector2D& ScreenPos);
};
