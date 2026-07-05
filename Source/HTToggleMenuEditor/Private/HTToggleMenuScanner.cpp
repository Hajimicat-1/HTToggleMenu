#include "HTToggleMenuScanner.h"

#include "Animation/AnimBlueprint.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphNode_Comment.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "GameFramework/SaveGame.h"
#include "HTToggleMenuConfig.h"
#include "K2Node_CallFunction.h"
#include "K2Node_VariableSet.h"
#include "Materials/MaterialInterface.h"
#include "UObject/UnrealType.h"

namespace HTToggleMenuScanner
{
	struct FObjectAtY
	{
		int32 Y = 0;
		FSoftObjectPath Path;
	};

	static bool IsNodeInside(const UEdGraphNode* Node, const UEdGraphNode_Comment* Comment)
	{
		if (!Node || !Comment || Node == Comment)
		{
			return false;
		}

		return Node->NodePosX >= Comment->NodePosX &&
			Node->NodePosY >= Comment->NodePosY &&
			Node->NodePosX <= Comment->NodePosX + Comment->NodeWidth &&
			Node->NodePosY <= Comment->NodePosY + Comment->NodeHeight;
	}

	static FName GetCallFunctionName(const UK2Node_CallFunction* Node)
	{
		return Node ? Node->FunctionReference.GetMemberName() : NAME_None;
	}

	static UEdGraphPin* FindPin(UEdGraphNode* Node, const FName PinName)
	{
		return Node ? Node->FindPin(PinName) : nullptr;
	}

	static FString GetPinString(UEdGraphNode* Node, const FName PinName)
	{
		if (UEdGraphPin* Pin = FindPin(Node, PinName))
		{
			return Pin->DefaultValue;
		}
		return FString();
	}

	static int32 GetPinInt(UEdGraphNode* Node, const FName PinName, const int32 Fallback = 0)
	{
		const FString Value = GetPinString(Node, PinName);
		if (Value.IsNumeric())
		{
			return FCString::Atoi(*Value);
		}
		return Fallback;
	}

	static UObject* GetPinObject(UEdGraphNode* Node, const FName PinName)
	{
		if (UEdGraphPin* Pin = FindPin(Node, PinName))
		{
			return Pin->DefaultObject;
		}
		return nullptr;
	}

	static bool IsIntegerBlueprintVariable(UBlueprint* Blueprint, const FName VariableName)
	{
		if (!Blueprint || VariableName.IsNone())
		{
			return false;
		}

		for (const FBPVariableDescription& Variable : Blueprint->NewVariables)
		{
			if (Variable.VarName == VariableName)
			{
				return Variable.VarType.PinCategory == UEdGraphSchema_K2::PC_Int;
			}
		}

		UClass* Class = Blueprint->GeneratedClass ? Blueprint->GeneratedClass.Get() : Blueprint->SkeletonGeneratedClass.Get();
		FNumericProperty* NumericProperty = Class ? FindFProperty<FNumericProperty>(Class, VariableName) : nullptr;
		return NumericProperty && NumericProperty->IsInteger();
	}

	static void AddUniqueInt(TArray<int32>& Values, const int32 Value)
	{
		if (!Values.Contains(Value))
		{
			Values.Add(Value);
		}
	}

	static void AddUniqueObjectPath(TArray<FObjectAtY>& Values, UObject* Object, const int32 Y)
	{
		if (!Object)
		{
			return;
		}

		const FSoftObjectPath Path(Object);
		for (const FObjectAtY& Existing : Values)
		{
			if (Existing.Path == Path)
			{
				return;
			}
		}

		FObjectAtY& Item = Values.AddDefaulted_GetRef();
		Item.Y = Y;
		Item.Path = Path;
	}

	static FString FindSlotName(const TArray<UEdGraphNode*>& Nodes)
	{
		for (UEdGraphNode* Node : Nodes)
		{
			UK2Node_CallFunction* CallNode = Cast<UK2Node_CallFunction>(Node);
			const FName FunctionName = GetCallFunctionName(CallNode);
			if (FunctionName == TEXT("SaveGameToSlot") ||
				FunctionName == TEXT("DoesSaveGameExist") ||
				FunctionName == TEXT("LoadGameFromSlot"))
			{
				const FString SlotName = GetPinString(Node, TEXT("SlotName"));
				if (!SlotName.IsEmpty())
				{
					return SlotName;
				}
			}
		}
		return FString();
	}

	static FName FindSaveVariableName(const FString& ToggleVariable, const TArray<UEdGraphNode*>& Nodes, UBlueprint* SaveBlueprint)
	{
		const FName DefaultName(*(ToggleVariable + TEXT("Save")));
		if (IsIntegerBlueprintVariable(SaveBlueprint, DefaultName))
		{
			return DefaultName;
		}

		for (UEdGraphNode* Node : Nodes)
		{
			if (UK2Node_VariableSet* SetNode = Cast<UK2Node_VariableSet>(Node))
			{
				const FName VarName = SetNode->GetVarName();
				if (VarName.ToString().EndsWith(TEXT("Save")) && IsIntegerBlueprintVariable(SaveBlueprint, VarName))
				{
					return VarName;
				}
			}
		}

		return DefaultName;
	}

	static FString FindHotkeyHint(const TArray<UEdGraphNode*>& Nodes)
	{
		FString MainKey;
		FString Modifier;
		for (UEdGraphNode* Node : Nodes)
		{
			UK2Node_CallFunction* CallNode = Cast<UK2Node_CallFunction>(Node);
			const FName FunctionName = GetCallFunctionName(CallNode);
			if (FunctionName == TEXT("WasInputKeyJustPressed"))
			{
				MainKey = GetPinString(Node, TEXT("Key"));
			}
			else if (FunctionName == TEXT("IsInputKeyDown"))
			{
				const FString Key = GetPinString(Node, TEXT("Key"));
				if (Key.Contains(TEXT("Control")))
				{
					Modifier = TEXT("ctrl");
				}
				else if (Key.Contains(TEXT("Shift")))
				{
					Modifier = TEXT("shift");
				}
				else if (Key.Contains(TEXT("Alt")))
				{
					Modifier = TEXT("alt");
				}
			}
		}

		if (MainKey.IsEmpty())
		{
			return FString();
		}

		return Modifier.IsEmpty() ? MainKey : Modifier + TEXT(" ") + MainKey;
	}

	static int32 FindStateCount(const TArray<UEdGraphNode*>& Nodes)
	{
		for (UEdGraphNode* Node : Nodes)
		{
			UK2Node_CallFunction* CallNode = Cast<UK2Node_CallFunction>(Node);
			if (GetCallFunctionName(CallNode) == TEXT("Percent_IntInt"))
			{
				const int32 Value = GetPinInt(Node, TEXT("B"), 0);
				if (Value > 0)
				{
					return Value;
				}
			}
		}
		return 0;
	}

	static TArray<FName> BuildMIDVariableNames(const FName ToggleVariable, const TArray<int32>& MaterialElementIndices)
	{
		TArray<FName> Names;
		for (const int32 MaterialElementIndex : MaterialElementIndices)
		{
			const FString Suffix = MaterialElementIndices.Num() > 1
				? FString::Printf(TEXT("MID_%d"), MaterialElementIndex)
				: TEXT("MID");
			Names.Add(FName(*(ToggleVariable.ToString() + Suffix)));
		}
		return Names;
	}

	static void FillStateLabels(FHTToggleMenuEntry& Entry)
	{
		Entry.StateLabels.Reset();
		const int32 StateCount = Entry.GetStateCount();
		for (int32 StateIndex = 0; StateIndex < StateCount; ++StateIndex)
		{
			if (Entry.Mode == EHTToggleMenuEntryMode::MaterialVisibility)
			{
				if (Entry.MaterialIDs.Num() > 1)
				{
					const FString Label = Entry.MaterialIDs.IsValidIndex(StateIndex)
						? FString::Printf(TEXT("Only Material %d"), Entry.MaterialIDs[StateIndex])
						: TEXT("All Hidden");
					Entry.StateLabels.Add(FText::FromString(Label));
				}
				else
				{
					Entry.StateLabels.Add(FText::FromString(StateIndex == 0 ? TEXT("Visible") : TEXT("Hidden")));
				}
			}
			else
			{
				FString Label = FString::Printf(TEXT("State %d"), StateIndex);
				if (Entry.Mode == EHTToggleMenuEntryMode::TextureSwitch && Entry.Textures.IsValidIndex(StateIndex))
				{
					const FSoftObjectPath Path = Entry.Textures[StateIndex].ToSoftObjectPath();
					if (Path.IsValid())
					{
						Label = Path.GetAssetName();
					}
				}
				else if (Entry.Mode == EHTToggleMenuEntryMode::MaterialSwitch && Entry.MaterialInterfaces.IsValidIndex(StateIndex))
				{
					const FSoftObjectPath Path = Entry.MaterialInterfaces[StateIndex].ToSoftObjectPath();
					if (Path.IsValid())
					{
						Label = Path.GetAssetName();
					}
				}
				Entry.StateLabels.Add(FText::FromString(Label));
			}
		}
	}

	static void SortObjectPaths(TArray<FObjectAtY>& Values)
	{
		Values.Sort([](const FObjectAtY& A, const FObjectAtY& B)
		{
			return A.Y < B.Y;
		});
	}

	static void GetUbergraphPages(UBlueprint* Blueprint, TArray<UEdGraph*>& OutGraphs)
	{
		OutGraphs.Reset();
		if (!Blueprint)
		{
			return;
		}

		for (UEdGraph* Graph : Blueprint->UbergraphPages)
		{
			if (Graph)
			{
				OutGraphs.Add(Graph);
			}
		}
	}
}

FHTToggleMenuScanResult FHTToggleMenuScanner::Scan(UBlueprint* AnimBlueprint, UBlueprint* SaveGameBlueprint)
{
	FHTToggleMenuScanResult Result;
	if (!AnimBlueprint)
	{
		Result.Warnings.Add(TEXT("Anim Blueprint is not set."));
		return Result;
	}
	if (!SaveGameBlueprint)
	{
		Result.Warnings.Add(TEXT("SaveGame Blueprint is not set."));
		return Result;
	}

	TArray<UEdGraph*> Graphs;
	HTToggleMenuScanner::GetUbergraphPages(AnimBlueprint, Graphs);
	if (Graphs.Num() == 0)
	{
		Result.Warnings.Add(TEXT("Anim Blueprint has no event graph."));
		return Result;
	}

	TMap<FString, UEdGraphNode_Comment*> InitComments;
	TMap<FString, UEdGraphNode_Comment*> UpdateComments;
	for (UEdGraph* Graph : Graphs)
	{
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			UEdGraphNode_Comment* Comment = Cast<UEdGraphNode_Comment>(Node);
			if (!Comment)
			{
				continue;
			}

			const FString InitPrefix = TEXT("HT Init - ");
			const FString UpdatePrefix = TEXT("HT Update - ");
			if (Comment->NodeComment.StartsWith(InitPrefix))
			{
				FString ToggleVariable = Comment->NodeComment.Mid(InitPrefix.Len()).TrimStartAndEnd();
				InitComments.Add(ToggleVariable, Comment);
			}
			else if (Comment->NodeComment.StartsWith(UpdatePrefix))
			{
				FString ToggleVariable = Comment->NodeComment.Mid(UpdatePrefix.Len()).TrimStartAndEnd();
				UpdateComments.Add(ToggleVariable, Comment);
			}
		}
	}

	TArray<TPair<FString, UEdGraphNode_Comment*>> OrderedComments;
	for (const TPair<FString, UEdGraphNode_Comment*>& Pair : UpdateComments)
	{
		OrderedComments.Add(Pair);
	}
	for (const TPair<FString, UEdGraphNode_Comment*>& Pair : InitComments)
	{
		if (!UpdateComments.Contains(Pair.Key))
		{
			OrderedComments.Add(Pair);
		}
	}
	OrderedComments.Sort([](const TPair<FString, UEdGraphNode_Comment*>& A, const TPair<FString, UEdGraphNode_Comment*>& B)
	{
		if (A.Value && B.Value && A.Value->NodePosY != B.Value->NodePosY)
		{
			return A.Value->NodePosY < B.Value->NodePosY;
		}
		return A.Value && B.Value ? A.Value->NodePosX < B.Value->NodePosX : A.Key < B.Key;
	});

	for (const TPair<FString, UEdGraphNode_Comment*>& Pair : OrderedComments)
	{
		const FString ToggleVariable = Pair.Key;
		if (ToggleVariable.IsEmpty())
		{
			continue;
		}

		TArray<UEdGraphNode*> UpdateNodes;
		if (UEdGraphNode_Comment** UpdateComment = UpdateComments.Find(ToggleVariable))
		{
			UpdateNodes = GetNodesInsideComment(AnimBlueprint, *UpdateComment);
		}
		TArray<UEdGraphNode*> InitNodes;
		if (UEdGraphNode_Comment** InitComment = InitComments.Find(ToggleVariable))
		{
			InitNodes = GetNodesInsideComment(AnimBlueprint, *InitComment);
		}

		TArray<UEdGraphNode*> AllNodes = UpdateNodes;
		AllNodes.Append(InitNodes);

		FHTToggleMenuEntry Entry;
		Entry.ToggleVariableName = FName(*ToggleVariable);
		Entry.SaveVariableName = HTToggleMenuScanner::FindSaveVariableName(ToggleVariable, AllNodes, SaveGameBlueprint);
		Entry.SlotName = HTToggleMenuScanner::FindSlotName(AllNodes);
		Entry.HotkeyHint = HTToggleMenuScanner::FindHotkeyHint(UpdateNodes);
		Entry.DisplayName = FText::FromString(ToggleVariable);

		bool bHasTextureNodes = false;
		bool bHasMaterialSwitchNodes = false;
		bool bHasVisibilityNodes = false;
		TArray<HTToggleMenuScanner::FObjectAtY> Textures;
		TArray<HTToggleMenuScanner::FObjectAtY> Materials;
		UMaterialInterface* SourceMaterial = nullptr;

		for (UEdGraphNode* Node : AllNodes)
		{
			UK2Node_CallFunction* CallNode = Cast<UK2Node_CallFunction>(Node);
			const FName FunctionName = HTToggleMenuScanner::GetCallFunctionName(CallNode);
			if (FunctionName == TEXT("ShowMaterialSection"))
			{
				bHasVisibilityNodes = true;
				HTToggleMenuScanner::AddUniqueInt(Entry.MaterialIDs, HTToggleMenuScanner::GetPinInt(Node, TEXT("MaterialID"), 0));
				Entry.SectionIndex = HTToggleMenuScanner::GetPinInt(Node, TEXT("SectionIndex"), Entry.SectionIndex);
				Entry.LODIndex = HTToggleMenuScanner::GetPinInt(Node, TEXT("LODIndex"), Entry.LODIndex);
			}
			else if (FunctionName == TEXT("CreateDynamicMaterialInstance"))
			{
				HTToggleMenuScanner::AddUniqueInt(Entry.MaterialElementIndices, HTToggleMenuScanner::GetPinInt(Node, TEXT("ElementIndex"), 0));
				if (!SourceMaterial)
				{
					SourceMaterial = Cast<UMaterialInterface>(HTToggleMenuScanner::GetPinObject(Node, TEXT("SourceMaterial")));
				}
			}
			else if (FunctionName == TEXT("SetTextureParameterValue"))
			{
				bHasTextureNodes = true;
				const FString ParameterName = HTToggleMenuScanner::GetPinString(Node, TEXT("ParameterName"));
				if (!ParameterName.IsEmpty())
				{
					Entry.TextureParameterName = FName(*ParameterName);
				}
				HTToggleMenuScanner::AddUniqueObjectPath(Textures, HTToggleMenuScanner::GetPinObject(Node, TEXT("Value")), Node->NodePosY);
			}
			else if (FunctionName == TEXT("SetMaterial"))
			{
				bHasMaterialSwitchNodes = true;
				HTToggleMenuScanner::AddUniqueInt(Entry.MaterialElementIndices, HTToggleMenuScanner::GetPinInt(Node, TEXT("ElementIndex"), 0));
				HTToggleMenuScanner::AddUniqueObjectPath(Materials, HTToggleMenuScanner::GetPinObject(Node, TEXT("Material")), Node->NodePosY);
			}
		}

		if (bHasTextureNodes)
		{
			Entry.Mode = EHTToggleMenuEntryMode::TextureSwitch;
			HTToggleMenuScanner::SortObjectPaths(Textures);
			for (const HTToggleMenuScanner::FObjectAtY& Texture : Textures)
			{
				Entry.Textures.Add(TSoftObjectPtr<UTexture>(Texture.Path));
			}
			if (SourceMaterial)
			{
				Entry.SourceMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(SourceMaterial));
			}
			Entry.MIDVariableNames = HTToggleMenuScanner::BuildMIDVariableNames(Entry.ToggleVariableName, Entry.MaterialElementIndices);
		}
		else if (bHasMaterialSwitchNodes)
		{
			Entry.Mode = EHTToggleMenuEntryMode::MaterialSwitch;
			HTToggleMenuScanner::SortObjectPaths(Materials);
			for (const HTToggleMenuScanner::FObjectAtY& Material : Materials)
			{
				Entry.MaterialInterfaces.Add(TSoftObjectPtr<UMaterialInterface>(Material.Path));
			}
		}
		else if (bHasVisibilityNodes)
		{
			Entry.Mode = EHTToggleMenuEntryMode::MaterialVisibility;
		}
		else
		{
			Result.Warnings.Add(FString::Printf(TEXT("Skipped %s: no HT apply nodes were found."), *ToggleVariable));
			continue;
		}

		const int32 StateCountFromNodes = HTToggleMenuScanner::FindStateCount(UpdateNodes);
		if (Entry.Mode == EHTToggleMenuEntryMode::MaterialVisibility && Entry.MaterialIDs.Num() > 1 && StateCountFromNodes > 0)
		{
			while (Entry.MaterialIDs.Num() > FMath::Max(0, StateCountFromNodes - 1))
			{
				Entry.MaterialIDs.RemoveAt(Entry.MaterialIDs.Num() - 1);
			}
		}
		HTToggleMenuScanner::FillStateLabels(Entry);
		Result.Entries.Add(Entry);
	}

	Result.Messages.Add(FString::Printf(TEXT("Detected %d HT toggle entries."), Result.Entries.Num()));
	return Result;
}

TArray<UEdGraphNode*> FHTToggleMenuScanner::GetNodesInsideComment(UBlueprint* Blueprint, UEdGraphNode_Comment* Comment)
{
	TArray<UEdGraphNode*> Nodes;
	if (!Blueprint || !Comment)
	{
		return Nodes;
	}

	UEdGraph* EventGraph = Comment->GetGraph();
	if (!EventGraph)
	{
		return Nodes;
	}

	for (UEdGraphNode* Node : EventGraph->Nodes)
	{
		if (HTToggleMenuScanner::IsNodeInside(Node, Comment))
		{
			Nodes.Add(Node);
		}
	}

	return Nodes;
}
