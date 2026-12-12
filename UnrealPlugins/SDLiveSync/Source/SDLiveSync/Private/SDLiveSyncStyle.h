// SD Live Sync: the Substance 3D Designer logo shown for the Designer shortcut asset (2026-12-05 22:20).
// The images are the icon of "Adobe Substance 3D Designer.exe" (taken at 256 and 16 px) in the plugin's
// Resources folder: DesignerLogo_256.png (Content Browser tile) and DesignerLogo_16.png (small class icon).
#pragma once

#include "CoreMinimal.h"

struct FSlateBrush;

namespace SDLiveSyncStyle
{
	/** Registers the style "SDLiveSyncStyle" (ClassThumbnail / ClassIcon.SDLiveSyncSourceLink). Called at module startup. */
	void Register();

	/** Removes the style again. Called at module shutdown. */
	void Unregister();

	/** The logo for the Content Browser tile (bSmall = false) or the 16 px icon (bSmall = true). Null if not registered. */
	const FSlateBrush* GetLogo(bool bSmall);
}
