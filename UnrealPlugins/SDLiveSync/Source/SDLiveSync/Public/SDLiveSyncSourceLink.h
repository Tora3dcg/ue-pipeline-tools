// SD Live Sync: a small asset placed next to the textures of one Designer graph.
// Double-clicking it in the Content Browser opens that graph's .sbs in Substance 3D Designer.
// It is editor-only: it is never cooked or packaged.
#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "SDLiveSyncSourceLink.generated.h"

UCLASS(meta = (DisplayName = "Substance Designer (.sbs)"))
class SDLIVESYNC_API USDLiveSyncSourceLink : public UObject
{
	GENERATED_BODY()

public:
	/** The .sbs file of the graph (absolute path). */
	UPROPERTY(VisibleAnywhere, AssetRegistrySearchable, Category = "Substance Designer")
	FString SbsFile;

	/** The graph inside the .sbs. */
	UPROPERTY(VisibleAnywhere, AssetRegistrySearchable, Category = "Substance Designer")
	FString Graph;

	/** The graph's ID written by UE Live Sync (uels_id). Used to find this link again, wherever it is moved. */
	UPROPERTY(VisibleAnywhere, AssetRegistrySearchable, Category = "Substance Designer")
	FString GraphId;

	virtual bool IsEditorOnly() const override { return true; }
};
