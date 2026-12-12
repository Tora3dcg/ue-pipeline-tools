#include "Modules/ModuleManager.h"
#include "Containers/Ticker.h"
#include "Editor.h"
#include "LevelEditorViewport.h"
#include "SLevelViewport.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SViewport.h"
#include "Slate/SceneViewport.h"
#include "Rendering/DrawElements.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"
#include "Misc/ConfigCacheIni.h"

// Slate is above the editor viewport; these lines never enter the scene render.
class SViewportFrameGuide : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SViewportFrameGuide) {} SLATE_END_ARGS()
    void Construct(const FArguments&, TWeakPtr<SLevelViewport> InOwner)
    {
        Owner = InOwner;
        SetVisibility(EVisibility::HitTestInvisible);
        ForceVolatile(true);
    }
    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
    virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const override
    {
        const auto LevelViewport = Owner.Pin();
        if (!LevelViewport || !GEditor || GEditor->PlayWorld) return Layer;
        auto& Client = LevelViewport->GetLevelViewportClient();
        const auto SceneViewport = LevelViewport->GetSceneViewport();
        if (!SceneViewport || !Client.IsPerspective()) return Layer;
        const auto ViewWidget = SceneViewport->GetViewportWidget().Pin();
        if (!ViewWidget) return Layer;
        const auto& ViewGeometry = ViewWidget->GetCachedGeometry();
        const float Scale = ViewGeometry.Scale;
        const UCameraComponent* Camera = Client.GetCameraComponentForView();
        if (Scale <= 0 || !Camera || !Camera->bConstrainAspectRatio || Camera->AspectRatio <= 0) return Layer;
        const FVector2D Size = FVector2D(SceneViewport->GetSizeXY()) / Scale;
        FSlateRect Frame(0, 0, Size.X, Size.Y);
        // Match FEditorViewportClient::CalculateEditorConstrainedViewRect without
        // accessing its protected API or changing any camera settings.
        if (Camera->AspectRatio < Size.X / Size.Y)
        {
            const float Width = Camera->AspectRatio * Size.Y;
            Frame.Left = (Size.X - Width) * .5f;
            Frame.Right = Frame.Left + Width;
        }
        else
        {
            const float Height = Size.X / Camera->AspectRatio;
            Frame.Top = (Size.Y - Height) * .5f;
            Frame.Bottom = Frame.Top + Height;
        }
        const auto ToLocal = [&](float X, float Y)
        { return GetCachedGeometry().AbsoluteToLocal(ViewGeometry.LocalToAbsolute(FVector2D(X, Y))); };
        const FVector2D Min = ToLocal(Frame.Left, Frame.Top) + FVector2D(.75, .75);
        const FVector2D Max = ToLocal(Frame.Right, Frame.Bottom) - FVector2D(.75, .75);
        TArray<FVector2D> Points{ Min, FVector2D(Max.X, Min.Y), Max, FVector2D(Min.X, Max.Y), Min };
        FSlateDrawElement::MakeLines(Elements, Layer + 1, Geometry.ToPaintGeometry(), Points,
            ESlateDrawEffect::None, FLinearColor(.15f, 1.f, .35f, .9f), true, 1.f);
        return Layer + 1;
    }
private:
    TWeakPtr<SLevelViewport> Owner;
};

class FViewportFrameGuideModule : public IModuleInterface
{
    struct FAttached { TWeakPtr<SLevelViewport> Viewport; TSharedPtr<SViewportFrameGuide> Guide; };
    TArray<FAttached> Attached;
    FTSTicker::FDelegateHandle Ticker;
    bool Tick(float)
    {
        if (!GEditor) return true;
        Attached.RemoveAll([](const FAttached& Item) { return !Item.Viewport.IsValid(); });
        for (auto* Client : GEditor->GetLevelViewportClients())
        {
            const auto Widget = Client->GetEditorViewportWidget();
            if (!Widget || Widget->GetType() != FName("SLevelViewport")) continue;
            const auto Viewport = StaticCastSharedPtr<SLevelViewport>(Widget);
            if (Attached.ContainsByPredicate([&](const FAttached& Item) { return Item.Viewport.Pin() == Viewport; })) continue;
            const auto Guide = SNew(SViewportFrameGuide, TWeakPtr<SLevelViewport>(Viewport));
            Viewport->AddOverlayWidget(Guide, 100);
            Attached.Add({Viewport, Guide});
        }
        return true;
    }
public:
    virtual void StartupModule() override
    {
        Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FViewportFrameGuideModule::Tick), .5f);
        Tick(0);
        UE_LOG(LogTemp, Display, TEXT("ViewportFrameGuide started: editor-only image boundary on all standard level viewports."));
    }
    virtual void ShutdownModule() override
    {
        FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
        for (const auto& Item : Attached)
            if (const auto Viewport = Item.Viewport.Pin()) Viewport->RemoveOverlayWidget(Item.Guide.ToSharedRef());
        Attached.Empty();
    }
};
IMPLEMENT_MODULE(FViewportFrameGuideModule, ViewportFrameGuide)

// Allow this first installation to be loaded without restarting the user's editor.
// Subsequent launches use the normal EnabledByDefault / PostEngineInit module path.
extern "C" __declspec(dllexport) bool StartViewportFrameGuide(const wchar_t* Filename)
{
    if (!IsInGameThread()) return false;
    // Persist the user's newly selected Default viewport mode before a restart.
    GConfig->Flush(false, GEditorPerProjectIni);
    FModuleManager::Get().AddModule(TEXT("ViewportFrameGuide"));
    FModuleManager::Get().SetModuleFilename(TEXT("ViewportFrameGuide"), FString(Filename));
    return FModuleManager::Get().LoadModule(TEXT("ViewportFrameGuide")) != nullptr;
}

extern "C" __declspec(dllexport) bool StopViewportFrameGuide()
{
    if (!IsInGameThread()) return false;
    auto& Manager = FModuleManager::Get();
    if (!Manager.LoadModule(TEXT("ViewportFrameGuide"))) return false;
    return Manager.UnloadModule(TEXT("ViewportFrameGuide"), false, true);
}
