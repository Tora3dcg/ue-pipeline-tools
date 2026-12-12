#include "ClaudeSequencerToolset.h"

#include "LevelSequence.h"
#include "MovieScene.h"
#include "ISequencer.h"
#include "ILevelSequenceEditorToolkit.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "NiagaraComponent.h"
#include "LevelEditor.h"
#include "ILevelEditor.h"
#include "SLevelViewport.h"
#include "LevelEditorViewport.h"
#include "ImageUtils.h"
#include "ImageCore.h"
#include "RenderingThread.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Components/SkeletalMeshComponent.h"
#include "ConstraintsManager.h"
#include "Transform/TransformConstraint.h"
#include "Transform/TransformConstraintUtil.h"
#include "Constraints/MovieSceneConstraintChannelHelper.h"
#include "ControlRig.h"
#include "ControlRigSequencerEditorLibrary.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ClaudeSequencerToolset)

namespace ClaudeSequencerPrivate
{
	static TSharedPtr<ISequencer> SequencerFor(ULevelSequence* Sequence)
	{
		if (!Sequence || !GEditor)
		{
			return nullptr;
		}
		UAssetEditorSubsystem* Editors = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>();
		IAssetEditorInstance* Instance = Editors ? Editors->FindEditorForAsset(Sequence, false) : nullptr;
		if (!Instance)
		{
			return nullptr;
		}
		ILevelSequenceEditorToolkit* Toolkit = static_cast<ILevelSequenceEditorToolkit*>(Instance);
		return Toolkit ? Toolkit->GetSequencer() : nullptr;
	}
}

FString UClaudeSequencerToolset::AddObjectBinding(ULevelSequence* Sequence, UObject* Object)
{
	using namespace ClaudeSequencerPrivate;
	TSharedPtr<ISequencer> Sequencer = SequencerFor(Sequence);
	if (!Sequencer.IsValid())
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("The sequence is not open in Sequencer"));
		return FString();
	}
	if (!Object)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("Object was null"));
		return FString();
	}
	const FGuid Guid = Sequencer->GetHandleToObject(Object, true);
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemAdded);
	return Guid.ToString(EGuidFormats::DigitsWithHyphens);
}

int32 UClaudeSequencerToolset::CaptureSequenceFrames(ULevelSequence* Sequence, int32 ViewportIndex, int32 StartFrame, int32 EndFrame, bool bGameView, const FString& OutDir, const FString& Prefix)
{
	using namespace ClaudeSequencerPrivate;
	TSharedPtr<ISequencer> Sequencer = SequencerFor(Sequence);
	if (!Sequencer.IsValid())
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("The sequence is not open in Sequencer"));
		return 0;
	}
	FLevelEditorModule& LevelEditor = FModuleManager::LoadModuleChecked<FLevelEditorModule>(TEXT("LevelEditor"));
	TSharedPtr<ILevelEditor> Editor = LevelEditor.GetFirstLevelEditor();
	TArray<TSharedPtr<SLevelViewport>> Viewports = Editor.IsValid() ? Editor->GetViewports() : TArray<TSharedPtr<SLevelViewport>>();
	if (!Viewports.IsValidIndex(ViewportIndex) || !Viewports[ViewportIndex].IsValid())
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("Bad viewport index"));
		return 0;
	}
	FLevelEditorViewportClient& Client = Viewports[ViewportIndex]->GetLevelViewportClient();
	FViewport* VP = Client.Viewport;
	if (!VP)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("Viewport has no render target"));
		return 0;
	}
	UMovieScene* MovieScene = Sequence->GetMovieScene();
	const FFrameRate Display = MovieScene->GetDisplayRate();
	const FFrameRate Tick = MovieScene->GetTickResolution();
	UWorld* World = GEditor->GetEditorWorldContext().World();
	// SetGameView(true) calls ShowWidget(false) and SetGameView(false) never turns it back on,
	// which left the transform gizmo hidden after a capture. Remember it and restore it.
	const bool bWasShowWidget = Client.GetShowWidget();
	const bool bWasGameView = Client.IsInGameView();
	if (bGameView)
	{
		Client.SetGameView(true);
	}

	int32 Written = 0;
	for (int32 Frame = StartFrame; Frame <= EndFrame; ++Frame)
	{
		const FFrameTime TickTime = FFrameRate::TransformTime(FFrameTime(Frame), Display, Tick);
		Sequencer->SetLocalTime(TickTime, ESnapTimeMode::STM_None, true);
		Sequencer->ForceEvaluate();
		// Niagara seeks to its desired age during its own tick; tick them here so this frame shows it.
		for (TObjectIterator<UNiagaraComponent> It; It; ++It)
		{
			UNiagaraComponent* Comp = *It;
			if (Comp && Comp->GetWorld() == World && Comp->IsActive() && Comp->GetAgeUpdateMode() == ENiagaraAgeUpdateMode::DesiredAge)
			{
				Comp->TickComponent(Display.AsInterval(), LEVELTICK_All, &Comp->PrimaryComponentTick);
			}
		}
		VP->Draw(false);
		FlushRenderingCommands();
		TArray<FColor> Pixels;
		if (VP->ReadPixels(Pixels) && Pixels.Num() > 0)
		{
			for (FColor& C : Pixels)
			{
				C.A = 255;
			}
			const FIntPoint Size = VP->GetSizeXY();
			const FString Path = FPaths::Combine(OutDir, FString::Printf(TEXT("%s_f%04d.png"), *Prefix, Frame));
			if (FImageUtils::SaveImageByExtension(*Path, FImageView(Pixels.GetData(), Size.X, Size.Y)))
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

FString UClaudeSequencerToolset::RefreshScene(ULevelSequence* Sequence)
{
	using namespace ClaudeSequencerPrivate;
	if (!GEditor)
	{
		return TEXT("No editor");
	}
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!World)
	{
		return TEXT("No editor world");
	}
	TSharedPtr<ISequencer> Sequencer = Sequence ? SequencerFor(Sequence) : nullptr;
	FConstraintsManagerController& Constraints = FConstraintsManagerController::Get(World);

	int32 Meshes = 0;
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		if (Sequencer.IsValid())
		{
			Sequencer->ForceEvaluate();
		}
		Meshes = 0;
		for (TObjectIterator<USkeletalMeshComponent> It; It; ++It)
		{
			USkeletalMeshComponent* Comp = *It;
			if (Comp && Comp->GetWorld() == World && Comp->IsRegistered())
			{
				Comp->TickComponent(0.f, LEVELTICK_All, &Comp->PrimaryComponentTick);
				Comp->RefreshBoneTransforms();
				Comp->FinalizeBoneTransform();
				Comp->UpdateComponentToWorld();
				Comp->UpdateChildTransforms();
				Comp->MarkRenderTransformDirty();
				Comp->MarkRenderDynamicDataDirty();
				++Meshes;
			}
		}
		Constraints.EvaluateAllConstraints();
	}
	// Redraw every level viewport now (camera-locked ones follow their camera first).
	int32 Drawn = 0;
	{
		FLevelEditorModule& LevelEditor = FModuleManager::LoadModuleChecked<FLevelEditorModule>(TEXT("LevelEditor"));
		TSharedPtr<ILevelEditor> Editor = LevelEditor.GetFirstLevelEditor();
		if (Editor.IsValid())
		{
			for (const TSharedPtr<SLevelViewport>& V : Editor->GetViewports())
			{
				if (!V.IsValid())
				{
					continue;
				}
				FLevelEditorViewportClient& Client = V->GetLevelViewportClient();
				if (Client.GetActorLock().HasValidLockedActor() || Client.GetCinematicActorLock().HasValidLockedActor())
				{
					Client.UpdateViewForLockedActor();
				}
				Client.Invalidate();
				if (Client.Viewport)
				{
					Client.Viewport->Draw(false);
					++Drawn;
				}
			}
		}
	}
	FlushRenderingCommands();
	return FString::Printf(TEXT("Sequencer=%s Meshes=%d Constraints=%d ViewportsDrawn=%d"),
		Sequencer.IsValid() ? TEXT("evaluated") : TEXT("none"), Meshes, Constraints.GetAllConstraints().Num(), Drawn);
}

FString UClaudeSequencerToolset::AddControlConstraint(ULevelSequence* Sequence, AActor* ParentActor, const FString& ControlName, AActor* ChildActor, const FString& ConstraintType, bool bMaintainOffset)
{
	using namespace ClaudeSequencerPrivate;
	TSharedPtr<ISequencer> Sequencer = SequencerFor(Sequence);
	if (!Sequencer.IsValid())
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("The sequence is not open in Sequencer"));
		return FString();
	}
	if (!ParentActor || !ChildActor)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("ParentActor or ChildActor was null"));
		return FString();
	}
	UWorld* World = GEditor->GetEditorWorldContext().World();

	// Find the Control Rig whose track is bound to the parent actor (or one of its components).
	UControlRig* Rig = nullptr;
	for (const FControlRigSequencerBindingProxy& P : UControlRigSequencerEditorLibrary::GetControlRigs(Sequence))
	{
		if (!P.ControlRig)
		{
			continue;
		}
		for (TWeakObjectPtr<> Bound : Sequencer->FindBoundObjects(P.Proxy.BindingID, Sequencer->GetFocusedTemplateID()))
		{
			UObject* Obj = Bound.Get();
			const AActor* Owner = Cast<AActor>(Obj);
			if (!Owner)
			{
				if (const UActorComponent* Comp = Cast<UActorComponent>(Obj))
				{
					Owner = Comp->GetOwner();
				}
			}
			if (Owner == ParentActor)
			{
				Rig = P.ControlRig;
				break;
			}
		}
		if (Rig)
		{
			break;
		}
	}
	if (!Rig)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("No Control Rig track is bound to ParentActor in this sequence"));
		return FString();
	}

	ETransformConstraintType Type = ETransformConstraintType::Parent;
	if (ConstraintType.Equals(TEXT("Translation"), ESearchCase::IgnoreCase)) { Type = ETransformConstraintType::Translation; }
	else if (ConstraintType.Equals(TEXT("Rotation"), ESearchCase::IgnoreCase)) { Type = ETransformConstraintType::Rotation; }
	else if (ConstraintType.Equals(TEXT("Scale"), ESearchCase::IgnoreCase)) { Type = ETransformConstraintType::Scale; }
	else if (ConstraintType.Equals(TEXT("LookAt"), ESearchCase::IgnoreCase)) { Type = ETransformConstraintType::LookAt; }

	UTickableTransformConstraint* Constraint = UE::TransformConstraintUtil::CreateAndAddFromObjects(
		World, Rig, FName(*ControlName), ChildActor, NAME_None, Type, bMaintainOffset, false);
	if (!Constraint)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("Constraint creation failed (bad control name or dependency cycle)"));
		return FString();
	}
	FMovieSceneConstraintChannelHelper::AddConstraintToSequencer(Sequencer, Constraint);
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemsChanged);
	RefreshScene(Sequence);
	return Constraint->GetName();
}
