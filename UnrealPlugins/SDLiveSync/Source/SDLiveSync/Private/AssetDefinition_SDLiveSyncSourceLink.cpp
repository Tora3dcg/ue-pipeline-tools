// SD Live Sync: Content Browser behaviour of the .sbs link asset.
#include "AssetDefinition_SDLiveSyncSourceLink.h"

#include "SDLiveSyncOpen.h"
#include "SDLiveSyncSourceLink.h"
#include "SDLiveSyncStyle.h"

#define LOCTEXT_NAMESPACE "SDLiveSync"

FText UAssetDefinition_SDLiveSyncSourceLink::GetAssetDisplayName() const
{
	return LOCTEXT("SourceLinkName", "Substance Designer");
}

TSoftClassPtr<UObject> UAssetDefinition_SDLiveSyncSourceLink::GetAssetClass() const
{
	return USDLiveSyncSourceLink::StaticClass();
}

FLinearColor UAssetDefinition_SDLiveSyncSourceLink::GetAssetColor() const
{
	return FLinearColor(FColor(255, 112, 0));
}

TConstArrayView<FAssetCategoryPath> UAssetDefinition_SDLiveSyncSourceLink::GetAssetCategories() const
{
	static const FAssetCategoryPath Categories[] = { EAssetCategoryPaths::Material };
	return Categories;
}

FText UAssetDefinition_SDLiveSyncSourceLink::GetAssetDescription(const FAssetData& AssetData) const
{
	FString Sbs, Graph;
	AssetData.GetTagValue(GET_MEMBER_NAME_CHECKED(USDLiveSyncSourceLink, SbsFile), Sbs);
	AssetData.GetTagValue(GET_MEMBER_NAME_CHECKED(USDLiveSyncSourceLink, Graph), Graph);
	return FText::Format(LOCTEXT("SourceLinkDesc", "Double-click to open in Substance 3D Designer:\n{0}\nGraph: {1}"),
		FText::FromString(Sbs), FText::FromString(Graph));
}

EAssetCommandResult UAssetDefinition_SDLiveSyncSourceLink::OpenAssets(const FAssetOpenArgs& OpenArgs) const
{
	for (const FAssetData& A : OpenArgs.Assets)
	{
		FString Sbs, Graph;
		A.GetTagValue(GET_MEMBER_NAME_CHECKED(USDLiveSyncSourceLink, SbsFile), Sbs);
		A.GetTagValue(GET_MEMBER_NAME_CHECKED(USDLiveSyncSourceLink, Graph), Graph);
		if (Sbs.IsEmpty())
		{
			if (const USDLiveSyncSourceLink* L = Cast<USDLiveSyncSourceLink>(A.GetAsset()))
			{
				Sbs = L->SbsFile;
				Graph = L->Graph;
			}
		}
		SDLiveSyncOpenInDesigner(Sbs, Graph);
	}
	return EAssetCommandResult::Handled;
}

const FSlateBrush* UAssetDefinition_SDLiveSyncSourceLink::GetThumbnailBrush(const FAssetData& InAssetData, const FName InClassName) const
{
	return SDLiveSyncStyle::GetLogo(false);
}

const FSlateBrush* UAssetDefinition_SDLiveSyncSourceLink::GetIconBrush(const FAssetData& InAssetData, const FName InClassName) const
{
	return SDLiveSyncStyle::GetLogo(true);
}

#undef LOCTEXT_NAMESPACE
