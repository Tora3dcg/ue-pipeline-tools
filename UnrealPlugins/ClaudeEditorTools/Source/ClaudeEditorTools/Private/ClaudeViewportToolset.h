#pragma once

#include "CoreMinimal.h"
#include "ToolsetRegistry/ToolsetDefinition.h"

#include "ClaudeViewportToolset.generated.h"

/// State of one level editor viewport.
USTRUCT(BlueprintType)
struct FClaudeViewportInfo
{
	GENERATED_BODY()

	/// Index to pass to the other viewport tools.
	UPROPERTY(BlueprintReadWrite, Category = "Viewport")
	int32 Index = 0;

	/// Absolute screen rectangle of the viewport widget: X, Y, Width, Height. Use it to tell left/right/top/bottom apart.
	UPROPERTY(BlueprintReadWrite, Category = "Viewport")
	FVector4 Rect = FVector4(0, 0, 0, 0);

	/// Perspective, Top, Front, ...
	UPROPERTY(BlueprintReadWrite, Category = "Viewport")
	FString ViewportType;

	/// Label of the actor the user locked (piloted / looked through) in this viewport. Empty if none.
	UPROPERTY(BlueprintReadWrite, Category = "Viewport")
	FString LockedActor;

	/// Label of the actor Sequencer's Camera Cuts currently drives this viewport with. Empty if none.
	UPROPERTY(BlueprintReadWrite, Category = "Viewport")
	FString CinematicActor;

	/// Whether the view looks through the locked camera (as opposed to only following it).
	UPROPERTY(BlueprintReadWrite, Category = "Viewport")
	bool bLockedCameraView = false;

	/// Whether Sequencer is allowed to take this viewport over with Camera Cuts.
	UPROPERTY(BlueprintReadWrite, Category = "Viewport")
	bool bAllowsCinematicControl = false;

	/// Whether the viewport renders every frame (after any realtime overrides).
	UPROPERTY(BlueprintReadWrite, Category = "Viewport")
	bool bRealtime = false;

	/// Non-empty when some editor system overrides the realtime setting (its message).
	UPROPERTY(BlueprintReadWrite, Category = "Viewport")
	FString RealtimeOverride;

	/// Current view location (for a locked viewport: the camera's).
	UPROPERTY(BlueprintReadWrite, Category = "Viewport")
	FVector ViewLocation = FVector::ZeroVector;

	/// Current view rotation.
	UPROPERTY(BlueprintReadWrite, Category = "Viewport")
	FRotator ViewRotation = FRotator::ZeroRotator;

	/// Horizontal field of view of the free view in degrees.
	UPROPERTY(BlueprintReadWrite, Category = "Viewport")
	float ViewFOV = 90.f;

	/// Render target size in pixels (X = width, Y = height).
	UPROPERTY(BlueprintReadWrite, Category = "Viewport")
	FVector2D PixelSize = FVector2D::ZeroVector;
};

/// Level editor viewport setup without mouse input: which camera each viewport looks through, and realtime.
/// Camera actors themselves are never modified: only which actor the viewport is locked to.
UCLASS(BlueprintType, Hidden)
class UClaudeViewportToolset : public UToolsetDefinition
{
	GENERATED_BODY()

public:
	/**
	 * Lists the level editor viewports with their camera lock state.
	 * @return One entry per viewport of the main level editor.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Read"), Category = "Viewport")
	static TArray<FClaudeViewportInfo> GetLevelViewports();

	/**
	 * Makes a viewport look through an actor (camera), like choosing the camera from the viewport's
	 * camera menu. An empty ActorLabel removes the lock so the viewport becomes a free Perspective view.
	 * The camera actor itself is not changed.
	 * @param Index Viewport index from GetLevelViewports.
	 * @param ActorLabel Outliner label of the camera actor, e.g. "CAM_Cut06_Alt". Empty to unlock.
	 * @return The state of the viewport afterwards.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Viewport")
	static FClaudeViewportInfo SetViewportCamera(int32 Index, const FString& ActorLabel);

	/**
	 * Turns realtime rendering of a viewport on or off. The user setting is changed, and an override
	 * named "Claude" is pushed on top so that other systems' overrides (e.g. background throttling)
	 * cannot keep it off. Passing false removes the "Claude" override again.
	 * @param Index Viewport index from GetLevelViewports.
	 * @param bRealtime True to render every frame.
	 * @return The state of the viewport afterwards.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Viewport")
	static FClaudeViewportInfo SetViewportRealtime(int32 Index, bool bRealtime);

	/**
	 * Shows or hides the transform gizmo (move/rotate/scale widget) of every level viewport, and
	 * leaves game view. Use it when the gizmo no longer appears on selected actors or rig controls.
	 * @param bShow True to show the gizmo.
	 * @return How many viewports were changed.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Viewport")
	static int32 SetTransformGizmoVisible(bool bShow);

	/**
	 * Moves the free (unlocked) view of a viewport. Has no effect on cameras; a viewport locked to a
	 * camera is unlocked first only if bUnlock is true.
	 * @param Index Viewport index from GetLevelViewports.
	 * @param Location New view location.
	 * @param Rotation New view rotation.
	 * @param FOV New horizontal field of view in degrees (0 keeps the current one).
	 * @param bUnlock Unlock the viewport from its camera first if it is locked.
	 * @return The state of the viewport afterwards.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Viewport")
	static FClaudeViewportInfo SetViewportView(int32 Index, FVector Location, FRotator Rotation, float FOV, bool bUnlock);

	/**
	 * Redraws a level viewport right now (updating the view from its locked camera first) and writes
	 * the result to an image file. Reads the viewport's own render target: no desktop screenshot, no input.
	 * Call ClaudeSequencerToolset.RefreshScene first if the scene was just changed.
	 * @param Index Viewport index from GetLevelViewports.
	 * @param FilePath Absolute output path ending in .png or .jpg.
	 * @param bGameView Hide editor icons, gizmos and the grid while drawing.
	 * @param bCropToCamera When locked to a camera that constrains its aspect ratio, cut off the bars and keep only the camera frame.
	 * @return "WIDTHxHEIGHT" of the written image.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Viewport")
	static FString CaptureViewportToFile(int32 Index, const FString& FilePath, bool bGameView, bool bCropToCamera);

	/**
	 * Captures a Niagara component frame by frame through a viewport, in one call:
	 * restarts the component, then for each frame advances the simulation by 1/Fps
	 * (in SubSteps steps), renders the viewport immediately and writes Prefix_fNNNN.png.
	 * The component is left paused at the last frame. Uses no input.
	 * @param Component The Niagara component to capture.
	 * @param Index Viewport index from GetLevelViewports (lock it to the camera first).
	 * @param StartFrame First frame number to write (frames before it are simulated but not written).
	 * @param EndFrame Last frame number to write.
	 * @param Fps Frames per second, e.g. 24.
	 * @param SubSteps Simulation steps per frame, e.g. 3.
	 * @param bGameView Hide editor icons and gizmos while capturing.
	 * @param OutDir Absolute output directory.
	 * @param Prefix File name prefix.
	 * @return Number of images written.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Viewport")
	static int32 CaptureNiagaraFrames(class UNiagaraComponent* Component, int32 Index, int32 StartFrame, int32 EndFrame, float Fps, int32 SubSteps, bool bGameView, const FString& OutDir, const FString& Prefix);
};
