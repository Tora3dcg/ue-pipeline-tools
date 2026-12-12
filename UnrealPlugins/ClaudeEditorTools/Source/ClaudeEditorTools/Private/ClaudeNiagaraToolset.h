#pragma once

#include "CoreMinimal.h"
#include "ToolsetRegistry/ToolsetDefinition.h"

#include "ClaudeNiagaraToolset.generated.h"

class UNiagaraSystem;

/// Parent (inheritance) information of one emitter inside a Niagara System.
USTRUCT(BlueprintType)
struct FClaudeEmitterParentInfo
{
	GENERATED_BODY()

	/// Emitter name as shown in the System Overview.
	UPROPERTY(BlueprintReadWrite, Category = "Niagara")
	FString EmitterName;

	/// Object path of the parent emitter. Empty when the emitter has no parent.
	UPROPERTY(BlueprintReadWrite, Category = "Niagara")
	FString ParentPath;

	/// True when the parent is a private object inside another asset package.
	/// Such a parent blocks saving with "Illegal reference to private object".
	UPROPERTY(BlueprintReadWrite, Category = "Niagara")
	bool bParentIsPrivateInOtherPackage = false;
};

/// One event handler stage of an emitter (the "Event Handler" group in the emitter stack).
USTRUCT(BlueprintType)
struct FClaudeEventHandlerInfo
{
	GENERATED_BODY()

	/// Emitter that owns the event handler (the receiver).
	UPROPERTY(BlueprintReadWrite, Category = "Niagara")
	FString EmitterName;

	/// Emitter that sends the events, resolved from SourceEmitterID. Empty when not found.
	UPROPERTY(BlueprintReadWrite, Category = "Niagara")
	FString SourceEmitterName;

	/// Raw SourceEmitterID as stored in the asset.
	UPROPERTY(BlueprintReadWrite, Category = "Niagara")
	FString SourceEmitterId;

	/// Event name, e.g. LocationEvent.
	UPROPERTY(BlueprintReadWrite, Category = "Niagara")
	FString SourceEventName;

	/// EveryParticle / SpawnedParticles / SingleParticle.
	UPROPERTY(BlueprintReadWrite, Category = "Niagara")
	FString ExecutionMode;

	UPROPERTY(BlueprintReadWrite, Category = "Niagara")
	int32 SpawnNumber = 0;

	UPROPERTY(BlueprintReadWrite, Category = "Niagara")
	int32 MaxEventsPerFrame = 0;

	UPROPERTY(BlueprintReadWrite, Category = "Niagara")
	bool bRandomSpawnNumber = false;

	UPROPERTY(BlueprintReadWrite, Category = "Niagara")
	int32 MinSpawnNumber = 0;

	UPROPERTY(BlueprintReadWrite, Category = "Niagara")
	bool bUpdateAttributeInitialValues = false;

	/// Modules of the event script in graph order, each as "Name [script] {input=value, ...}".
	UPROPERTY(BlueprintReadWrite, Category = "Niagara")
	TArray<FString> Modules;
};

/// Niagara editor operations that otherwise exist only as right-click menu items.
/// Everything runs through the editor API: no mouse, keyboard or window focus is used.
UCLASS(BlueprintType, Hidden)
class UClaudeNiagaraToolset : public UToolsetDefinition
{
	GENERATED_BODY()

public:
	/**
	 * Lists every emitter in a Niagara System with its parent (inheritance) emitter.
	 * @param System The Niagara System to inspect.
	 * @return One entry per emitter handle, in System order.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Read"), Category = "Niagara")
	static TArray<FClaudeEmitterParentInfo> GetEmitterParents(UNiagaraSystem* System);

	/**
	 * Removes the parent emitter (inheritance link) from emitters in a Niagara System.
	 * Same as the right-click menu item "Remove Parent Emitter", done without any UI input.
	 * Undoable as one transaction. The System is marked dirty and recompiled; it is not saved.
	 * @param System The Niagara System to edit.
	 * @param EmitterNames Emitters to process. Empty means every emitter that has a parent.
	 * @param bOnlyPrivateParents When true, only removes parents that would block saving.
	 * @return Names of the emitters whose parent was removed.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Niagara")
	static TArray<FString> RemoveParentEmitters(UNiagaraSystem* System, const TArray<FString>& EmitterNames, bool bOnlyPrivateParents);

	/**
	 * Restarts a placed Niagara component and simulates it to an exact age, then pauses it there,
	 * so the same moment can be captured frame by frame (e.g. Age = frame / 24).
	 * Runs synchronously; render the viewport on the next editor tick before capturing.
	 * @param Component The Niagara component in the level.
	 * @param Age Seconds since activation to simulate to.
	 * @param StepSeconds Simulation step used while seeking, e.g. 1/60.
	 * @return The age that was requested.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Niagara")
	static float SeekComponentToAge(class UNiagaraComponent* Component, float Age, float StepSeconds);

	/**
	 * Lists the event handlers of every emitter in a Niagara System: which emitter sends the event,
	 * the event name, execution mode, spawn number, and the modules (with overridden inputs) of the
	 * event script. Read only.
	 * @param System The Niagara System to inspect.
	 * @return One entry per event handler.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Read"), Category = "Niagara")
	static TArray<FClaudeEventHandlerInfo> GetEventHandlers(UNiagaraSystem* System);

	/**
	 * Reads live particle attribute values of one CPU emitter of a placed Niagara component
	 * (e.g. after SeekComponentToAge). Read only.
	 * @param Component The Niagara component in the level.
	 * @param EmitterName Emitter name as shown in the System Overview. Empty lists every emitter with its particle count and attribute names.
	 * @param AttributeNames Attribute names without the "Particles." prefix, e.g. Age, Lifetime, NormalizedAge, Position, RibbonID. Empty returns only the count and the available attribute names.
	 * @param MaxParticles Maximum number of particles to return (rows).
	 * @return First line is a header (emitter, sim target, particle count, available attributes); then one line per particle: "index: Name=value; Name=(x,y,z) ...".
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Read"), Category = "Niagara")
	static TArray<FString> DumpParticleAttributes(class UNiagaraComponent* Component, const FString& EmitterName, const TArray<FString>& AttributeNames, int32 MaxParticles);

	/**
	 * Lists every input pin of a material expression with its source expression, the source
	 * output index and the source output name (e.g. which channel R/G/B/A of a vector parameter is wired).
	 * Works for function calls (one entry per function input). Read only.
	 * @param Expression The material expression object path.
	 * @return One line per input: "InputName <- SourceExpression [OutputIndex:OutputName] (ParameterName if any)".
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Read"), Category = "Material")
	static TArray<FString> GetMaterialExpressionInputsDetailed(class UMaterialExpression* Expression);

	/**
	 * Lists the nodes and comment boxes of a Niagara System's System Overview graph. Read only.
	 * @param System The Niagara System to inspect.
	 * @return One line per node: "NODE|<emitter name or System>|<X>|<Y>|<Width>|<Height>" and one per comment:
	 *         "COMMENT|<object name>|<text>|<X>|<Y>|<Width>|<Height>". Width/Height of emitter nodes are 0 when unknown.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Read"), Category = "Niagara")
	static TArray<FString> GetSystemOverviewLayout(UNiagaraSystem* System);

	/**
	 * Moves one node of the System Overview graph (the same as dragging it), without any UI input.
	 * Undoable. Marks the System dirty; does not save.
	 * @param System The Niagara System to edit.
	 * @param EmitterName Emitter name as shown in the System Overview, or "System" for the system node.
	 * @param X New node position X (graph units).
	 * @param Y New node position Y (graph units).
	 * @return True when the node was found and moved.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Niagara")
	static bool SetSystemOverviewNodePosition(UNiagaraSystem* System, const FString& EmitterName, int32 X, int32 Y);

	/**
	 * Adds a comment box to the System Overview graph. Undoable. Marks the System dirty; does not save.
	 * @param System The Niagara System to edit.
	 * @param Text Comment title.
	 * @param X Left (graph units).
	 * @param Y Top (graph units).
	 * @param Width Box width.
	 * @param Height Box height.
	 * @param Color Comment color.
	 * @return Object name of the new comment node.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Niagara")
	static FString AddSystemOverviewComment(UNiagaraSystem* System, const FString& Text, int32 X, int32 Y, int32 Width, int32 Height, FLinearColor Color);

	/**
	 * Removes comment boxes from the System Overview graph. Emitter nodes are never removed.
	 * Undoable. Marks the System dirty; does not save.
	 * @param System The Niagara System to edit.
	 * @param CommentNames Object names from GetSystemOverviewLayout. Empty removes every comment box.
	 * @return Number of comment boxes removed.
	 */
	UFUNCTION(meta = (AICallable, AIAccessMode = "Write"), Category = "Niagara")
	static int32 RemoveSystemOverviewComments(UNiagaraSystem* System, const TArray<FString>& CommentNames);
};
