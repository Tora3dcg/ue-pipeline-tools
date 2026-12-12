#pragma once

#include "CoreMinimal.h"
#include "ToolsetRegistry/ToolsetDefinition.h"

#include "ClaudeEditorToolset.generated.h"

/// General editor operations done through the editor API instead of keyboard shortcuts
/// or menus, so the user's mouse, keyboard and window focus are never touched.
UCLASS(BlueprintType, Hidden)
class UClaudeEditorToolset : public UToolsetDefinition
{
	GENERATED_BODY()

public:
	/**
	 * Returns the editor undo history, newest last. Entries that are already undone
	 * (redo-able) are prefixed with "[undone] ".
	 * @param MaxEntries Maximum number of most recent entries to return.
	 * @return Transaction titles.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Read"), Category = "Editor")
	static TArray<FString> GetUndoHistory(int32 MaxEntries);

	/**
	 * Undoes the most recent editor transactions, like Ctrl+Z but without any key input.
	 * @param Count How many transactions to undo.
	 * @return Titles of the transactions that were undone, in order.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Editor")
	static TArray<FString> Undo(int32 Count);

	/**
	 * Redoes previously undone editor transactions, like Ctrl+Y but without any key input.
	 * @param Count How many transactions to redo.
	 * @return Number of transactions redone.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Editor")
	static int32 Redo(int32 Count);

	/**
	 * Lists packages that have unsaved changes (levels and content assets).
	 * @return Package names, levels first.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Read"), Category = "Editor")
	static TArray<FString> GetDirtyPackages();

	/**
	 * Throws away all unsaved changes of the currently open level and reloads it from disk.
	 * No save dialog is shown and nothing is saved. Content assets such as Niagara Systems are not touched.
	 * @return The package name of the reloaded level.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Editor")
	static FString ReloadCurrentLevelDiscardingChanges();

	/**
	 * Runs an editor console command (the same as typing it into the Cmd box) without touching
	 * the Cmd box, the keyboard or window focus. Example: "LiveCoding.Compile", "stat fps".
	 * @param Command The console command line.
	 * @return Text the command wrote to its output device.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Execute"), Category = "Editor")
	static FString ExecuteConsoleCommand(const FString& Command);

	/**
	 * Opens Epic's UV Editor (the same as right-clicking the asset and choosing "UV Editor")
	 * for the given static or skeletal mesh assets, without any mouse input.
	 * @param AssetPaths Package or object paths, e.g. "/Game/Meshes/SK_Hero".
	 * @return A short report: which assets were loaded and whether the UV Editor accepted them.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Editor")
	static FString OpenUVEditor(const TArray<FString>& AssetPaths);

	/**
	 * Exports any object (asset, actor, component, material expression...) as T3D text, the same
	 * text the editor puts on the clipboard when you copy it. Shows every property, including ones
	 * Python cannot read (e.g. which declaration a Named Reroute usage points to). Read only.
	 * @param ObjectPath Full object path, e.g. "/Game/M_Foo.M_Foo:MaterialExpressionAdd_0".
	 * @return The exported text.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Read"), Category = "Editor")
	static FString ExportObjectAsText(const FString& ObjectPath);

	/**
	 * Adds a socket to a skeletal mesh (the same as "Add Socket" in the skeleton tree), or updates it
	 * if a socket with that name already exists. Bones, skin weights and animations are not touched.
	 * The asset is marked dirty but not saved.
	 * @param MeshPath Skeletal mesh asset path, e.g. "/Game/Chars/SK_Hero".
	 * @param SocketName Name of the socket.
	 * @param BoneName Bone the socket is attached to.
	 * @param RelativeLocation Offset from the bone, in the bone's space.
	 * @param RelativeRotation Rotation relative to the bone.
	 * @return A short report with the socket's settings after the change.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Editor")
	static FString AddSkeletalMeshSocket(const FString& MeshPath, const FString& SocketName, const FString& BoneName, FVector RelativeLocation, FRotator RelativeRotation);
};
