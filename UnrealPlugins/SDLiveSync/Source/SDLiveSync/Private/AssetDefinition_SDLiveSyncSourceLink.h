// SD Live Sync: how the .sbs link asset looks and what double-click does in the Content Browser.
#pragma once

#include "AssetDefinitionDefault.h"
#include "AssetDefinition_SDLiveSyncSourceLink.generated.h"

UCLASS()
class UAssetDefinition_SDLiveSyncSourceLink : public UAssetDefinitionDefault
{
	GENERATED_BODY()

public:
	virtual FText GetAssetDisplayName() const override;
	virtual TSoftClassPtr<UObject> GetAssetClass() const override;
	virtual FLinearColor GetAssetColor() const override;
	virtual TConstArrayView<FAssetCategoryPath> GetAssetCategories() const override;
	virtual FText GetAssetDescription(const FAssetData& AssetData) const override;
	virtual EAssetCommandResult OpenAssets(const FAssetOpenArgs& OpenArgs) const override;
	// 2026-12-05 22:20: the Substance 3D Designer logo instead of the plain default picture.
	virtual const FSlateBrush* GetThumbnailBrush(const FAssetData& InAssetData, const FName InClassName) const override;
	virtual const FSlateBrush* GetIconBrush(const FAssetData& InAssetData, const FName InClassName) const override;
};
