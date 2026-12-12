#include "CutSequenceAutoOpenTable.h"

#include "Camera/CameraActor.h"
#include "LevelSequence.h"

const FCutSequenceCameraEntry* UCutSequenceAutoOpenTable::FindEntryForCamera(const FSoftObjectPath& CameraPath) const
{
	if (CameraPath.IsNull())
	{
		return nullptr;
	}
	for (const FCutSequenceCameraEntry& Entry : Entries)
	{
		for (const TSoftObjectPtr<ACameraActor>& Camera : Entry.Cameras)
		{
			if (Camera.ToSoftObjectPath() == CameraPath)
			{
				return &Entry;
			}
		}
	}
	return nullptr;
}

bool UCutSequenceAutoOpenTable::SaveToProjectConfig()
{
	return TryUpdateDefaultConfigFile();
}
