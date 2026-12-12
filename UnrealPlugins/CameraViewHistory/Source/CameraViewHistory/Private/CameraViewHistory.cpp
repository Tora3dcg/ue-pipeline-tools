#include "Modules/ModuleManager.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Editor.h"
#include "LevelEditorViewport.h"
#include "Camera/CameraActor.h"
#include "Widgets/SWidget.h"
#include "InputCoreTypes.h"
#include "UnrealClient.h"
#include "UObject/ObjectSaveContext.h"
#include "UObject/Package.h"
#include "LevelSequenceEditorBlueprintLibrary.h"

// This history deliberately does not use the editor transaction buffer.
struct FCameraPose
{
    FCameraPose() = default;
    FVector Location;
    FQuat Rotation;
    FCameraPose(const FLevelEditorViewportClient* C) : Location(C->GetViewLocation()), Rotation(C->GetViewRotation().Quaternion()) {}
    explicit FCameraPose(const AActor* A) : Location(A->GetActorLocation()), Rotation(A->GetActorQuat()) {}
    bool Equals(const FCameraPose& Other) const
    { return Location.Equals(Other.Location, .001) && Rotation.Equals(Other.Rotation, .000001); }
};
struct FCameraHistory
{
    TArray<FCameraPose> Poses;
    int32 Index = INDEX_NONE;
    bool Moving = false;
    double LastChange = 0;
    void Append(const FCameraPose& Pose)
    {
        if (Index >= 0 && Poses[Index].Equals(Pose)) return;
        Poses.SetNum(Index + 1);
        Poses.Add(Pose);
        if (Poses.Num() > 256) Poses.RemoveAt(0);
        Index = Poses.Num() - 1;
    }
};

class FCameraHistoryInput : public IInputProcessor
{
    TMap<TWeakObjectPtr<AActor>, FCameraHistory> Histories;
    TMap<TWeakObjectPtr<AActor>, FCameraPose> Observed;
        TMap<FLevelEditorViewportClient*, FCameraHistory> ViewHistories;
    TMap<FLevelEditorViewportClient*, FCameraPose> ViewObserved;
    TMap<FLevelEditorViewportClient*, TWeakPtr<SEditorViewport>> ViewOwners;
    static bool FreePerspective(FLevelEditorViewportClient* C)
    {
        return C && C->IsPerspective() && !C->GetActorLock().HasValidLockedActor() && !C->GetCinematicActorLock().HasValidLockedActor();
    }
    void TrackViewLifetime(FLevelEditorViewportClient* C)
    {
        const auto Owner = C->GetEditorViewportWidget();
        auto* Previous = ViewOwners.Find(C);
        if (!Previous || Previous->Pin() != Owner)
        {
            ViewHistories.Remove(C);
            ViewObserved.Remove(C);
            ViewOwners.Add(C, Owner);
        }
    }
    static AActor* Camera(FLevelEditorViewportClient* Client)
    {
        // Never override Sequencer's cinematic lock or create a viewport lock.
        return Client ? Cast<ACameraActor>(Client->GetActiveActorLock().Get()) : nullptr;
    }
    // ---- Save stability -------------------------------------------------------------
    // Saving a level makes Sequencer restore animated actors to their pre-animated state so
    // sequence values are not written into the level. Afterwards the open sequence is not always
    // re-evaluated, so camera-cut / piloted views jump to the camera's un-animated pose.
    // Here: snapshot every free Perspective view before the save, and for a few ticks after any
    // save re-evaluate the open Level Sequence and put free Perspective views back exactly.
    // No actor, camera setting, key or lock is written.
    TMap<FLevelEditorViewportClient*, FCameraPose> SaveSnapshot;
    int32 PendingSaveRestore = 0;
    bool bSnapshotTaken = false;
    void TakeSaveSnapshot()
    {
        if (bSnapshotTaken || !GEditor) return;
        SaveSnapshot.Reset();
        for (FLevelEditorViewportClient* Client : GEditor->GetLevelViewportClients())
            if (FreePerspective(Client)) SaveSnapshot.Add(Client, FCameraPose(Client));
        bSnapshotTaken = true;
    }
    void RestoreAfterSave()
    {
        if (!GEditor) return;
        if (ULevelSequenceEditorBlueprintLibrary::GetCurrentLevelSequence())
            ULevelSequenceEditorBlueprintLibrary::ForceUpdate();
        for (FLevelEditorViewportClient* Client : GEditor->GetLevelViewportClients())
        {
            if (const FCameraPose* Saved = SaveSnapshot.Find(Client))
            {
                if (FreePerspective(Client) && !FCameraPose(Client).Equals(*Saved))
                {
                    Client->SetViewLocation(Saved->Location);
                    Client->SetViewRotation(Saved->Rotation.Rotator());
                }
                ViewObserved.Add(Client, FCameraPose(Client));   // not recorded as navigation
            }
            if (AActor* A = Camera(Client)) Observed.Add(A, FCameraPose(A));
            Client->Invalidate();
        }
    }
public:
    void OnPreSave() { TakeSaveSnapshot(); }
    void OnPostSave() { PendingSaveRestore = 3; }
    virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication&, const FPointerEvent&, const FPointerEvent*) override
    {
        if (!GEditor || GEditor->PlayWorld) return false;
        for (auto* Client : GEditor->GetLevelViewportClients())
        {
            AActor* A = Camera(Client);
            if ((A || FreePerspective(Client)) && Client->Viewport && Client->Viewport->HasFocus())
            {
                TrackViewLifetime(Client);
                auto& H = A ? Histories.FindOrAdd(A) : ViewHistories.FindOrAdd(Client);
                H.Append(A ? FCameraPose(A) : FCameraPose(Client));
                H.Moving = true;
                H.LastChange = FPlatformTime::Seconds();
            }
        }
        return false;
    }
    virtual void Tick(const float, FSlateApplication&, TSharedRef<ICursor>) override
    {
        if (!GEditor || GEditor->PlayWorld) return;
        if (PendingSaveRestore > 0)
        {
            RestoreAfterSave();
            if (--PendingSaveRestore == 0) { SaveSnapshot.Reset(); bSnapshotTaken = false; }
            return;   // do not observe/record while the save settles
        }
        const double Now = FPlatformTime::Seconds();
        for (FLevelEditorViewportClient* Client : GEditor->GetLevelViewportClients())
        {
            AActor* A = Camera(Client);
            TrackViewLifetime(Client);
            if (!A && !FreePerspective(Client)) continue;
            const FCameraPose Pose = A ? FCameraPose(A) : FCameraPose(Client);
            FCameraHistory& H = A ? Histories.FindOrAdd(A) : ViewHistories.FindOrAdd(Client);
            FCameraPose* Previous = A ? Observed.Find(A) : ViewObserved.Find(Client);
            if (!Previous)
            {
                H.Append(Pose);
                if (A) Observed.Add(A, Pose); else ViewObserved.Add(Client, Pose);
                continue;
            }
            const bool Changed = !Previous->Equals(Pose);
            const bool Navigating = Client->Viewport && Client->Viewport->HasFocus() && (Client->IsMovingCamera() || Client->Viewport->KeyState(EKeys::MiddleMouseButton) || Client->Viewport->KeyState(EKeys::RightMouseButton) || Client->Viewport->KeyState(EKeys::LeftMouseButton));
            if (Navigating && !H.Moving) { H.Append(*Previous); H.Moving = true; }
            if (Changed && H.Moving) H.LastChange = Now;
            if (H.Moving && !Navigating && Now - H.LastChange > .2)
            { H.Append(Pose); H.Moving = false; }
            // External edits/animation are observed but never recorded as navigation.
            *Previous = Pose;
        }
                for (auto It = ViewOwners.CreateIterator(); It; ++It)
        {
            if (!GEditor->GetLevelViewportClients().Contains(It.Key()) || !It.Value().IsValid())
            {
                ViewHistories.Remove(It.Key()); ViewObserved.Remove(It.Key()); It.RemoveCurrent();
            }
        }
        for (auto It = Histories.CreateIterator(); It; ++It) if (!It.Key().IsValid()) It.RemoveCurrent();
        for (auto It = Observed.CreateIterator(); It; ++It) if (!It.Key().IsValid()) It.RemoveCurrent();
    }
    virtual bool HandleKeyDownEvent(FSlateApplication& App, const FKeyEvent& Event) override
    {
        if (Event.IsControlDown() || Event.IsAltDown() || Event.IsShiftDown() || Event.IsCommandDown()) return false;
        const bool Undo = Event.GetKey() == EKeys::LeftBracket;
        if (!Undo && Event.GetKey() != EKeys::RightBracket) return false;
        const auto Focus = App.GetKeyboardFocusedWidget();
        if (!Focus.IsValid() || Focus->GetType() != FName("SViewport")) return false;
        if (!GEditor || GEditor->PlayWorld) return false;
        FLevelEditorViewportClient* Client = nullptr;
        for (auto* Candidate : GEditor->GetLevelViewportClients())
            if (Candidate->Viewport && Candidate->Viewport->HasFocus()) { Client = Candidate; break; }
        AActor* A = Camera(Client);
        if (!A && !FreePerspective(Client)) return false;
        // Consume bracket presses even at the end of history: no accidental grid changes.
        if (Event.IsRepeat()) return true;
        FCameraHistory* H = A ? Histories.Find(A) : ViewHistories.Find(Client);
        if (!H) return true;
        const FCameraPose Current = A ? FCameraPose(A) : FCameraPose(Client);
        if (H->Moving) { H->Append(Current); H->Moving = false; }
        if (H->Index >= 0 && !H->Poses[H->Index].Equals(Current)) H->Append(Current);
        const int32 Next = H->Index + (Undo ? -1 : 1);
        if (!H->Poses.IsValidIndex(Next)) return true;
        H->Index = Next;
        const FCameraPose Target = H->Poses[Next];
        // Only the user's explicit shortcut writes position/rotation. No keys, FOV or locks change.
        if (A) {
        A->SetActorLocationAndRotation(Target.Location, Target.Rotation, false, nullptr, ETeleportType::TeleportPhysics);
        A->MarkPackageDirty();
        Observed.Add(A, FCameraPose(A));
                Client->UpdateViewForLockedActor();
        }
        else
        {
            Client->SetViewLocation(Target.Location);
            Client->SetViewRotation(Target.Rotation.Rotator());
            ViewObserved.Add(Client, FCameraPose(Client));
        }
        Client->Invalidate();
        return true;
    }
};
class FCameraViewHistoryModule : public IModuleInterface
{
    TSharedPtr<FCameraHistoryInput> Input;
    FDelegateHandle PreSaveHandle, PostSaveHandle, PackageSavedHandle;
public:
    virtual void StartupModule() override
    {
        if (FSlateApplication::IsInitialized())
        { Input = MakeShared<FCameraHistoryInput>(); FSlateApplication::Get().RegisterInputPreProcessor(Input, 0); }
        PreSaveHandle = FEditorDelegates::PreSaveWorldWithContext.AddLambda([this](UWorld*, FObjectPreSaveContext)
            { if (Input) Input->OnPreSave(); });
        PostSaveHandle = FEditorDelegates::PostSaveWorldWithContext.AddLambda([this](UWorld*, FObjectPostSaveContext)
            { if (Input) Input->OnPostSave(); });
        // Saving only the sequence (or any asset) while the level is open can also restore state.
        PackageSavedHandle = UPackage::PackageSavedWithContextEvent.AddLambda([this](const FString&, UPackage*, FObjectPostSaveContext)
            { if (Input) Input->OnPostSave(); });
    }
    virtual void ShutdownModule() override
    {
        FEditorDelegates::PreSaveWorldWithContext.Remove(PreSaveHandle);
        FEditorDelegates::PostSaveWorldWithContext.Remove(PostSaveHandle);
        UPackage::PackageSavedWithContextEvent.Remove(PackageSavedHandle);
        if (Input && FSlateApplication::IsInitialized()) FSlateApplication::Get().UnregisterInputPreProcessor(Input);
        Input.Reset();
    }
};
IMPLEMENT_MODULE(FCameraViewHistoryModule, CameraViewHistory)





