// Cut Sequence Auto Open: the table of which cameras open which level sequence.
// Edited in the window Tools > Cut Sequence Auto Open and saved in the project's Config/DefaultEditor.ini,
// so everyone working on the project shares it. Cameras are stored as references to the actors in the level
// (not by their names), so renaming a camera keeps it in the table.
#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "UObject/SoftObjectPtr.h"
#include "CutSequenceAutoOpenTable.generated.h"

class ACameraActor;
class ULevelSequence;

/** One row of the table: a level sequence and the cameras that open it. */
USTRUCT()
struct CUTSEQUENCEAUTOOPEN_API FCutSequenceCameraEntry
{
	GENERATED_BODY()

	UPROPERTY()
	TSoftObjectPtr<ULevelSequence> Sequence;

	UPROPERTY()
	TArray<TSoftObjectPtr<ACameraActor>> Cameras;
};

UCLASS(config = Editor, defaultconfig)
class CUTSEQUENCEAUTOOPEN_API UCutSequenceAutoOpenTable : public UObject
{
	GENERATED_BODY()

public:
	/** One entry per sequence. A camera appears in at most one entry. */
	UPROPERTY(config)
	TArray<FCutSequenceCameraEntry> Entries;

	/** The entry that holds this camera, or null. */
	const FCutSequenceCameraEntry* FindEntryForCamera(const FSoftObjectPath& CameraPath) const;

	/** Writes the table to the project's Config/DefaultEditor.ini. */
	bool SaveToProjectConfig();
};
