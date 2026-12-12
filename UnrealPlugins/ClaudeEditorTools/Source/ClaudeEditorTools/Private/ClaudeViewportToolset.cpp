#include "ClaudeViewportToolset.h"

#include "Editor.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "LevelEditor.h"
#include "ILevelEditor.h"
#include "SLevelViewport.h"
#include "LevelEditorViewport.h"
#include "Modules/ModuleManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "ImageUtils.h"
#include "NiagaraComponent.h"
#include "Misc/Paths.h"
#include "ImageCore.h"
#include "RenderingThread.h"
#include "UnrealClient.h"
#include "Camera/CameraComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ClaudeViewportToolset)

namespace ClaudeViewportPrivate
{
	static TArray<TSharedPtr<SLevelViewport>> Viewports()
	{
		FLevelEditorModule& LevelEditor = FModuleManager::LoadModuleChecked<FLevelEditorModule>(TEXT("LevelEditor"));
		TSharedPtr<ILevelEditor> Editor = LevelEditor.GetFirstLevelEditor();
		return Editor.IsValid() ? Editor->GetViewports() : TArray<TSharedPtr<SLevelViewport>>();
	}

	static FString LabelOf(const AActor* Actor)
	{
		return Actor ? Actor->GetActorLabel() : FString();
	}

	static FString TypeName(ELevelViewportType Type)
	{
		switch (Type)
		{
		case LVT_Perspective: return TEXT("Perspective");
		case LVT_OrthoXY: return TEXT("Top");
		case LVT_OrthoNegativeXY: return TEXT("Bottom");
		case LVT_OrthoXZ: return TEXT("Left");
		case LVT_OrthoNegativeXZ: return TEXT("Right");
		case LVT_OrthoYZ: return TEXT("Front");
		case LVT_OrthoNegativeYZ: return TEXT("Back");
		case LVT_OrthoFreelook: return TEXT("OrthoFreelook");
		default: return TEXT("Other");
		}
	}

	static FClaudeViewportInfo Describe(int32 Index, const TSharedPtr<SLevelViewport>& Viewport)
	{
		FClaudeViewportInfo Info;
		Info.Index = Index;
		if (!Viewport.IsValid())
		{
			return Info;
		}
		const FGeometry& G = Viewport->GetTickSpaceGeometry();
		const FVector2D Pos = FVector2D(G.GetAbsolutePosition());
		const FVector2D Size = FVector2D(G.GetAbsoluteSize());
		Info.Rect = FVector4(Pos.X, Pos.Y, Size.X, Size.Y);
		const FLevelEditorViewportClient& Client = Viewport->GetLevelViewportClient();
		Info.ViewportType = TypeName(Client.GetViewportType());
		Info.LockedActor = LabelOf(Client.GetActorLock().GetLockedActor());
		Info.CinematicActor = LabelOf(Client.GetCinematicActorLock().GetLockedActor());
		Info.bLockedCameraView = Client.bLockedCameraView;
		Info.bAllowsCinematicControl = Client.AllowsCinematicControl();
		Info.bRealtime = Client.IsRealtime();
		Info.RealtimeOverride = Client.IsRealtimeOverrideSet() ? Client.GetRealtimeOverrideMessage().ToString() : FString();
		Info.ViewLocation = Client.GetViewLocation();
		Info.ViewRotation = Client.GetViewRotation();
		Info.ViewFOV = Client.ViewFOV;
		if (Client.Viewport)
		{
			const FIntPoint S = Client.Viewport->GetSizeXY();
			Info.PixelSize = FVector2D(S.X, S.Y);
		}
		return Info;
	}

	static TSharedPtr<SLevelViewport> Get(int32 Index)
	{
		TArray<TSharedPtr<SLevelViewport>> All = Viewports();
		if (!All.IsValidIndex(Index) || !All[Index].IsValid())
		{
			UKismetSystemLibrary::RaiseScriptError(FString::Printf(TEXT("No level viewport with index %d (there are %d)"), Index, All.Num()));
			return nullptr;
		}
		return All[Index];
	}

	static AActor* FindActorByLabel(const FString& Label)
	{
		UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
		if (!World)
		{
			return nullptr;
		}
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->GetActorLabel() == Label)
			{
				return *It;
			}
		}
		return nullptr;
	}
}

TArray<FClaudeViewportInfo> UClaudeViewportToolset::GetLevelViewports()
{
	using namespace ClaudeViewportPrivate;
	TArray<FClaudeViewportInfo> Result;
	TArray<TSharedPtr<SLevelViewport>> All = Viewports();
	for (int32 i = 0; i < All.Num(); ++i)
	{
		Result.Add(Describe(i, All[i]));
	}
	return Result;
}

FClaudeViewportInfo UClaudeViewportToolset::SetViewportCamera(int32 Index, const FString& ActorLabel)
{
	using namespace ClaudeViewportPrivate;
	TSharedPtr<SLevelViewport> Viewport = Get(Index);
	if (!Viewport.IsValid())
	{
		return FClaudeViewportInfo();
	}
	if (ActorLabel.IsEmpty())
	{
		Viewport->OnActorLockToggleFromMenu();
	}
	else
	{
		AActor* Actor = FindActorByLabel(ActorLabel);
		if (!Actor)
		{
			UKismetSystemLibrary::RaiseScriptError(FString::Printf(TEXT("No actor labeled %s in the current level"), *ActorLabel));
			return Describe(Index, Viewport);
		}
		if (!Viewport->IsActorLocked(Actor))
		{
			Viewport->OnActorLockToggleFromMenu(Actor);
		}
		if (!Viewport->IsLockedCameraViewEnabled())
		{
			Viewport->ToggleActorPilotCameraView();
		}
	}
	return Describe(Index, Viewport);
}

FString UClaudeViewportToolset::CaptureViewportToFile(int32 Index, const FString& FilePath, bool bGameView, bool bCropToCamera)
{
	using namespace ClaudeViewportPrivate;
	TSharedPtr<SLevelViewport> Viewport = Get(Index);
	if (!Viewport.IsValid())
	{
		return FString();
	}
	FLevelEditorViewportClient& Client = Viewport->GetLevelViewportClient();
	FViewport* VP = Client.Viewport;
	if (!VP)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("Viewport has no render target"));
		return FString();
	}
	// SetGameView(true) calls ShowWidget(false) and SetGameView(false) never turns it back on,
	// which left the transform gizmo hidden after a capture. Remember it and restore it.
	const bool bWasShowWidget = Client.GetShowWidget();
	const bool bWasGameView = Client.IsInGameView();
	if (bGameView != bWasGameView)
	{
		Client.SetGameView(bGameView);
	}
	if (Client.GetActorLock().HasValidLockedActor() || Client.GetCinematicActorLock().HasValidLockedActor())
	{
		Client.UpdateViewForLockedActor();
	}
	Client.Invalidate();
	VP->Draw(false);
	FlushRenderingCommands();
	TArray<FColor> Pixels;
	const bool bRead = VP->ReadPixels(Pixels) && Pixels.Num() > 0;
	if (bGameView != bWasGameView)
	{
		Client.SetGameView(bWasGameView);
	}
	Client.ShowWidget(bWasShowWidget);
	Client.Invalidate();
	if (!bRead)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("ReadPixels failed"));
		return FString();
	}
	const FIntPoint Size = VP->GetSizeXY();
	for (FColor& C : Pixels)
	{
		C.A = 255;
	}

	// Optionally keep only the camera frame (the area inside the aspect-ratio bars).
	int32 X0 = 0, Y0 = 0, W = Size.X, H = Size.Y;
	if (bCropToCamera)
	{
		const UCameraComponent* Cam = Client.GetCameraComponentForView();
		if (Cam && Cam->bConstrainAspectRatio && Cam->AspectRatio > 0.f && Size.Y > 0)
		{
			const float VPAspect = float(Size.X) / float(Size.Y);
			if (VPAspect > Cam->AspectRatio)
			{
				W = FMath::RoundToInt(Size.Y * Cam->AspectRatio);
				X0 = (Size.X - W) / 2;
			}
			else
			{
				H = FMath::RoundToInt(Size.X / Cam->AspectRatio);
				Y0 = (Size.Y - H) / 2;
			}
		}
	}
	TArray<FColor> Out;
	Out.SetNumUninitialized(W * H);
	for (int32 Y = 0; Y < H; ++Y)
	{
		FMemory::Memcpy(&Out[Y * W], &Pixels[(Y0 + Y) * Size.X + X0], W * sizeof(FColor));
	}
	if (!FImageUtils::SaveImageByExtension(*FilePath, FImageView(Out.GetData(), W, H)))
	{
		UKismetSystemLibrary::RaiseScriptError(FString::Printf(TEXT("Could not write %s"), *FilePath));
		return FString();
	}
	return FString::Printf(TEXT("%dx%d"), W, H);
}

FClaudeViewportInfo UClaudeViewportToolset::SetViewportView(int32 Index, FVector Location, FRotator Rotation, float FOV, bool bUnlock)
{
	using namespace ClaudeViewportPrivate;
	TSharedPtr<SLevelViewport> Viewport = Get(Index);
	if (!Viewport.IsValid())
	{
		return FClaudeViewportInfo();
	}
	FLevelEditorViewportClient& Client = Viewport->GetLevelViewportClient();
	if (Client.GetActorLock().HasValidLockedActor())
	{
		if (!bUnlock)
		{
			UKismetSystemLibrary::RaiseScriptError(TEXT("The viewport is locked to a camera; pass bUnlock=true to free it first"));
			return Describe(Index, Viewport);
		}
		Viewport->OnActorLockToggleFromMenu();
	}
	Client.SetViewLocation(Location);
	Client.SetViewRotation(Rotation);
	if (FOV > 0.f)
	{
		Client.ViewFOV = FOV;
		Client.FOVAngle = FOV;
	}
	Client.Invalidate();
	return Describe(Index, Viewport);
}

namespace ClaudeViewportPrivate
{
	static bool DrawAndSave(FViewport* VP, const FString& Path)
	{
		VP->Draw(false);
		FlushRenderingCommands();
		TArray<FColor> Pixels;
		if (!VP->ReadPixels(Pixels) || Pixels.Num() == 0)
		{
			return false;
		}
		for (FColor& C : Pixels)
		{
			C.A = 255;
		}
		const FIntPoint Size = VP->GetSizeXY();
		return FImageUtils::SaveImageByExtension(*Path, FImageView(Pixels.GetData(), Size.X, Size.Y));
	}
}

int32 UClaudeViewportToolset::CaptureNiagaraFrames(UNiagaraComponent* Component, int32 Index, int32 StartFrame, int32 EndFrame, float Fps, int32 SubSteps, bool bGameView, const FString& OutDir, const FString& Prefix)
{
	using namespace ClaudeViewportPrivate;
	if (!Component)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("Component was null"));
		return 0;
	}
	TSharedPtr<SLevelViewport> Viewport = Get(Index);
	if (!Viewport.IsValid())
	{
		return 0;
	}
	FLevelEditorViewportClient& Client = Viewport->GetLevelViewportClient();
	FViewport* VP = Client.Viewport;
	if (!VP)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("Viewport has no render target"));
		return 0;
	}
	const float Rate = Fps > 0.0f ? Fps : 24.0f;
	const int32 Steps = FMath::Max(1, SubSteps);
	const float StepTime = 1.0f / (Rate * Steps);
	// SetGameView(true) calls ShowWidget(false) and SetGameView(false) never turns it back on,
	// which left the transform gizmo hidden after a capture. Remember it and restore it.
	const bool bWasShowWidget = Client.GetShowWidget();
	const bool bWasGameView = Client.IsInGameView();
	if (bGameView)
	{
		Client.SetGameView(true);
	}

	// The caller resets the component first (SeekComponentToAge with Age = StartFrame / Fps, in a
	// separate call so the reset is processed). From there each frame advances by exactly 1/Fps.
	Component->SetAgeUpdateMode(ENiagaraAgeUpdateMode::TickDeltaTime);

	int32 Written = 0;
	for (int32 Frame = StartFrame; Frame <= EndFrame; ++Frame)
	{
		if (Frame > StartFrame)
		{
			Component->SetPaused(false);
			Component->AdvanceSimulation(Steps, StepTime);
			Component->SetPaused(true);
		}
		if (Frame >= StartFrame)
		{
			Component->MarkRenderStateDirty();
			const FString Path = FPaths::Combine(OutDir, FString::Printf(TEXT("%s_f%04d.png"), *Prefix, Frame));
			if (DrawAndSave(VP, Path))
			{
				++Written;
			}
		}
	}

	if (bGameView && !bWasGameView)
	{
		Client.SetGameView(false);
	}
	Client.ShowWidget(bWasShowWidget);
	Client.Invalidate();
	return Written;
}

FClaudeViewportInfo UClaudeViewportToolset::SetViewportRealtime(int32 Index, bool bRealtime)
{
	using namespace ClaudeViewportPrivate;
	TSharedPtr<SLevelViewport> Viewport = Get(Index);
	if (!Viewport.IsValid())
	{
		return FClaudeViewportInfo();
	}
	FLevelEditorViewportClient& Client = Viewport->GetLevelViewportClient();
	static const FText ClaudeOverride = FText::FromString(TEXT("Claude"));
	Client.SetRealtime(bRealtime);
	if (Client.HasRealtimeOverride(ClaudeOverride))
	{
		Client.RemoveRealtimeOverride(ClaudeOverride, false);
	}
	if (bRealtime && !Client.IsRealtime())
	{
		Client.AddRealtimeOverride(true, ClaudeOverride);
	}
	Client.Invalidate();
	return Describe(Index, Viewport);
}

int32 UClaudeViewportToolset::SetTransformGizmoVisible(bool bShow)
{
	int32 Changed = 0;
	for (FLevelEditorViewportClient* Client : GEditor->GetLevelViewportClients())
	{
		if (!Client)
		{
			continue;
		}
		if (bShow && Client->IsInGameView())
		{
			Client->SetGameView(false);
		}
		Client->ShowWidget(bShow);
		Client->Invalidate();
		++Changed;
	}
	return Changed;
}
