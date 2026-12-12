// Cut Sequence Auto Open: settings (Editor Preferences > Plugins > Cut Sequence Auto Open).
// Which cameras open which sequence is not set here but in the table window (Tools > Cut Sequence Auto Open).
#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "CutSequenceAutoOpenSettings.generated.h"

UCLASS(config = EditorPerProjectUserSettings, meta = (DisplayName = "Cut Sequence Auto Open"))
class CUTSEQUENCEAUTOOPEN_API UCutSequenceAutoOpenSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetContainerName() const override { return FName(TEXT("Editor")); }
	virtual FName GetCategoryName() const override { return FName(TEXT("Plugins")); }

	/** Open the camera's level sequence when a viewport is set to look through a camera in the table. */
	UPROPERTY(config, EditAnywhere, Category = "Auto Open")
	bool bEnabled = true;

	/** How often the viewports are checked, in seconds. */
	UPROPERTY(config, EditAnywhere, Category = "Auto Open", meta = (ClampMin = "0.05", ClampMax = "2.0"))
	float CheckIntervalSeconds = 0.25f;

	/** Show a small notification at the bottom right when a sequence is opened. */
	UPROPERTY(config, EditAnywhere, Category = "Auto Open")
	bool bShowNotifications = true;
};
