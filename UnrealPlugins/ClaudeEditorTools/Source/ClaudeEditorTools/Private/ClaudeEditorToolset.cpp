#include "ClaudeEditorToolset.h"

#include "Editor.h"
#include "Editor/Transactor.h"
#include "FileHelpers.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"
#include "Misc/StringOutputDevice.h"
#include "Kismet/KismetSystemLibrary.h"
#include "UVEditorSubsystem.h"
#include "Exporters/Exporter.h"
#include "UnrealExporter.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ClaudeEditorToolset)

TArray<FString> UClaudeEditorToolset::GetUndoHistory(int32 MaxEntries)
{
	TArray<FString> Result;
	if (!GEditor || !GEditor->Trans)
	{
		return Result;
	}
	const int32 Len = GEditor->Trans->GetQueueLength();
	const int32 UndoneCount = GEditor->Trans->GetUndoCount();
	const int32 Start = FMath::Max(0, Len - FMath::Max(1, MaxEntries));
	for (int32 i = Start; i < Len; ++i)
	{
		if (const FTransaction* T = GEditor->Trans->GetTransaction(i))
		{
			const bool bUndone = i >= Len - UndoneCount;
			Result.Add((bUndone ? FString(TEXT("[undone] ")) : FString()) + T->GetTitle().ToString());
		}
	}
	return Result;
}

TArray<FString> UClaudeEditorToolset::Undo(int32 Count)
{
	TArray<FString> Result;
	if (!GEditor || !GEditor->Trans)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("Editor transaction buffer is not available"));
		return Result;
	}
	for (int32 i = 0; i < Count; ++i)
	{
		const FTransactionContext Ctx = GEditor->Trans->GetUndoContext(true);
		if (!GEditor->UndoTransaction())
		{
			break;
		}
		Result.Add(Ctx.Title.ToString());
	}
	return Result;
}

int32 UClaudeEditorToolset::Redo(int32 Count)
{
	int32 Done = 0;
	if (!GEditor)
	{
		return Done;
	}
	for (int32 i = 0; i < Count; ++i)
	{
		if (!GEditor->RedoTransaction())
		{
			break;
		}
		++Done;
	}
	return Done;
}

TArray<FString> UClaudeEditorToolset::GetDirtyPackages()
{
	TArray<FString> Result;
	TArray<UPackage*> Packages;
	FEditorFileUtils::GetDirtyWorldPackages(Packages);
	FEditorFileUtils::GetDirtyContentPackages(Packages);
	for (UPackage* Package : Packages)
	{
		if (Package)
		{
			Result.AddUnique(Package->GetName());
		}
	}
	return Result;
}

FString UClaudeEditorToolset::ExecuteConsoleCommand(const FString& Command)
{
	if (!GEditor)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("GEditor is null"));
		return FString();
	}
	FStringOutputDevice Output;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	const bool bHandled = GEditor->Exec(World, *Command, Output);
	if (!bHandled && Output.IsEmpty())
	{
		return TEXT("(command not recognized or produced no output)");
	}
	return Output;
}

FString UClaudeEditorToolset::ReloadCurrentLevelDiscardingChanges()
{
	if (!GEditor)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("GEditor is null"));
		return FString();
	}
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!World)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("No editor world is loaded"));
		return FString();
	}
	const FString LevelPackage = World->GetOutermost()->GetName();
	if (!FPackageName::DoesPackageExist(LevelPackage))
	{
		UKismetSystemLibrary::RaiseScriptError(FString::Printf(TEXT("Level %s has never been saved; nothing to reload"), *LevelPackage));
		return FString();
	}

	// Clear dirty flags on every world package (main level, sublevels, external actors)
	// so that loading does not ask to save, then reload the level from disk.
	TArray<UPackage*> DirtyWorldPackages;
	FEditorFileUtils::GetDirtyWorldPackages(DirtyWorldPackages);
	for (UPackage* Package : DirtyWorldPackages)
	{
		if (Package)
		{
			Package->SetDirtyFlag(false);
		}
	}
	GEditor->ResetTransaction(NSLOCTEXT("ClaudeEditorToolset", "ReloadLevel", "Reload level discarding changes"));

	if (!FEditorFileUtils::LoadMap(LevelPackage, false, true))
	{
		UKismetSystemLibrary::RaiseScriptError(FString::Printf(TEXT("LoadMap failed for %s"), *LevelPackage));
		return FString();
	}
	return LevelPackage;
}

FString UClaudeEditorToolset::OpenUVEditor(const TArray<FString>& AssetPaths)
{
	if (!GEditor)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("GEditor is null"));
		return FString();
	}
	UUVEditorSubsystem* UVSubsystem = GEditor->GetEditorSubsystem<UUVEditorSubsystem>();
	if (!UVSubsystem)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("UVEditorSubsystem not found (is the UV Editor plugin enabled?)"));
		return FString();
	}
	TArray<UObject*> Objects;
	FString Report;
	for (const FString& Path : AssetPaths)
	{
		UObject* Obj = LoadObject<UObject>(nullptr, *Path);
		if (!Obj && !Path.Contains(TEXT(".")))
		{
			const FString Name = FPackageName::GetShortName(Path);
			Obj = LoadObject<UObject>(nullptr, *(Path + TEXT(".") + Name));
		}
		Report += FString::Printf(TEXT("%s: %s\n"), *Path, Obj ? *Obj->GetClass()->GetName() : TEXT("NOT FOUND"));
		if (Obj)
		{
			Objects.Add(Obj);
		}
	}
	if (Objects.Num() == 0)
	{
		return Report + TEXT("No assets loaded.");
	}
	if (!UVSubsystem->AreObjectsValidTargets(Objects))
	{
		return Report + TEXT("UV Editor rejected these assets (not valid targets).");
	}
	TArray<TObjectPtr<UObject>> ToEdit;
	for (UObject* Obj : Objects)
	{
		ToEdit.Add(Obj);
	}
	UVSubsystem->StartUVEditor(ToEdit);
	return Report + TEXT("UV Editor opened.");
}

FString UClaudeEditorToolset::ExportObjectAsText(const FString& ObjectPath)
{
	UObject* Obj = FindObject<UObject>(nullptr, *ObjectPath);
	if (!Obj)
	{
		Obj = LoadObject<UObject>(nullptr, *ObjectPath);
	}
	if (!Obj)
	{
		UKismetSystemLibrary::RaiseScriptError(FString::Printf(TEXT("Object not found: %s"), *ObjectPath));
		return FString();
	}
	FStringOutputDevice Ar;
	const FExportObjectInnerContext Context;
	UExporter::ExportToOutputDevice(&Context, Obj, nullptr, Ar, TEXT("copy"), 0, PPF_ExportsNotFullyQualified | PPF_Copy | PPF_Delimited, false, Obj->GetOuter());
	return FString(Ar);
}

FString UClaudeEditorToolset::AddSkeletalMeshSocket(const FString& MeshPath, const FString& SocketName, const FString& BoneName, FVector RelativeLocation, FRotator RelativeRotation)
{
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *MeshPath);
	if (!Mesh && !MeshPath.Contains(TEXT(".")))
	{
		Mesh = LoadObject<USkeletalMesh>(nullptr, *(MeshPath + TEXT(".") + FPackageName::GetShortName(MeshPath)));
	}
	if (!Mesh)
	{
		UKismetSystemLibrary::RaiseScriptError(FString::Printf(TEXT("Skeletal mesh not found: %s"), *MeshPath));
		return FString();
	}
	if (Mesh->GetRefSkeleton().FindBoneIndex(FName(*BoneName)) == INDEX_NONE)
	{
		UKismetSystemLibrary::RaiseScriptError(FString::Printf(TEXT("Bone not found: %s"), *BoneName));
		return FString();
	}
	Mesh->Modify();
	USkeletalMeshSocket* Socket = Mesh->FindSocket(FName(*SocketName));
	const bool bNew = (Socket == nullptr);
	if (bNew)
	{
		Socket = NewObject<USkeletalMeshSocket>(Mesh, NAME_None, RF_Transactional);
		Socket->SocketName = FName(*SocketName);
	}
	Socket->Modify();
	Socket->BoneName = FName(*BoneName);
	Socket->RelativeLocation = RelativeLocation;
	Socket->RelativeRotation = RelativeRotation;
	if (bNew)
	{
		Mesh->AddSocket(Socket, false);
	}
	Mesh->MarkPackageDirty();
	return FString::Printf(TEXT("%s socket '%s' on bone '%s' loc=%s rot=%s"), bNew ? TEXT("Added") : TEXT("Updated"),
		*Socket->SocketName.ToString(), *Socket->BoneName.ToString(), *Socket->RelativeLocation.ToString(), *Socket->RelativeRotation.ToString());
}
