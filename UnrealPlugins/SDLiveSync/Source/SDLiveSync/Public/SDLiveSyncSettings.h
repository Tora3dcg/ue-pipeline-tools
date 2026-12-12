// SD Live Sync: settings (Editor Preferences > Plugins > SD Live Sync).
#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "SDLiveSyncSettings.generated.h"

UCLASS(config = EditorPerProjectUserSettings, meta = (DisplayName = "SD Live Sync"))
class SDLIVESYNC_API USDLiveSyncSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	USDLiveSyncSettings();

	virtual FName GetContainerName() const override { return FName(TEXT("Editor")); }
	virtual FName GetCategoryName() const override { return FName(TEXT("Plugins")); }

	/** Receive textures sent from Substance 3D Designer (UE Live Sync). */
	UPROPERTY(config, EditAnywhere, Category = "Receive")
	bool bEnabled = true;

	/**
	 * The folder Designer sends to (orders *.sdlive.json and the PNG / EXR files). Shown only: it is chosen in Designer
	 * (UE LIVE SYNC panel > Inbox). By default it is <project>/Saved/SDLiveSync; when Designer is told to use another
	 * folder it writes that folder into <project>/Saved/SDLiveSync/_inbox.json and this plugin follows it.
	 * (2026-12-05 23:35: was an editable setting with the default ../../__EXCHANGE/SD_to_UE; now one place decides.)
	 */
	UPROPERTY(VisibleAnywhere, Transient, Category = "Receive", meta = (DisplayName = "Inbox Directory (set in Designer)"))
	FString InboxDirectoryInUse;

	/** Save the texture right after it is created or updated. */
	UPROPERTY(config, EditAnywhere, Category = "Receive")
	bool bSaveAfterUpdate = true;

	/** Show a small notification at the bottom right when a texture is created or updated. */
	UPROPERTY(config, EditAnywhere, Category = "Receive")
	bool bShowNotifications = true;

	/** <project>/Saved/SDLiveSync as an absolute path (always watched; Designer's _inbox.json is read from here). */
	FString GetDefaultInboxFullPath() const;

	/** Inbox folder as an absolute path: the folder named in _inbox.json, or the default one. */
	FString GetInboxFullPath() const;
};
