// Cut Sequence Auto Open (2026-12-08, table version 2026-12-09)
// When a level viewport is newly set to look through a camera (the viewport's camera menu, which calls
// SLevelViewport::OnActorLockToggleFromMenu -> FLevelEditorViewportClient::SetActorLock), open the level sequence
// that camera belongs to in the table (Tools > Cut Sequence Auto Open, stored in Config/DefaultEditor.ini).
// UE 5.8 does not broadcast anything when that lock changes, so the viewports' user locks (GetActorLock, not the
// cinematic lock set by Sequencer) are checked a few times a second.
// The state found when the editor starts (or when the feature is switched on) is only recorded, never acted on.

#include "CutSequenceAutoOpenLog.h"
#include "CutSequenceAutoOpenSettings.h"
#include "CutSequenceAutoOpenTable.h"
#include "SCutSequenceAutoOpenWindow.h"

#include "Camera/CameraActor.h"
#include "Containers/Ticker.h"
#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "Framework/Notifications/NotificationManager.h"
#include "LevelEditorViewport.h"
#include "LevelSequence.h"
#include "LevelSequenceEditorBlueprintLibrary.h"
#include "Modules/ModuleManager.h"
#include "Styling/AppStyle.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "CutSequenceAutoOpen"

DEFINE_LOG_CATEGORY(LogCutSequenceAutoOpen);

static const FName CutSequenceAutoOpenTabName(TEXT("CutSequenceAutoOpen"));

class FCutSequenceAutoOpenModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		TickerHandle = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateRaw(this, &FCutSequenceAutoOpenModule::Tick), 0.0f);

		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(CutSequenceAutoOpenTabName,
			FOnSpawnTab::CreateRaw(this, &FCutSequenceAutoOpenModule::SpawnTableTab))
			.SetDisplayName(LOCTEXT("TabTitle", "Cut Sequence Auto Open"))
			.SetTooltipText(LOCTEXT("TabTooltip", "Choose which cameras open which level sequence."))
			.SetMenuType(ETabSpawnerMenuType::Hidden);

		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FCutSequenceAutoOpenModule::RegisterMenus));

		const int32 EntryCount = GetDefault<UCutSequenceAutoOpenTable>()->Entries.Num();
		UE_LOG(LogCutSequenceAutoOpen, Display, TEXT("Cut Sequence Auto Open: watching the level viewports' cameras (%d sequences in the table)."), EntryCount);
	}

	virtual void ShutdownModule() override
	{
		if (TickerHandle.IsValid())
		{
			FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
			TickerHandle.Reset();
		}
		LastLocks.Reset();

		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(this);
		if (FSlateApplication::IsInitialized())
		{
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(CutSequenceAutoOpenTabName);
		}
	}

private:
	void RegisterMenus()
	{
		FToolMenuOwnerScoped OwnerScoped(this);
		UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools");
		FToolMenuSection& Section = Menu->AddSection("CutSequenceAutoOpen", LOCTEXT("MenuSection", "Cut Sequence Auto Open"));
		Section.AddEntry(FToolMenuEntry::InitMenuEntry(
			"OpenCutSequenceAutoOpenTable",
			LOCTEXT("MenuEntry", "Cut Sequence Auto Open"),
			LOCTEXT("MenuEntryTooltip", "Open the table of which cameras open which level sequence."),
			FSlateIcon(),
			FUIAction(FExecuteAction::CreateLambda([]()
			{
				FGlobalTabmanager::Get()->TryInvokeTab(CutSequenceAutoOpenTabName);
			}))));
	}

	TSharedRef<SDockTab> SpawnTableTab(const FSpawnTabArgs& Args)
	{
		return SNew(SDockTab)
			.TabRole(ETabRole::NomadTab)
			[
				SNew(SCutSequenceAutoOpenWindow)
			];
	}

	bool Tick(float DeltaTime)
	{
		const UCutSequenceAutoOpenSettings* Settings = GetDefault<UCutSequenceAutoOpenSettings>();
		if (!GEditor || IsRunningCommandlet() || !Settings)
		{
			return true;
		}
		if (!Settings->bEnabled)
		{
			// Forget the state, so switching the feature on later does not open anything by itself.
			LastLocks.Reset();
			return true;
		}
		if (GEditor->PlayWorld != nullptr)
		{
			return true;
		}

		TimeSinceCheck += DeltaTime;
		if (TimeSinceCheck < FMath::Max(0.05f, Settings->CheckIntervalSeconds))
		{
			return true;
		}
		TimeSinceCheck = 0.0f;

		TArray<AActor*> NewlyLocked;
		TSet<const FLevelEditorViewportClient*> Seen;
		for (FLevelEditorViewportClient* Client : GEditor->GetLevelViewportClients())
		{
			if (!Client)
			{
				continue;
			}
			Seen.Add(Client);
			AActor* Locked = Client->GetActorLock().GetLockedActor();
			TWeakObjectPtr<AActor>* Previous = LastLocks.Find(Client);
			if (!Previous)
			{
				// First time this viewport is seen: record only.
				LastLocks.Add(Client, Locked);
				continue;
			}
			if (Previous->Get() != Locked)
			{
				*Previous = Locked;
				if (Locked)
				{
					NewlyLocked.Add(Locked);
				}
			}
		}
		for (auto It = LastLocks.CreateIterator(); It; ++It)
		{
			if (!Seen.Contains(It.Key()))
			{
				It.RemoveCurrent();
			}
		}

		// Act outside the viewport loop: opening a sequence can change the editor's state.
		if (NewlyLocked.Num() > 0)
		{
			HandleNewLock(NewlyLocked.Last());
		}
		return true;
	}

	void HandleNewLock(AActor* Actor)
	{
		const UCutSequenceAutoOpenSettings* Settings = GetDefault<UCutSequenceAutoOpenSettings>();
		if (!IsValid(Actor) || !Actor->IsA<ACameraActor>())
		{
			return;
		}
		const FString Label = Actor->GetActorLabel();

		const FCutSequenceCameraEntry* Entry = GetDefault<UCutSequenceAutoOpenTable>()->FindEntryForCamera(FSoftObjectPath(Actor));
		if (!Entry || Entry->Sequence.IsNull())
		{
			UE_LOG(LogCutSequenceAutoOpen, Log, TEXT("Camera %s is not in the table; nothing opened."), *Label);
			return;
		}
		const FString SequenceName = Entry->Sequence.ToSoftObjectPath().GetAssetName();

		ULevelSequence* Sequence = Entry->Sequence.LoadSynchronous();
		if (!Sequence)
		{
			UE_LOG(LogCutSequenceAutoOpen, Display, TEXT("Camera %s: %s could not be loaded; nothing opened."), *Label, *Entry->Sequence.ToString());
			return;
		}
		if (ULevelSequenceEditorBlueprintLibrary::GetCurrentLevelSequence() == Sequence)
		{
			UE_LOG(LogCutSequenceAutoOpen, Log, TEXT("Camera %s: %s is already open."), *Label, *SequenceName);
			return;
		}

		const bool bOpened = ULevelSequenceEditorBlueprintLibrary::OpenLevelSequence(Sequence);
		UE_LOG(LogCutSequenceAutoOpen, Display, TEXT("Camera %s: %s %s."), *Label, bOpened ? TEXT("opened") : TEXT("could not open"), *SequenceName);

		if (Settings->bShowNotifications)
		{
			FNotificationInfo Info(FText::FromString(FString::Printf(TEXT("%s: %s %s"),
				*Label, bOpened ? TEXT("opened") : TEXT("could not open"), *SequenceName)));
			Info.ExpireDuration = 3.0f;
			Info.bFireAndForget = true;
			FSlateNotificationManager::Get().AddNotification(Info);
		}
	}

	FTSTicker::FDelegateHandle TickerHandle;
	float TimeSinceCheck = 0.0f;
	TMap<const FLevelEditorViewportClient*, TWeakObjectPtr<AActor>> LastLocks;
};

IMPLEMENT_MODULE(FCutSequenceAutoOpenModule, CutSequenceAutoOpen)

#undef LOCTEXT_NAMESPACE
