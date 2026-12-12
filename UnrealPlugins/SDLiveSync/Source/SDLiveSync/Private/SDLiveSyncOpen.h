// SD Live Sync: open a .sbs graph in Substance 3D Designer (used by the .sbs link asset).
#pragma once

#include "CoreMinimal.h"

/**
 * Opens Graph of SbsFile in Substance 3D Designer.
 * If Designer is running, UE brings Designer's window to the front and writes a request file (_open_in_designer.json)
 * to the inbox; the UE Live Sync plugin of Designer opens the graph. If the request is not taken within 4 seconds,
 * the .sbs is handed to Designer through its default application instead. If Designer is not running, the .sbs is
 * started with its default application (Designer), and the same request makes it open the graph once it is up.
 */
void SDLiveSyncOpenInDesigner(const FString& SbsFile, const FString& Graph);

/** Message in the Output Log and, if enabled, at the bottom right of the editor. */
void SDLiveSyncNotify(const FString& Msg, bool bError);
