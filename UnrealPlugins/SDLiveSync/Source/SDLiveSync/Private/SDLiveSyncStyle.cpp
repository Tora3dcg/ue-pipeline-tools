// SD Live Sync: the Substance 3D Designer logo shown for the Designer shortcut asset (see SDLiveSyncStyle.h).
#include "SDLiveSyncStyle.h"

#include "Brushes/SlateImageBrush.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "Styling/SlateStyle.h"
#include "Styling/SlateStyleRegistry.h"

DEFINE_LOG_CATEGORY_STATIC(LogSDLiveSyncStyle, Log, All);

namespace SDLiveSyncStyle
{
	static TSharedPtr<FSlateStyleSet> StyleSet;
	static const FName ThumbnailName(TEXT("ClassThumbnail.SDLiveSyncSourceLink"));
	static const FName IconName(TEXT("ClassIcon.SDLiveSyncSourceLink"));

	void Register()
	{
		if (StyleSet.IsValid())
		{
			return;
		}
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("SDLiveSync"));
		if (!Plugin.IsValid())
		{
			UE_LOG(LogSDLiveSyncStyle, Warning, TEXT("Plugin SDLiveSync not found, so the Designer logo is not shown."));
			return;
		}
		const FString Resources = Plugin->GetBaseDir() / TEXT("Resources");
		const FString Large = Resources / TEXT("DesignerLogo_256.png");
		const FString Small = Resources / TEXT("DesignerLogo_16.png");
		if (!FPaths::FileExists(Large) || !FPaths::FileExists(Small))
		{
			UE_LOG(LogSDLiveSyncStyle, Warning, TEXT("Designer logo images are missing in %s"), *Resources);
			return;
		}
		StyleSet = MakeShared<FSlateStyleSet>(TEXT("SDLiveSyncStyle"));
		StyleSet->SetContentRoot(Resources);
		StyleSet->Set(ThumbnailName, new FSlateImageBrush(Large, FVector2D(64.0, 64.0)));
		StyleSet->Set(IconName, new FSlateImageBrush(Small, FVector2D(16.0, 16.0)));
		FSlateStyleRegistry::RegisterSlateStyle(*StyleSet);
	}

	void Unregister()
	{
		if (StyleSet.IsValid())
		{
			FSlateStyleRegistry::UnRegisterSlateStyle(*StyleSet);
			StyleSet.Reset();
		}
	}

	const FSlateBrush* GetLogo(bool bSmall)
	{
		return StyleSet.IsValid() ? StyleSet->GetBrush(bSmall ? IconName : ThumbnailName) : nullptr;
	}
}
