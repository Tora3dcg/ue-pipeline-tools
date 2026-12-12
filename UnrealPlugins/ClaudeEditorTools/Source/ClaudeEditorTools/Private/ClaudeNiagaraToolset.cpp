#include "ClaudeNiagaraToolset.h"

#include "NiagaraSystem.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraComponent.h"
#include "Kismet/KismetSystemLibrary.h"
#include "ScopedTransaction.h"
#include "NiagaraScript.h"
#include "NiagaraScriptSource.h"
#include "NiagaraGraph.h"
#include "NiagaraNodeOutput.h"
#include "NiagaraNodeFunctionCall.h"
#include "NiagaraSystemInstance.h"
#include "NiagaraSystemInstanceController.h"
#include "NiagaraEmitterInstance.h"
#include "NiagaraDataSet.h"
#include "Materials/MaterialExpression.h"
#include "Materials/MaterialExpressionParameter.h"
#include "MaterialExpressionIO.h"
#include "NiagaraSystemEditorData.h"
#include "NiagaraOverviewNode.h"
#include "EdGraphNode_Comment.h"
#include "EdGraph/EdGraph.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ClaudeNiagaraToolset)

#define LOCTEXT_NAMESPACE "ClaudeNiagaraToolset"

namespace ClaudeNiagaraToolsetPrivate
{
	static bool IsPrivateInOtherPackage(const UObject* Parent, const UObject* Owner)
	{
		return Parent && Owner && Parent->GetOutermost() != Owner->GetOutermost() && !Parent->HasAnyFlags(RF_Public);
	}
}

TArray<FClaudeEmitterParentInfo> UClaudeNiagaraToolset::GetEmitterParents(UNiagaraSystem* System)
{
	TArray<FClaudeEmitterParentInfo> Result;
	if (!System)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("System was null"));
		return Result;
	}
	for (const FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
	{
		FClaudeEmitterParentInfo Info;
		Info.EmitterName = Handle.GetName().ToString();
		if (FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData())
		{
			const FVersionedNiagaraEmitter Parent = Data->GetParent();
			if (Parent.Emitter)
			{
				Info.ParentPath = Parent.Emitter->GetPathName();
				Info.bParentIsPrivateInOtherPackage = ClaudeNiagaraToolsetPrivate::IsPrivateInOtherPackage(Parent.Emitter, System);
			}
		}
		Result.Add(Info);
	}
	return Result;
}

TArray<FString> UClaudeNiagaraToolset::RemoveParentEmitters(UNiagaraSystem* System, const TArray<FString>& EmitterNames, bool bOnlyPrivateParents)
{
	TArray<FString> Removed;
	if (!System)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("System was null"));
		return Removed;
	}

	TArray<FString> Missing = EmitterNames;
	FScopedTransaction Transaction(LOCTEXT("RemoveParents", "Remove Parent Emitters (Claude)"));
	System->Modify();

	for (const FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
	{
		const FString Name = Handle.GetName().ToString();
		if (EmitterNames.Num() > 0 && !EmitterNames.Contains(Name))
		{
			continue;
		}
		Missing.Remove(Name);

		FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData();
		UNiagaraEmitter* Emitter = Handle.GetInstance().Emitter;
		if (!Data || !Emitter)
		{
			continue;
		}
		const FVersionedNiagaraEmitter Parent = Data->GetParent();
		if (!Parent.Emitter)
		{
			continue;
		}
		if (bOnlyPrivateParents && !ClaudeNiagaraToolsetPrivate::IsPrivateInOtherPackage(Parent.Emitter, System))
		{
			continue;
		}
		Emitter->Modify();
		Data->RemoveParent();
		Removed.Add(Name);
	}

	if (Missing.Num() > 0)
	{
		UKismetSystemLibrary::RaiseScriptError(FString::Printf(TEXT("Emitters not found: %s"), *FString::Join(Missing, TEXT(", "))));
	}

	if (Removed.Num() > 0)
	{
		System->MarkPackageDirty();
		System->RequestCompile(false);
	}
	return Removed;
}

float UClaudeNiagaraToolset::SeekComponentToAge(UNiagaraComponent* Component, float Age, float StepSeconds)
{
	if (!Component)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("Component was null"));
		return 0.0f;
	}
	const float Step = StepSeconds > 0.0f ? StepSeconds : (1.0f / 60.0f);
	Component->SetPaused(false);
	Component->SetAgeUpdateMode(ENiagaraAgeUpdateMode::TickDeltaTime);
	// ResetSystem() can be deferred to the next tick, which leaves old particles alive while we advance.
	// Tear the instance down and rebuild it synchronously instead.
	Component->DeactivateImmediate();
	Component->ReinitializeSystem();
	Component->Activate(true);
	if (Age > 0.0f)
	{
		Component->AdvanceSimulationByTime(Age, Step);
	}
	Component->SetPaused(true);
	Component->MarkRenderStateDirty();
	return Age;
}

namespace ClaudeNiagaraToolsetPrivate
{
	static FString DescribePin(const UEdGraphPin* Pin)
	{
		if (Pin->LinkedTo.Num() > 0 && Pin->LinkedTo[0])
		{
			const UEdGraphNode* Src = Pin->LinkedTo[0]->GetOwningNode();
			FString Title = Src ? Src->GetNodeTitle(ENodeTitleType::ListView).ToString() : TEXT("?");
			Title.ReplaceInline(TEXT("\n"), TEXT(" "));
			return FString::Printf(TEXT("<%s:%s>"), *Title, *Pin->LinkedTo[0]->PinName.ToString());
		}
		return Pin->DefaultValue;
	}

	static void CollectModules(UNiagaraNode* Node, TArray<UNiagaraNodeFunctionCall*>& OutModules, TSet<UNiagaraNode*>& Visited)
	{
		if (!Node || Visited.Contains(Node))
		{
			return;
		}
		Visited.Add(Node);
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin->Direction != EGPD_Input)
			{
				continue;
			}
			for (UEdGraphPin* Linked : Pin->LinkedTo)
			{
				if (Linked)
				{
					CollectModules(Cast<UNiagaraNode>(Linked->GetOwningNode()), OutModules, Visited);
				}
			}
		}
		// Post-order: upstream modules first, so the list follows the stack order.
		if (UNiagaraNodeFunctionCall* Call = Cast<UNiagaraNodeFunctionCall>(Node))
		{
			OutModules.Add(Call);

		}
	}
}

TArray<FClaudeEventHandlerInfo> UClaudeNiagaraToolset::GetEventHandlers(UNiagaraSystem* System)
{
	using namespace ClaudeNiagaraToolsetPrivate;
	TArray<FClaudeEventHandlerInfo> Result;
	if (!System)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("System was null"));
		return Result;
	}

	TMap<FGuid, FString> IdToName;
	for (const FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
	{
		IdToName.Add(Handle.GetId(), Handle.GetName().ToString());

	}

	for (const FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
	{
		const FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData();
		if (!Data)
		{
			continue;
		}
		for (const FNiagaraEventScriptProperties& Props : Data->GetEventHandlers())
		{
			FClaudeEventHandlerInfo Info;
			Info.EmitterName = Handle.GetName().ToString();
			Info.SourceEmitterId = Props.SourceEmitterID.ToString();
			if (const FString* Name = IdToName.Find(Props.SourceEmitterID))
			{
				Info.SourceEmitterName = *Name;
			}
			Info.SourceEventName = Props.SourceEventName.ToString();
			Info.ExecutionMode = StaticEnum<EScriptExecutionMode>()->GetNameStringByValue((int64)Props.ExecutionMode);
			Info.SpawnNumber = Props.SpawnNumber;
			Info.MaxEventsPerFrame = Props.MaxEventsPerFrame;
			Info.bRandomSpawnNumber = Props.bRandomSpawnNumber;
			Info.MinSpawnNumber = Props.MinSpawnNumber;
			Info.bUpdateAttributeInitialValues = Props.UpdateAttributeInitialValues;

			UNiagaraScript* Script = Props.Script;
			UNiagaraScriptSource* Source = Script ? Cast<UNiagaraScriptSource>(Script->GetLatestSource()) : nullptr;
			UNiagaraGraph* Graph = Source ? Source->NodeGraph : nullptr;
			UNiagaraNodeOutput* Output = nullptr;
			if (Graph)
			{
				for (UEdGraphNode* GraphNode : Graph->Nodes)
				{
					UNiagaraNodeOutput* Candidate = Cast<UNiagaraNodeOutput>(GraphNode);
					if (Candidate && Candidate->GetUsage() == ENiagaraScriptUsage::ParticleEventScript && Candidate->GetUsageId() == Script->GetUsageId())
					{
						Output = Candidate;
						break;
					}
				}
			}
			if (Output)
			{
				TArray<UNiagaraNodeFunctionCall*> Modules;
				TSet<UNiagaraNode*> Visited;
				CollectModules(Output, Modules, Visited);
				for (UNiagaraNodeFunctionCall* Call : Modules)
				{
					TArray<FString> Inputs;
					// Overridden inputs live on the ParameterMapSet override node feeding the module.
					for (UEdGraphPin* Pin : Call->Pins)
					{
						if (Pin->Direction != EGPD_Input)
						{
							continue;
						}
						for (UEdGraphPin* Linked : Pin->LinkedTo)
						{
							UEdGraphNode* Override = Linked ? Linked->GetOwningNode() : nullptr;
							if (!Override || Override->GetClass()->GetName() != TEXT("NiagaraNodeParameterMapSet"))
							{
								continue;
							}
							for (UEdGraphPin* OPin : Override->Pins)
							{
								const FString PinName = OPin->PinName.ToString();
								if (OPin->Direction == EGPD_Input && PinName.Contains(Call->GetFunctionName()))
								{
									Inputs.Add(FString::Printf(TEXT("%s=%s"), *PinName, *DescribePin(OPin)));
								}
							}
						}
					}
					const FString ScriptPath = Call->FunctionScript ? Call->FunctionScript->GetPathName() : FString(TEXT("(none)"));
					FString Line = FString::Printf(TEXT("%s [%s]%s {%s}"), *Call->GetFunctionName(), *ScriptPath,
						Call->IsNodeEnabled() ? TEXT("") : TEXT(" (DISABLED)"), *FString::Join(Inputs, TEXT(", ")));
					Info.Modules.Add(Line);
				}
			}
			else
			{
				Info.Modules.Add(TEXT("(event script graph not found)"));
			}
			Result.Add(Info);
		}
	}
	return Result;
}

TArray<FString> UClaudeNiagaraToolset::DumpParticleAttributes(UNiagaraComponent* Component, const FString& EmitterName, const TArray<FString>& AttributeNames, int32 MaxParticles)
{
	TArray<FString> Lines;
	if (!Component)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("Component was null"));
		return Lines;
	}
	FNiagaraSystemInstanceControllerPtr Controller = Component->GetSystemInstanceController();
	FNiagaraSystemInstance* Instance = Controller.IsValid() ? Controller->GetSystemInstance_Unsafe() : nullptr;
	if (!Instance)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("Component has no active system instance"));
		return Lines;
	}

	bool bFound = false;
	for (const FNiagaraEmitterInstanceRef& EmitterRef : Instance->GetEmitters())
	{
		FNiagaraEmitterInstance& Emitter = EmitterRef.Get();
		const FString Name = Emitter.GetEmitterHandle().GetName().ToString();
		if (!EmitterName.IsEmpty() && Name != EmitterName)
		{
			continue;
		}
		bFound = true;
		const FNiagaraDataSet& DataSet = Emitter.GetParticleData();
		const FNiagaraDataSetCompiledData& Compiled = DataSet.GetCompiledData();
		const FNiagaraDataBuffer* Buffer = DataSet.GetCurrentData();
		const bool bCPU = DataSet.GetSimTarget() == ENiagaraSimTarget::CPUSim;
		const uint32 Num = Buffer ? Buffer->GetNumInstances() : 0;

		TArray<FString> VarNames;
		for (const FNiagaraVariableBase& Var : Compiled.Variables)
		{
			VarNames.Add(Var.GetName().ToString());
		}
		Lines.Add(FString::Printf(TEXT("[%s] sim=%s particles=%u attributes=%s"), *Name, bCPU ? TEXT("CPU") : TEXT("GPU(values not readable)"), Num, *FString::Join(VarNames, TEXT(","))));
		if (EmitterName.IsEmpty() || !bCPU || !Buffer || AttributeNames.Num() == 0)
		{
			continue;
		}

		const uint32 Count = FMath::Min<uint32>(Num, (uint32)FMath::Max(MaxParticles, 0));
		for (uint32 i = 0; i < Count; ++i)
		{
			TArray<FString> Parts;
			for (const FString& Wanted : AttributeNames)
			{
				const FString Clean = Wanted.StartsWith(TEXT("Particles.")) ? Wanted.RightChop(10) : Wanted;
				int32 VarIndex = INDEX_NONE;
				for (int32 v = 0; v < Compiled.Variables.Num(); ++v)
				{
					const FString VName = Compiled.Variables[v].GetName().ToString();
					if (VName == Clean || VName == (TEXT("Particles.") + Clean))
					{
						VarIndex = v;
						break;
					}
				}
				if (VarIndex == INDEX_NONE)
				{
					Parts.Add(FString::Printf(TEXT("%s=?"), *Clean));
					continue;
				}
				const FNiagaraVariableLayoutInfo& Layout = Compiled.VariableLayouts[VarIndex];
				TArray<FString> Comps;
				for (uint32 c = 0; c < Layout.GetNumFloatComponents(); ++c)
				{
					Comps.Add(FString::SanitizeFloat(*Buffer->GetInstancePtrFloat(Layout.GetFloatComponentStart() + c, i)));
				}
				for (uint32 c = 0; c < Layout.GetNumInt32Components(); ++c)
				{
					Comps.Add(FString::FromInt(*Buffer->GetInstancePtrInt32(Layout.GetInt32ComponentStart() + c, i)));
				}
				Parts.Add(Comps.Num() == 1
					? FString::Printf(TEXT("%s=%s"), *Clean, *Comps[0])
					: FString::Printf(TEXT("%s=(%s)"), *Clean, *FString::Join(Comps, TEXT(","))));
			}
			Lines.Add(FString::Printf(TEXT("%u: %s"), i, *FString::Join(Parts, TEXT("; "))));
		}
	}
	if (!bFound)
	{
		UKismetSystemLibrary::RaiseScriptError(FString::Printf(TEXT("Emitter not found: %s"), *EmitterName));
	}
	return Lines;
}

TArray<FString> UClaudeNiagaraToolset::GetMaterialExpressionInputsDetailed(UMaterialExpression* Expression)
{
	TArray<FString> Lines;
	if (!Expression)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("Expression was null"));
		return Lines;
	}
	for (FExpressionInputIterator It{ Expression }; It; ++It)
	{
		const FString InputName = Expression->GetInputName(It.Index).ToString();
		UMaterialExpression* Source = It->Expression;
		if (!Source)
		{
			Lines.Add(FString::Printf(TEXT("%s <- (none)"), *InputName));
			continue;
		}
		FString OutputName;
		TArray<FExpressionOutput>& Outputs = Source->GetOutputs();
		if (Outputs.IsValidIndex(It->OutputIndex))
		{
			const FExpressionOutput& Out = Outputs[It->OutputIndex];
			OutputName = Out.OutputName.ToString();
			if (OutputName.IsEmpty())
			{
				OutputName = FString::Printf(TEXT("mask R%d G%d B%d A%d"), Out.MaskR, Out.MaskG, Out.MaskB, Out.MaskA);
			}
		}
		FString ParamName;
		if (UMaterialExpressionParameter* Param = Cast<UMaterialExpressionParameter>(Source))
		{
			ParamName = Param->ParameterName.ToString();
		}
		Lines.Add(FString::Printf(TEXT("%s <- %s [%d:%s]%s"), *InputName, *Source->GetName(), It->OutputIndex, *OutputName,
			ParamName.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" (%s)"), *ParamName)));
	}
	return Lines;
}

namespace ClaudeNiagaraToolsetPrivate
{
	static UEdGraph* GetOverviewGraph(UNiagaraSystem* System)
	{
		if (!System) return nullptr;
		UNiagaraSystemEditorData* EditorData = Cast<UNiagaraSystemEditorData>(System->GetEditorData());
		return EditorData ? EditorData->GetSystemOverviewGraph() : nullptr;
	}

	static FString OverviewNodeName(UNiagaraOverviewNode* Node)
	{
		if (FNiagaraEmitterHandle* Handle = Node->TryGetEmitterHandle())
		{
			return Handle->GetName().ToString();
		}
		return TEXT("System");
	}
}

TArray<FString> UClaudeNiagaraToolset::GetSystemOverviewLayout(UNiagaraSystem* System)
{
	TArray<FString> Lines;
	UEdGraph* Graph = ClaudeNiagaraToolsetPrivate::GetOverviewGraph(System);
	if (!Graph)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("System or its overview graph was null"));
		return Lines;
	}
	for (UEdGraphNode* Node : Graph->Nodes)
	{
		if (UNiagaraOverviewNode* Overview = Cast<UNiagaraOverviewNode>(Node))
		{
			Lines.Add(FString::Printf(TEXT("NODE|%s|%d|%d|%d|%d"), *ClaudeNiagaraToolsetPrivate::OverviewNodeName(Overview), Node->NodePosX, Node->NodePosY, Node->NodeWidth, Node->NodeHeight));
		}
		else if (UEdGraphNode_Comment* Comment = Cast<UEdGraphNode_Comment>(Node))
		{
			Lines.Add(FString::Printf(TEXT("COMMENT|%s|%s|%d|%d|%d|%d"), *Comment->GetName(), *Comment->NodeComment, Node->NodePosX, Node->NodePosY, Node->NodeWidth, Node->NodeHeight));
		}
	}
	return Lines;
}

bool UClaudeNiagaraToolset::SetSystemOverviewNodePosition(UNiagaraSystem* System, const FString& EmitterName, int32 X, int32 Y)
{
	UEdGraph* Graph = ClaudeNiagaraToolsetPrivate::GetOverviewGraph(System);
	if (!Graph)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("System or its overview graph was null"));
		return false;
	}
	for (UEdGraphNode* Node : Graph->Nodes)
	{
		UNiagaraOverviewNode* Overview = Cast<UNiagaraOverviewNode>(Node);
		if (Overview && ClaudeNiagaraToolsetPrivate::OverviewNodeName(Overview) == EmitterName)
		{
			const FScopedTransaction Transaction(LOCTEXT("MoveOverviewNode", "Move System Overview Node"));
			Graph->Modify();
			Node->Modify();
			Node->NodePosX = X;
			Node->NodePosY = Y;
			Graph->NotifyGraphChanged();
			System->MarkPackageDirty();
			return true;
		}
	}
	return false;
}

FString UClaudeNiagaraToolset::AddSystemOverviewComment(UNiagaraSystem* System, const FString& Text, int32 X, int32 Y, int32 Width, int32 Height, FLinearColor Color)
{
	UEdGraph* Graph = ClaudeNiagaraToolsetPrivate::GetOverviewGraph(System);
	if (!Graph)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("System or its overview graph was null"));
		return FString();
	}
	const FScopedTransaction Transaction(LOCTEXT("AddOverviewComment", "Add System Overview Comment"));
	Graph->Modify();
	UEdGraphNode_Comment* Comment = NewObject<UEdGraphNode_Comment>(Graph, NAME_None, RF_Transactional);
	Comment->CreateNewGuid();
	Comment->PostPlacedNewNode();
	Comment->NodePosX = X;
	Comment->NodePosY = Y;
	Comment->NodeWidth = Width;
	Comment->NodeHeight = Height;
	Comment->NodeComment = Text;
	Comment->CommentColor = Color;
	Graph->AddNode(Comment, true, false);
	Graph->NotifyGraphChanged();
	System->MarkPackageDirty();
	return Comment->GetName();
}

int32 UClaudeNiagaraToolset::RemoveSystemOverviewComments(UNiagaraSystem* System, const TArray<FString>& CommentNames)
{
	UEdGraph* Graph = ClaudeNiagaraToolsetPrivate::GetOverviewGraph(System);
	if (!Graph)
	{
		UKismetSystemLibrary::RaiseScriptError(TEXT("System or its overview graph was null"));
		return 0;
	}
	TArray<UEdGraphNode*> ToRemove;
	for (UEdGraphNode* Node : Graph->Nodes)
	{
		if (UEdGraphNode_Comment* Comment = Cast<UEdGraphNode_Comment>(Node))
		{
			if (CommentNames.Num() == 0 || CommentNames.Contains(Comment->GetName()))
			{
				ToRemove.Add(Comment);
			}
		}
	}
	if (ToRemove.Num() == 0) return 0;
	const FScopedTransaction Transaction(LOCTEXT("RemoveOverviewComments", "Remove System Overview Comments"));
	Graph->Modify();
	for (UEdGraphNode* Node : ToRemove)
	{
		Node->Modify();
		Graph->RemoveNode(Node);
	}
	Graph->NotifyGraphChanged();
	System->MarkPackageDirty();
	return ToRemove.Num();
}

#undef LOCTEXT_NAMESPACE
