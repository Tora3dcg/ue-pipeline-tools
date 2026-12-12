#pragma once

#include "CoreMinimal.h"
#include "ToolsetRegistry/ToolsetDefinition.h"

#include "ClaudeSequencerToolset.generated.h"

class ULevelSequence;

/// Sequencer operations missing from the stock toolsets, done through the open Sequencer editor
/// (no mouse or keyboard input).
UCLASS(BlueprintType, Hidden)
class UClaudeSequencerToolset : public UToolsetDefinition
{
	GENERATED_BODY()

public:
	/**
	 * Adds an object (actor or component, e.g. a NiagaraComponent) to the sequence that is open in
	 * Sequencer, creating its binding the same way the editor's "+ Track" menu does. Components get a
	 * child binding under their actor's binding.
	 * @param Sequence The level sequence; it must be open in Sequencer.
	 * @param Object The actor or component in the current level.
	 * @return The binding GUID string.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Sequencer")
	static FString AddObjectBinding(ULevelSequence* Sequence, UObject* Object);

	/**
	 * Steps the open sequence frame by frame (display rate frames), evaluates it, lets Niagara
	 * components that run in Desired Age mode seek to that time, renders a level viewport and writes
	 * Prefix_fNNNN.png for each frame. Uses no input.
	 * @param Sequence The level sequence; it must be open in Sequencer.
	 * @param ViewportIndex Level viewport to render (lock it to the camera first).
	 * @param StartFrame First frame (display rate).
	 * @param EndFrame Last frame (display rate).
	 * @param bGameView Hide editor icons and gizmos while capturing.
	 * @param OutDir Absolute output directory.
	 * @param Prefix File name prefix.
	 * @return Number of images written.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Sequencer")
	static int32 CaptureSequenceFrames(ULevelSequence* Sequence, int32 ViewportIndex, int32 StartFrame, int32 EndFrame, bool bGameView, const FString& OutDir, const FString& Prefix);

	/**
	 * Brings the editor world up to date right now, without waiting for the editor to tick and
	 * without any input: re-evaluates the open sequence (Control Rig keys), updates every skeletal
	 * mesh's pose and the components attached to it, evaluates all transform constraints, repeats
	 * once so constraints that depend on rig controls settle, and flushes rendering.
	 * Also redraws every level viewport (camera-locked ones follow their camera). Call it after every change and before reading bone positions or capturing images.
	 * @param Sequence The level sequence open in Sequencer (may be null: then only meshes and constraints update).
	 * @return A short report of what was updated.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Sequencer")
	static FString RefreshScene(ULevelSequence* Sequence);

	/**
	 * Creates a transform constraint in the open sequence the same way the editor's Constraints
	 * panel does: the parent is a Control Rig control on a bound actor, the child is an actor.
	 * The constraint gets proper Sequencer bindings and an active-key channel.
	 * @param Sequence The level sequence; it must be open in Sequencer.
	 * @param ParentActor The actor whose Control Rig track holds the control (e.g. the skeletal mesh actor).
	 * @param ControlName The control name, e.g. "hand_r_ik_ctrl".
	 * @param ChildActor The actor to constrain (e.g. a staff).
	 * @param ConstraintType "Parent", "Translation", "Rotation", "Scale" or "LookAt".
	 * @param bMaintainOffset Keep the child's current world transform as the offset.
	 * @return The constraint's name, or an empty string on failure.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Sequencer")
	static FString AddControlConstraint(ULevelSequence* Sequence, AActor* ParentActor, const FString& ControlName, AActor* ChildActor, const FString& ConstraintType, bool bMaintainOffset);
};
