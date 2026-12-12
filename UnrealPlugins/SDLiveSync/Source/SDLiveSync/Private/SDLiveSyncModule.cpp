// SD Live Sync (Unreal side). 2026-12-05.
//
// Substance 3D Designer's "UE Live Sync" plugin writes, on Ctrl+S, the graph outputs as PNG / EXR plus
// one order file (<graph>.sdlive.json) into the inbox folder (default: <project>/Saved/SDLiveSync; 2026-12-05 23:35:
// Designer can name another folder, written to <project>/Saved/SDLiveSync/_inbox.json, which this module follows).
// This module watches the inbox and, for every texture in an order:
//   - finds the texture in the project by the ID stored in it (package metadata "SDLiveSync.Key",
//     also written to the Asset Registry), wherever it has been moved or renamed, and reimports it
//     from the new file when the content changed ("SDLiveSync.Crc");
//   - if no texture has that ID yet, imports a new one into the order's "ue_path" (used only this first time).
// After the import the image lives inside the .uasset, so the inbox files are only a hand-off:
// deleting them never breaks or deletes anything in Unreal.
//
// 2026-12-05 21:55: next to the textures of each graph it also creates one Designer shortcut asset
// (class USDLiveSyncSourceLink, found again by the graph ID). Double-clicking it opens the graph in Designer
// (see SDLiveSyncOpenInDesigner and the "_open_in_designer.json" request read by Designer's UE Live Sync).
// 2026-12-05 22:20: the shortcut is named Shortcut_<name> (it was SBS_<name>, which the user found unclear;
// links that still have the old automatic name are renamed once) and shows the Designer logo (SDLiveSyncStyle).

#include "Modules/ModuleManager.h"
#include "SDLiveSyncOpen.h"
#include "SDLiveSyncSettings.h"
#include "SDLiveSyncSourceLink.h"
#include "SDLiveSyncStyle.h"

#include "AssetImportTask.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "AssetToolsModule.h"
#include "Containers/Ticker.h"
#include "DirectoryWatcherModule.h"
#include "Dom/JsonObject.h"
#include "Editor.h"
#include "EditorReimportHandler.h"
#include "Engine/Texture.h"
#include "FileHelpers.h"
#include "Framework/Notifications/NotificationManager.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "IAssetTools.h"
#include "IDirectoryWatcher.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "ObjectTools.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "TextureCompiler.h"
#include "UObject/MetaData.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"
#include "Widgets/Notifications/SNotificationList.h"

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include "Windows/WindowsHWrapper.h"
#include "Windows/HideWindowsPlatformTypes.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogSDLiveSync, Log, All);

// Names here start with "Open" so that they never clash with members of FSDLiveSyncModule
// (2026-12-05 22:05: a module member "PendingSince" hid the old name and the fallback fired after 0.25 s).
namespace SDLiveSyncOpenPrivate
{
	static const TCHAR* DesignerExe = TEXT("Adobe Substance 3D Designer.exe");
	static const TCHAR* RequestName = TEXT("_open_in_designer.json");
	// A request left unread this long means Designer's UE Live Sync did not pick it up: start the .sbs instead.
	static const double OpenFallbackSeconds = 4.0;
	static FString OpenRequestFile;
	static FString OpenRequestSbs;
	static double OpenRequestSince = 0.0;

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
	static BOOL CALLBACK FindDesignerWindow(HWND Window, LPARAM Param)
	{
		if (!::IsWindowVisible(Window) || ::GetWindow(Window, GW_OWNER) != nullptr)
		{
			return TRUE;
		}
		TCHAR Title[512] = {};
		::GetWindowTextW(Window, Title, 512);
		if (FCString::Strstr(Title, TEXT("Substance 3D Designer")) == nullptr)
		{
			return TRUE;
		}
		DWORD Pid = 0;
		::GetWindowThreadProcessId(Window, &Pid);
		if (!FPaths::GetCleanFilename(FPlatformProcess::GetApplicationName(Pid)).Equals(DesignerExe, ESearchCase::IgnoreCase))
		{
			return TRUE;
		}
		*reinterpret_cast<HWND*>(Param) = Window;
		return FALSE;
	}
#include "Windows/HideWindowsPlatformTypes.h"
#endif

	// The user double-clicked in UE, so UE is the foreground app and may hand the foreground to Designer.
	static void OpenBringDesignerToFront()
	{
#if PLATFORM_WINDOWS
		HWND Found = nullptr;
		::EnumWindows(&FindDesignerWindow, reinterpret_cast<LPARAM>(&Found));
		if (Found != nullptr)
		{
			if (::IsIconic(Found))
			{
				::ShowWindow(Found, SW_RESTORE);
			}
			::SetForegroundWindow(Found);
		}
		// Designer's UE Live Sync also raises its own window after opening the graph.
		::AllowSetForegroundWindow(ASFW_ANY);
#endif
	}
}

void SDLiveSyncNotify(const FString& Msg, bool bError)
{
	if (bError)
	{
		UE_LOG(LogSDLiveSync, Warning, TEXT("%s"), *Msg);
	}
	else
	{
		UE_LOG(LogSDLiveSync, Display, TEXT("%s"), *Msg);
	}
	if (!GetDefault<USDLiveSyncSettings>()->bShowNotifications && !bError)
	{
		return;
	}
	FNotificationInfo Info(FText::FromString(TEXT("SD Live Sync: ") + Msg));
	Info.ExpireDuration = bError ? 8.0f : 3.0f;
	Info.bFireAndForget = true;
	TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info);
	if (Item.IsValid())
	{
		Item->SetCompletionState(bError ? SNotificationItem::CS_Fail : SNotificationItem::CS_Success);
	}
}

void SDLiveSyncOpenInDesigner(const FString& SbsFile, const FString& Graph)
{
	using namespace SDLiveSyncOpenPrivate;
	FString Sbs = SbsFile;
	FPaths::NormalizeFilename(Sbs);
	if (Sbs.IsEmpty() || !FPaths::FileExists(Sbs))
	{
		SDLiveSyncNotify(FString::Printf(TEXT("The .sbs was not found: %s"), *Sbs), true);
		return;
	}
	const bool bRunning = FPlatformProcess::IsApplicationRunning(DesignerExe);

	// Request for Designer's UE Live Sync (it watches the same hand-off folder).
	const FString Inbox = GetDefault<USDLiveSyncSettings>()->GetInboxFullPath();
	IFileManager::Get().MakeDirectory(*Inbox, true);
	const FString RequestFile = FPaths::Combine(Inbox, RequestName);
	TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
	J->SetStringField(TEXT("sbs"), Sbs);
	J->SetStringField(TEXT("graph"), Graph);
	J->SetNumberField(TEXT("time"), static_cast<double>(FDateTime::UtcNow().ToUnixTimestamp()));
	J->SetBoolField(TEXT("launched"), !bRunning);
	FString Text;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
	FJsonSerializer::Serialize(J, Writer);
	const FString Temp = RequestFile + TEXT(".tmp");
	if (!FFileHelper::SaveStringToFile(Text, *Temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
		|| !IFileManager::Get().Move(*RequestFile, *Temp, true, true))
	{
		SDLiveSyncNotify(FString::Printf(TEXT("Could not write %s"), *RequestFile), true);
	}

	const FString Name = FPaths::GetCleanFilename(Sbs);
	if (bRunning)
	{
		OpenBringDesignerToFront();
		OpenRequestFile = RequestFile;
		OpenRequestSbs = Sbs;
		OpenRequestSince = FPlatformTime::Seconds();
		SDLiveSyncNotify(FString::Printf(TEXT("Opening %s (%s) in Substance Designer"), *Name, *Graph), false);
	}
	else
	{
		OpenRequestFile.Reset();
		FString WinPath = Sbs;
		FPaths::MakePlatformFilename(WinPath);
		FPlatformProcess::LaunchFileInDefaultExternalApplication(*WinPath);
		SDLiveSyncNotify(FString::Printf(TEXT("Starting Substance Designer with %s (%s)"), *Name, *Graph), false);
	}
}

USDLiveSyncSettings::USDLiveSyncSettings()
{
}

static const TCHAR* SDLiveSyncInboxPointerName = TEXT("_inbox.json");

FString USDLiveSyncSettings::GetDefaultInboxFullPath() const
{
	FString P = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SDLiveSync")));
	FPaths::NormalizeDirectoryName(P);
	FPaths::CollapseRelativeDirectories(P);
	return P;
}

FString USDLiveSyncSettings::GetInboxFullPath() const
{
	const FString Default = GetDefaultInboxFullPath();
	FString Text;
	if (FFileHelper::LoadFileToString(Text, *FPaths::Combine(Default, SDLiveSyncInboxPointerName)))
	{
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		FString P;
		if (FJsonSerializer::Deserialize(Reader, Root) && Root.IsValid() && Root->TryGetStringField(TEXT("inbox"), P)
			&& !P.IsEmpty() && !FPaths::IsRelative(P))
		{
			P = FPaths::ConvertRelativePathToFull(P);
			FPaths::NormalizeDirectoryName(P);
			FPaths::CollapseRelativeDirectories(P);
			return P;
		}
	}
	return Default;
}

namespace SDLiveSyncPrivate
{
	static const FName KeyTag(TEXT("SDLiveSync.Key"));
	static const FName CrcTag(TEXT("SDLiveSync.Crc"));
	static const FName SourceTag(TEXT("SDLiveSync.Source"));
	static const TCHAR* OrderSuffix = TEXT(".sdlive.json");
	static const TCHAR* LinkPrefix = TEXT("Shortcut_");   // name of the Designer shortcut: Shortcut_<name>
	static const TCHAR* OldLinkPrefix = TEXT("SBS_");     // automatic name used until 2026-12-05 22:20

	static FString JsonString(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field)
	{
		FString Out;
		if (Obj.IsValid())
		{
			Obj->TryGetStringField(Field, Out);
		}
		return Out;
	}

	// Colour outputs stay sRGB; normal maps get Normalmap compression; everything else (masks, noise,
	// roughness, height...) is linear. Applied only when the texture is first created.
	static void ApplyFirstTimeDefaults(UTexture* Tex, const FString& OutputId)
	{
		const FString Id = OutputId.ToLower();
		Tex->PreEditChange(nullptr);
		if (Id.Contains(TEXT("normal")))
		{
			Tex->CompressionSettings = TC_Normalmap;
			Tex->SRGB = false;
		}
		else if (Id.Contains(TEXT("basecolor")) || Id.Contains(TEXT("base_color")) || Id.Contains(TEXT("diffuse"))
			|| Id.Contains(TEXT("albedo")) || Id.Contains(TEXT("emissive")) || Id.Contains(TEXT("color")))
		{
			Tex->SRGB = true;
		}
		else
		{
			Tex->SRGB = false;
		}
		Tex->PostEditChange();
	}
}

class FSDLiveSyncModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		using namespace SDLiveSyncPrivate;
		SDLiveSyncStyle::Register();

		TSet<FName>& Tags = UObject::GetMetaDataTagsForAssetRegistry();
		Tags.Add(KeyTag);
		Tags.Add(CrcTag);
		Tags.Add(SourceTag);

		SettingsHandle = GetMutableDefault<USDLiveSyncSettings>()->OnSettingChanged().AddRaw(this, &FSDLiveSyncModule::OnSettingsChanged);
		TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FSDLiveSyncModule::OnTick), 0.1f);
		Rewatch();

		IAssetRegistry& AR = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		if (AR.IsLoadingAssets())
		{
			FilesLoadedHandle = AR.OnFilesLoaded().AddRaw(this, &FSDLiveSyncModule::OnFilesLoaded);
		}
		else
		{
			bScanAllPending = true;
		}
	}

	virtual void ShutdownModule() override
	{
		Unwatch();
		if (TickHandle.IsValid())
		{
			FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
		}
		if (UObjectInitialized())
		{
			if (USDLiveSyncSettings* S = GetMutableDefault<USDLiveSyncSettings>())
			{
				S->OnSettingChanged().Remove(SettingsHandle);
			}
		}
		if (FModuleManager::Get().IsModuleLoaded(TEXT("AssetRegistry")) && FilesLoadedHandle.IsValid())
		{
			FModuleManager::GetModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get().OnFilesLoaded().Remove(FilesLoadedHandle);
		}
		SDLiveSyncStyle::Unregister();
	}

private:
	void OnFilesLoaded()
	{
		bScanAllPending = true;
	}

	void OnSettingsChanged(UObject*, FPropertyChangedEvent&)
	{
		Rewatch();
		bScanAllPending = true;
	}

	void Unwatch()
	{
		if (FModuleManager::Get().IsModuleLoaded(TEXT("DirectoryWatcher")))
		{
			FDirectoryWatcherModule& DW = FModuleManager::GetModuleChecked<FDirectoryWatcherModule>(TEXT("DirectoryWatcher"));
			if (IDirectoryWatcher* W = DW.Get())
			{
				for (const TPair<FString, FDelegateHandle>& Watch : Watches)
				{
					W->UnregisterDirectoryChangedCallback_Handle(Watch.Key, Watch.Value);
				}
			}
		}
		Watches.Reset();
	}

	bool WatchDir(const FString& Dir)
	{
		IFileManager::Get().MakeDirectory(*Dir, true);
		FDirectoryWatcherModule& DW = FModuleManager::LoadModuleChecked<FDirectoryWatcherModule>(TEXT("DirectoryWatcher"));
		IDirectoryWatcher* W = DW.Get();
		FDelegateHandle Handle;
		if (W && W->RegisterDirectoryChangedCallback_Handle(Dir, IDirectoryWatcher::FDirectoryChanged::CreateRaw(this, &FSDLiveSyncModule::OnDirectoryChanged), Handle, 0))
		{
			Watches.Add(TPair<FString, FDelegateHandle>(Dir, Handle));
			return true;
		}
		UE_LOG(LogSDLiveSync, Error, TEXT("Could not watch the folder: %s"), *Dir);
		return false;
	}

	void Rewatch()
	{
		Unwatch();
		const USDLiveSyncSettings* S = GetDefault<USDLiveSyncSettings>();
		if (!S->bEnabled)
		{
			UE_LOG(LogSDLiveSync, Display, TEXT("Receiving is off (Editor Preferences > Plugins > SD Live Sync)."));
			return;
		}
		// The default folder is always watched (Designer's _inbox.json appears there); the inbox too if it is elsewhere.
		const FString Default = S->GetDefaultInboxFullPath();
		const FString Dir = S->GetInboxFullPath();
		WatchDir(Default);
		if (!FPaths::IsSamePath(Dir, Default))
		{
			WatchDir(Dir);
		}
		InboxInUse = Dir;
		GetMutableDefault<USDLiveSyncSettings>()->InboxDirectoryInUse = Dir;
		UE_LOG(LogSDLiveSync, Display, TEXT("Watching the inbox: %s%s"), *Dir,
			FPaths::IsSamePath(Dir, Default) ? TEXT(" (default)") : *FString::Printf(TEXT(" (set in Designer; pointer in %s)"), *Default));
	}

	void OnDirectoryChanged(const TArray<FFileChangeData>& Changes)
	{
		for (const FFileChangeData& C : Changes)
		{
			if (FPaths::GetCleanFilename(C.Filename) == SDLiveSyncInboxPointerName)
			{
				bInboxChanged = true; // Designer chose another inbox (or went back to the default): rewatch on the next tick
				continue;
			}
			if (C.Action == FFileChangeData::FCA_Removed || !C.Filename.EndsWith(SDLiveSyncPrivate::OrderSuffix))
			{
				continue;
			}
			FString Full = FPaths::ConvertRelativePathToFull(C.Filename);
			FPaths::NormalizeFilename(Full);
			Pending.Add(Full);
			PendingSince = FPlatformTime::Seconds();
		}
	}

	bool OnTick(float)
	{
		const USDLiveSyncSettings* S = GetDefault<USDLiveSyncSettings>();
		if (!S->bEnabled)
		{
			Pending.Reset();
			bScanAllPending = false;
			return true;
		}
		if (bInboxChanged)
		{
			bInboxChanged = false;
			const FString Before = InboxInUse;
			Rewatch();
			if (!FPaths::IsSamePath(Before, InboxInUse))
			{
				Notify(FString::Printf(TEXT("SD Live Sync inbox: %s"), *InboxInUse), false);
				bScanAllPending = true;
			}
		}
		if (GEditor == nullptr || GEditor->PlayWorld != nullptr || UE::IsSavingPackage() || bWorking)
		{
			return true; // try again on a later tick
		}
		CheckPendingOpen();
		if (bScanAllPending)
		{
			bScanAllPending = false;
			ScanAll();
		}
		if (Pending.Num() > 0 && FPlatformTime::Seconds() - PendingSince > 0.3)
		{
			TArray<FString> Files = Pending.Array();
			Pending.Reset();
			for (const FString& F : Files)
			{
				ProcessOrder(F);
			}
		}
		return true;
	}

	void ScanAll()
	{
		const FString Dir = GetDefault<USDLiveSyncSettings>()->GetInboxFullPath();
		TArray<FString> Files;
		IFileManager::Get().FindFilesRecursive(Files, *Dir, TEXT("*.sdlive.json"), true, false);
		UE_LOG(LogSDLiveSync, Display, TEXT("Checking %d order(s) in %s"), Files.Num(), *Dir);
		for (const FString& F : Files)
		{
			ProcessOrder(F);
		}
	}

	UTexture* FindByKey(const FString& Key)
	{
		using namespace SDLiveSyncPrivate;
		if (const FSoftObjectPath* Known = KnownKeys.Find(Key))
		{
			if (UTexture* T = Cast<UTexture>(Known->TryLoad()))
			{
				if (T->GetPackage()->GetMetaData().GetValue(T, KeyTag) == Key)
				{
					return T;
				}
			}
			KnownKeys.Remove(Key);
		}
		IAssetRegistry& AR = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		FARFilter Filter;
		Filter.TagsAndValues.Add(KeyTag, Key);
		TArray<FAssetData> Found;
		AR.GetAssets(Filter, Found);
		for (const FAssetData& A : Found)
		{
			if (UTexture* T = Cast<UTexture>(A.GetAsset()))
			{
				if (T->GetPackage()->GetMetaData().GetValue(T, KeyTag) == Key)
				{
					KnownKeys.Add(Key, FSoftObjectPath(T));
					return T;
				}
			}
		}
		return nullptr;
	}

	void Notify(const FString& Msg, bool bError)
	{
		SDLiveSyncNotify(Msg, bError);
	}

	// Designer did not take the open request in time (its UE Live Sync is not loaded, or it watches another
	// folder): remove the request and start the .sbs with its default application instead.
	// (Checked 2026-12-05 22:05: with Designer already running, this hands the .sbs to that same Designer, which
	// opens the graph; no second Designer is started.)
	void CheckPendingOpen()
	{
		using namespace SDLiveSyncOpenPrivate;
		if (OpenRequestFile.IsEmpty() || FPlatformTime::Seconds() - OpenRequestSince < OpenFallbackSeconds)
		{
			return;
		}
		const FString File = OpenRequestFile;
		const FString Sbs = OpenRequestSbs;
		OpenRequestFile.Reset();
		if (!FPaths::FileExists(File))
		{
			return; // Designer took it
		}
		IFileManager::Get().Delete(*File, false, true, true);
		FString WinPath = Sbs;
		FPaths::MakePlatformFilename(WinPath);
		FPlatformProcess::LaunchFileInDefaultExternalApplication(*WinPath);
		OpenBringDesignerToFront();
		Notify(FString::Printf(TEXT("Designer did not answer the request, so %s was opened with its default application."), *FPaths::GetCleanFilename(Sbs)), true);
	}

	USDLiveSyncSourceLink* FindLink(const FString& GraphId)
	{
		if (const FSoftObjectPath* Known = KnownLinks.Find(GraphId))
		{
			if (USDLiveSyncSourceLink* L = Cast<USDLiveSyncSourceLink>(Known->TryLoad()))
			{
				if (L->GraphId == GraphId)
				{
					return L;
				}
			}
			KnownLinks.Remove(GraphId);
		}
		IAssetRegistry& AR = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		FARFilter Filter;
		Filter.ClassPaths.Add(USDLiveSyncSourceLink::StaticClass()->GetClassPathName());
		Filter.TagsAndValues.Add(GET_MEMBER_NAME_CHECKED(USDLiveSyncSourceLink, GraphId), GraphId);
		TArray<FAssetData> Found;
		AR.GetAssets(Filter, Found);
		for (const FAssetData& A : Found)
		{
			if (USDLiveSyncSourceLink* L = Cast<USDLiveSyncSourceLink>(A.GetAsset()))
			{
				if (L->GraphId == GraphId)
				{
					KnownLinks.Add(GraphId, FSoftObjectPath(L));
					return L;
				}
			}
		}
		return nullptr;
	}

	// A shortcut that still has the old automatic name SBS_<name> is renamed once to Shortcut_<name> in the same
	// folder. Names the user gave are left alone. RenameAssets saves the renamed asset itself and, as nothing
	// references the shortcut, leaves no redirector.
	void RenameOldLink(USDLiveSyncSourceLink* L, TArray<UPackage*>& ToSave)
	{
		using namespace SDLiveSyncPrivate;
		const FString OldName = L->GetName();
		if (!OldName.StartsWith(OldLinkPrefix, ESearchCase::CaseSensitive))
		{
			return;
		}
		const FString NewName = ObjectTools::SanitizeObjectName(LinkPrefix + OldName.RightChop(FCString::Strlen(OldLinkPrefix)));
		const FString Folder = FPackageName::GetLongPackagePath(L->GetPackage()->GetName());
		const FString NewPackage = Folder / NewName;
		if (FPackageName::DoesPackageExist(NewPackage) || FindPackage(nullptr, *NewPackage) != nullptr)
		{
			Notify(FString::Printf(TEXT("%s already exists, so %s was not renamed."), *NewPackage, *OldName), true);
			return;
		}
		const FString OldPackage = L->GetPackage()->GetName();
		ToSave.Remove(L->GetPackage());
		IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		TArray<FAssetRenameData> Renames;
		Renames.Add(FAssetRenameData(TWeakObjectPtr<UObject>(L), Folder, NewName));
		if (!AssetTools.RenameAssets(Renames))
		{
			Notify(FString::Printf(TEXT("Could not rename %s to %s"), *OldName, *NewName), true);
			if (L->GetPackage()->IsDirty())
			{
				ToSave.AddUnique(L->GetPackage());
			}
			return;
		}
		KnownLinks.Add(L->GraphId, FSoftObjectPath(L));
		if (L->GetPackage()->IsDirty())
		{
			ToSave.AddUnique(L->GetPackage());
		}
		Notify(FString::Printf(TEXT("Renamed the Designer shortcut %s to %s"), *OldPackage, *NewPackage), false);
	}

	// One .sbs link per graph. Made next to the graph's textures the first time; afterwards found by the graph ID
	// (so it can be moved or renamed freely) and only its .sbs path / graph name are kept up to date.
	void EnsureLink(const TSharedPtr<FJsonObject>& Root, UTexture* AnyTex, TArray<UPackage*>& ToSave, TArray<FString>& Created)
	{
		using namespace SDLiveSyncPrivate;
		const FString GraphId = JsonString(Root, TEXT("id"));
		const FString Sbs = JsonString(Root, TEXT("sbs"));
		const FString Graph = JsonString(Root, TEXT("graph"));
		if (GraphId.IsEmpty() || Sbs.IsEmpty())
		{
			return;
		}
		if (USDLiveSyncSourceLink* L = FindLink(GraphId))
		{
			if (L->SbsFile != Sbs || L->Graph != Graph)
			{
				L->Modify();
				L->SbsFile = Sbs;
				L->Graph = Graph;
				L->MarkPackageDirty();
				ToSave.AddUnique(L->GetPackage());
			}
			RenameOldLink(L, ToSave);
			return;
		}
		if (AnyTex == nullptr)
		{
			return;
		}
		FString Name = JsonString(Root, TEXT("name"));
		if (Name.IsEmpty())
		{
			Name = Graph;
		}
		const FString AssetName = ObjectTools::SanitizeObjectName(LinkPrefix + Name);
		const FString Folder = FPackageName::GetLongPackagePath(AnyTex->GetPackage()->GetName());
		const FString PackageName = Folder / AssetName;
		if (FPackageName::DoesPackageExist(PackageName) || FindPackage(nullptr, *PackageName) != nullptr)
		{
			Notify(FString::Printf(TEXT("%s already exists and is not the Designer shortcut of this graph. No shortcut was made."), *PackageName), true);
			return;
		}
		UPackage* Pkg = CreatePackage(*PackageName);
		USDLiveSyncSourceLink* L = NewObject<USDLiveSyncSourceLink>(Pkg, FName(*AssetName), RF_Public | RF_Standalone | RF_Transactional);
		L->SbsFile = Sbs;
		L->Graph = Graph;
		L->GraphId = GraphId;
		FAssetRegistryModule::AssetCreated(L);
		L->MarkPackageDirty();
		KnownLinks.Add(GraphId, FSoftObjectPath(L));
		ToSave.AddUnique(Pkg);
		Created.Add(PackageName);
	}

	void ProcessOrder(const FString& OrderFile)
	{
		using namespace SDLiveSyncPrivate;
		TGuardValue<bool> Guard(bWorking, true);

		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *OrderFile))
		{
			Notify(FString::Printf(TEXT("Could not read %s"), *FPaths::GetCleanFilename(OrderFile)), true);
			return;
		}
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
		{
			Notify(FString::Printf(TEXT("%s is not valid JSON"), *FPaths::GetCleanFilename(OrderFile)), true);
			return;
		}

		FString UEPath = JsonString(Root, TEXT("ue_path"));
		UEPath.TrimStartAndEndInline();
		while (UEPath.Len() > 1 && UEPath.EndsWith(TEXT("/")))
		{
			UEPath.LeftChopInline(1);
		}
		const FString Source = JsonString(Root, TEXT("sbs")) + TEXT(" | ") + JsonString(Root, TEXT("graph"));
		const TArray<TSharedPtr<FJsonValue>>* Textures = nullptr;
		if (!Root->TryGetArrayField(TEXT("textures"), Textures) || Textures == nullptr)
		{
			return;
		}

		const bool bSave = GetDefault<USDLiveSyncSettings>()->bSaveAfterUpdate;
		const FString Dir = FPaths::GetPath(OrderFile);
		TArray<UPackage*> ToSave;
		TArray<FString> Created, Updated;
		UTexture* AnyTex = nullptr; // where the .sbs link goes the first time
		TArray<UTexture*> Built;    // textures (re)imported now: wait for their build before saving

		for (const TSharedPtr<FJsonValue>& V : *Textures)
		{
			const TSharedPtr<FJsonObject> T = V.IsValid() ? V->AsObject() : nullptr;
			const FString Key = JsonString(T, TEXT("key"));
			const FString FileName = JsonString(T, TEXT("file"));
			const FString AssetName = JsonString(T, TEXT("asset"));
			const FString Crc = JsonString(T, TEXT("crc"));
			const FString OutputId = JsonString(T, TEXT("output"));
			if (Key.IsEmpty() || FileName.IsEmpty())
			{
				continue;
			}
			const FString File = FPaths::Combine(Dir, FileName);
			if (!FPaths::FileExists(File))
			{
				Notify(FString::Printf(TEXT("%s was not found next to the order"), *FileName), true);
				continue;
			}

			UTexture* Tex = FindByKey(Key);
			if (Tex)
			{
				if (AnyTex == nullptr)
				{
					AnyTex = Tex;
				}
				if (!Crc.IsEmpty() && Tex->GetPackage()->GetMetaData().GetValue(Tex, CrcTag) == Crc)
				{
					continue; // same content as last time
				}
				FReimportManager::Instance()->UpdateReimportPaths(Tex, { File });
				if (!FReimportManager::Instance()->Reimport(Tex, false /*ask for new file*/, false /*notification*/))
				{
					Notify(FString::Printf(TEXT("Could not update %s from %s"), *Tex->GetName(), *FileName), true);
					continue;
				}
				Updated.Add(Tex->GetName());
				Built.Add(Tex);
			}
			else
			{
				if (!UEPath.StartsWith(TEXT("/")) || AssetName.IsEmpty())
				{
					Notify(FString::Printf(TEXT("%s: no valid UE location (ue_path \"%s\")"), *FileName, *UEPath), true);
					continue;
				}
				const FString PackageName = UEPath / AssetName;
				if (FPackageName::DoesPackageExist(PackageName) || FindPackage(nullptr, *PackageName) != nullptr)
				{
					Notify(FString::Printf(TEXT("%s already exists and was not made by SD Live Sync. It was not overwritten."), *PackageName), true);
					continue;
				}
				UAssetImportTask* Task = NewObject<UAssetImportTask>();
				Task->Filename = File;
				Task->DestinationPath = UEPath;
				Task->DestinationName = AssetName;
				Task->bAutomated = true;
				Task->bSave = false;
				Task->bReplaceExisting = false;
				IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
				AssetTools.ImportAssetTasks({ Task });
				for (UObject* O : Task->GetObjects())
				{
					Tex = Cast<UTexture>(O);
					if (Tex)
					{
						break;
					}
				}
				if (!Tex)
				{
					Notify(FString::Printf(TEXT("Could not import %s into %s"), *FileName, *UEPath), true);
					continue;
				}
				ApplyFirstTimeDefaults(Tex, OutputId);
				Created.Add(PackageName);
				Built.Add(Tex);
				if (AnyTex == nullptr)
				{
					AnyTex = Tex;
				}
			}

			FMetaData& MD = Tex->GetPackage()->GetMetaData();
			MD.SetValue(Tex, KeyTag, *Key);
			MD.SetValue(Tex, CrcTag, *Crc);
			MD.SetValue(Tex, SourceTag, *Source);
			Tex->MarkPackageDirty();
			KnownKeys.Add(Key, FSoftObjectPath(Tex));
			ToSave.AddUnique(Tex->GetPackage());
		}

		EnsureLink(Root, AnyTex, ToSave, Created);

		if (bSave && ToSave.Num() > 0)
		{
			// 2026-12-05 22:30: the texture is built asynchronously after the reimport. Saving at once stored a
			// thumbnail made before the build had finished (T_Moved_basecolor showed black in the Content Browser
			// although the texture was dark red), so wait for the build of these textures first.
			if (Built.Num() > 0)
			{
				FTextureCompilingManager::Get().FinishCompilation(Built);
			}
			FEditorFileUtils::PromptForCheckoutAndSave(ToSave, false /*check dirty*/, false /*prompt*/);
		}
		if (Created.Num() > 0)
		{
			Notify(FString::Printf(TEXT("Created %s"), *FString::Join(Created, TEXT(", "))), false);
		}
		if (Updated.Num() > 0)
		{
			Notify(FString::Printf(TEXT("Updated %s"), *FString::Join(Updated, TEXT(", "))), false);
		}
	}

	TArray<TPair<FString, FDelegateHandle>> Watches;   // watched folders (default folder, and the inbox if elsewhere)
	FString InboxInUse;
	bool bInboxChanged = false;
	FTSTicker::FDelegateHandle TickHandle;
	FDelegateHandle SettingsHandle;
	FDelegateHandle FilesLoadedHandle;
	TSet<FString> Pending;
	double PendingSince = 0.0;
	bool bScanAllPending = false;
	bool bWorking = false;
	TMap<FString, FSoftObjectPath> KnownKeys;
	TMap<FString, FSoftObjectPath> KnownLinks;
};

IMPLEMENT_MODULE(FSDLiveSyncModule, SDLiveSync)
