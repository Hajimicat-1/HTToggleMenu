#include "HTToggleMenuBlueprintWriter.h"

#include "Animation/AnimInstance.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Dom/JsonObject.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphNode_Comment.h"
#include "EdGraphSchema_K2.h"
#include "EdGraphSchema_K2_Actions.h"
#include "Engine/Blueprint.h"
#include "Factories/BlueprintInterfaceFactory.h"
#include "FileHelpers.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SaveGame.h"
#include "HTToggleMenuBlueprintLibrary.h"
#include "K2Node_CallFunction.h"
#include "K2Node_ComponentBoundEvent.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_Event.h"
#include "K2Node_ExecutionSequence.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_Message.h"
#include "K2Node_Self.h"
#include "K2Node_SwitchInteger.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet/KismetTextLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "ObjectTools.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/UnrealType.h"
#include "WidgetBlueprint.h"
#include "WidgetBlueprintFactory.h"

namespace HTToggleMenuBlueprintWriter
{
	static const FName WidgetVariable(TEXT("HTMenuWidget"));
	static const FName WidgetTargetAnimVariable(TEXT("HTTargetAnimInstance"));
	static const FName InterfaceCycleFunction(TEXT("HTMenu_CycleEntry"));
	static const FName InterfaceEntryIndexPin(TEXT("EntryIndex"));
	static const FString GeneratedCommentPrefix(TEXT("HT Menu - Runtime Menu Nodes"));
	static const FString GeneratedWidgetEventCommentPrefix(TEXT("HT Menu - Widget Button Nodes"));

	static const UEdGraphSchema_K2* GetSchema()
	{
		return GetDefault<UEdGraphSchema_K2>();
	}

	static UEdGraphPin* FindPin(UEdGraphNode* Node, const FName PinName, const EEdGraphPinDirection Direction)
	{
		if (!Node)
		{
			return nullptr;
		}

		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin && Pin->PinName == PinName && Pin->Direction == Direction)
			{
				return Pin;
			}
		}
		return nullptr;
	}

	static UEdGraphPin* FindAnyPin(UEdGraphNode* Node, const FName PinName)
	{
		return Node ? Node->FindPin(PinName) : nullptr;
	}

	static UEdGraphPin* FindSelfPin(UEdGraphNode* Node)
	{
		if (UEdGraphPin* Pin = FindAnyPin(Node, UEdGraphSchema_K2::PN_Self))
		{
			return Pin;
		}
		return FindAnyPin(Node, TEXT("Target"));
	}

	static UEdGraphPin* FindSetOutputPin(UK2Node_VariableSet* Node)
	{
		if (!Node)
		{
			return nullptr;
		}

		if (UEdGraphPin* Pin = FindAnyPin(Node, TEXT("Output_Get")))
		{
			return Pin;
		}

		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin && Pin->Direction == EGPD_Output && Pin->PinType.PinCategory != UEdGraphSchema_K2::PC_Exec)
			{
				return Pin;
			}
		}
		return nullptr;
	}

	static UEdGraphPin* FindFirstObjectOutputPin(UEdGraphNode* Node)
	{
		if (!Node)
		{
			return nullptr;
		}

		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin && Pin->Direction == EGPD_Output && Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Object)
			{
				return Pin;
			}
		}
		return nullptr;
	}

	static void SetDefaultValue(UEdGraphPin* Pin, const FString& Value)
	{
		if (Pin)
		{
			GetSchema()->TrySetDefaultValue(*Pin, Value);
		}
	}

	static void SetDefaultStringValue(UEdGraphPin* Pin, const FString& Value)
	{
		if (Pin)
		{
			GetSchema()->TrySetDefaultValue(*Pin, Value);
			Pin->DefaultValue = Value;
		}
	}

	static void SetDefaultText(UEdGraphPin* Pin, const FText& Value)
	{
		if (Pin)
		{
			GetSchema()->TrySetDefaultText(*Pin, Value);
		}
	}

	static void SetDefaultObject(UEdGraphPin* Pin, UObject* Value)
	{
		if (Pin)
		{
			GetSchema()->TrySetDefaultObject(*Pin, Value);
		}
	}

	static bool Connect(UEdGraphPin* A, UEdGraphPin* B, FHTToggleMenuWriteResult& Result, const FString& Label)
	{
		if (!A || !B)
		{
			Result.Errors.Add(FString::Printf(TEXT("Connection failed, missing pin: %s"), *Label));
			return false;
		}

		if (A->LinkedTo.Contains(B))
		{
			return true;
		}

		if (!GetSchema()->TryCreateConnection(A, B))
		{
			Result.Errors.Add(FString::Printf(TEXT("Connection failed: %s (%s -> %s)"), *Label, *A->PinName.ToString(), *B->PinName.ToString()));
			return false;
		}
		return true;
	}

	static bool HasVariable(UBlueprint* Blueprint, const FName VariableName)
	{
		if (!Blueprint || VariableName.IsNone())
		{
			return false;
		}

		if (FBlueprintEditorUtils::FindNewVariableIndex(Blueprint, VariableName) != INDEX_NONE)
		{
			return true;
		}

		return (Blueprint->SkeletonGeneratedClass && FindFProperty<FProperty>(Blueprint->SkeletonGeneratedClass, VariableName)) ||
			(Blueprint->GeneratedClass && FindFProperty<FProperty>(Blueprint->GeneratedClass, VariableName));
	}

	static bool EnsureVariable(UBlueprint* Blueprint, const FName VariableName, const FEdGraphPinType& PinType, const FString& DefaultValue, FHTToggleMenuWriteResult& Result)
	{
		if (HasVariable(Blueprint, VariableName))
		{
			return true;
		}

		if (!FBlueprintEditorUtils::AddMemberVariable(Blueprint, VariableName, PinType, DefaultValue))
		{
			Result.Errors.Add(FString::Printf(TEXT("Failed to add AnimBP variable: %s"), *VariableName.ToString()));
			return false;
		}

		Result.Messages.Add(FString::Printf(TEXT("Added AnimBP variable: %s"), *VariableName.ToString()));
		return true;
	}

	static bool ValidateIntVariable(UBlueprint* Blueprint, const FName VariableName, const FString& Label, FHTToggleMenuWriteResult& Result)
	{
		if (!Blueprint || VariableName.IsNone())
		{
			Result.Errors.Add(FString::Printf(TEXT("%s int variable is not set."), *Label));
			return false;
		}

		const int32 VariableIndex = FBlueprintEditorUtils::FindNewVariableIndex(Blueprint, VariableName);
		if (VariableIndex != INDEX_NONE)
		{
			const FEdGraphPinType& ExistingType = Blueprint->NewVariables[VariableIndex].VarType;
			if (ExistingType.PinCategory != UEdGraphSchema_K2::PC_Int)
			{
				Result.Errors.Add(FString::Printf(TEXT("%s variable has the wrong type: %s"), *Label, *VariableName.ToString()));
				return false;
			}
			return true;
		}

		UClass* Class = Blueprint->GeneratedClass ? Blueprint->GeneratedClass.Get() : Blueprint->SkeletonGeneratedClass.Get();
		if (FNumericProperty* ExistingProperty = Class ? FindFProperty<FNumericProperty>(Class, VariableName) : nullptr)
		{
			if (!ExistingProperty->IsInteger())
			{
				Result.Errors.Add(FString::Printf(TEXT("%s property is not an integer: %s"), *Label, *VariableName.ToString()));
				return false;
			}
			return true;
		}
		if (Class && FindFProperty<FProperty>(Class, VariableName))
		{
			Result.Errors.Add(FString::Printf(TEXT("%s property has the wrong type: %s"), *Label, *VariableName.ToString()));
			return false;
		}

		Result.Errors.Add(FString::Printf(TEXT("%s int variable was not found: %s. Run the original HT toggle plugin first, then scan again."), *Label, *VariableName.ToString()));
		return false;
	}

	static bool EnsureObjectVariable(UBlueprint* Blueprint, const FName VariableName, UClass* ObjectClass, const FString& Label, FHTToggleMenuWriteResult& Result)
	{
		if (!Blueprint || VariableName.IsNone() || !ObjectClass)
		{
			return false;
		}

		const int32 VariableIndex = FBlueprintEditorUtils::FindNewVariableIndex(Blueprint, VariableName);
		if (VariableIndex != INDEX_NONE)
		{
			const FEdGraphPinType& ExistingType = Blueprint->NewVariables[VariableIndex].VarType;
			const UObject* ExistingClass = ExistingType.PinSubCategoryObject.Get();
			const UClass* ExistingObjectClass = Cast<UClass>(ExistingClass);
			if (ExistingType.PinCategory != UEdGraphSchema_K2::PC_Object ||
				!ExistingObjectClass ||
				!ExistingObjectClass->IsChildOf(ObjectClass))
			{
				Result.Errors.Add(FString::Printf(TEXT("%s variable has the wrong type: %s"), *Label, *VariableName.ToString()));
				return false;
			}
			return true;
		}

		UClass* Generated = Blueprint->GeneratedClass ? Blueprint->GeneratedClass.Get() : Blueprint->SkeletonGeneratedClass.Get();
		if (FObjectPropertyBase* ExistingProperty = Generated ? FindFProperty<FObjectPropertyBase>(Generated, VariableName) : nullptr)
		{
			if (!ExistingProperty->PropertyClass || !ExistingProperty->PropertyClass->IsChildOf(ObjectClass))
			{
				Result.Errors.Add(FString::Printf(TEXT("%s property has the wrong object type: %s"), *Label, *VariableName.ToString()));
				return false;
			}
			return true;
		}
		if (Generated && FindFProperty<FProperty>(Generated, VariableName))
		{
			Result.Errors.Add(FString::Printf(TEXT("%s property has the wrong type: %s"), *Label, *VariableName.ToString()));
			return false;
		}

		FEdGraphPinType PinType;
		PinType.PinCategory = UEdGraphSchema_K2::PC_Object;
		PinType.PinSubCategoryObject = ObjectClass;
		if (!FBlueprintEditorUtils::AddMemberVariable(Blueprint, VariableName, PinType, FString()))
		{
			Result.Errors.Add(FString::Printf(TEXT("Failed to add %s object variable: %s"), *Label, *VariableName.ToString()));
			return false;
		}

		Result.Messages.Add(FString::Printf(TEXT("Added %s object variable: %s"), *Label, *VariableName.ToString()));
		return true;
	}

	static bool ValidateToggleVariables(UBlueprint* AnimBlueprint, UBlueprint* SaveGameBlueprint, const TArray<FHTToggleMenuEntry>& Entries, FHTToggleMenuWriteResult& Result)
	{
		bool bOk = true;
		for (const FHTToggleMenuEntry& Entry : Entries)
		{
			bOk &= ValidateIntVariable(AnimBlueprint, Entry.ToggleVariableName, TEXT("AnimBP toggle"), Result);
			bOk &= ValidateIntVariable(SaveGameBlueprint, Entry.GetEffectiveSaveVariableName(), TEXT("SaveGame"), Result);
		}
		return bOk;
	}

	static bool EnsureMenuVariables(UBlueprint* AnimBlueprint, FHTToggleMenuWriteResult& Result)
	{
		return EnsureObjectVariable(AnimBlueprint, WidgetVariable, UUserWidget::StaticClass(), TEXT("AnimBP menu widget"), Result);
	}

	static int32 ApproxNodeHeight(const UEdGraphNode* Node)
	{
		if (!Node)
		{
			return 0;
		}
		if (Node->NodeHeight > 0)
		{
			return Node->NodeHeight;
		}
		return Node->IsA<UEdGraphNode_Comment>() ? 1200 : 240;
	}

	static int32 SnapY(const int32 Value)
	{
		constexpr int32 Grid = 400;
		return ((Value + Grid - 1) / Grid) * Grid;
	}

	static int32 FindNextLayoutBaseY(UEdGraph* Graph)
	{
		constexpr int32 DefaultBaseY = 300;
		if (!Graph)
		{
			return DefaultBaseY;
		}

		int32 MaxBottom = MIN_int32;
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			if (Node)
			{
				MaxBottom = FMath::Max(MaxBottom, Node->NodePosY + ApproxNodeHeight(Node));
			}
		}

		return MaxBottom == MIN_int32 ? DefaultBaseY : FMath::Max(DefaultBaseY, SnapY(MaxBottom + 700));
	}

	static bool IsNodeInside(const UEdGraphNode* Node, const UEdGraphNode_Comment* Comment)
	{
		return Node && Comment && Node != Comment &&
			Node->NodePosX >= Comment->NodePosX &&
			Node->NodePosY >= Comment->NodePosY &&
			Node->NodePosX <= Comment->NodePosX + Comment->NodeWidth &&
			Node->NodePosY <= Comment->NodePosY + Comment->NodeHeight;
	}

	static void RemoveExistingGeneratedBlocks(UBlueprint* Blueprint, UEdGraph* Graph, FHTToggleMenuWriteResult& Result)
	{
		if (!Blueprint || !Graph)
		{
			return;
		}

		TArray<UEdGraphNode_Comment*> CommentsToRemove;
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			UEdGraphNode_Comment* Comment = Cast<UEdGraphNode_Comment>(Node);
			if (Comment &&
				(Comment->NodeComment.StartsWith(GeneratedCommentPrefix) ||
				 Comment->NodeComment.StartsWith(GeneratedWidgetEventCommentPrefix)))
			{
				CommentsToRemove.Add(Comment);
			}
		}

		for (UEdGraphNode_Comment* Comment : CommentsToRemove)
		{
			TArray<UEdGraphNode*> NodesToRemove;
			for (UEdGraphNode* Node : Graph->Nodes)
			{
				if (IsNodeInside(Node, Comment))
				{
					NodesToRemove.Add(Node);
				}
			}

			for (UEdGraphNode* Node : NodesToRemove)
			{
				FBlueprintEditorUtils::RemoveNode(Blueprint, Node, true);
			}
			FBlueprintEditorUtils::RemoveNode(Blueprint, Comment, true);
			Result.Messages.Add(TEXT("Removed previous generated HT menu node block."));
		}
	}

	static UEdGraphNode_Comment* SpawnCommentBox(UEdGraph* Graph, const FString& Label, const FVector2D Position, const FVector2D Size)
	{
		UEdGraphNode_Comment* CommentTemplate = NewObject<UEdGraphNode_Comment>();
		UEdGraphNode_Comment* Comment = FEdGraphSchemaAction_NewNode::SpawnNodeFromTemplate<UEdGraphNode_Comment>(Graph, CommentTemplate, Position, false);
		if (!Comment)
		{
			return nullptr;
		}

		Comment->NodeComment = Label;
		Comment->NodeWidth = FMath::RoundToInt(Size.X);
		Comment->NodeHeight = FMath::RoundToInt(Size.Y);
		Comment->CommentColor = FLinearColor(0.08f, 0.12f, 0.20f, 1.0f);
		Comment->FontSize = 18;
		Comment->MoveMode = ECommentBoxMode::GroupMovement;
		Comment->CommentDepth = -1;
		Comment->bCommentBubbleVisible = true;
		Comment->bCommentBubbleVisible_InDetailsPanel = true;
		return Comment;
	}

	static void AddNodesToComment(UEdGraphNode_Comment* Comment, const TArray<UEdGraphNode*>& Nodes)
	{
		if (!Comment)
		{
			return;
		}

		for (UEdGraphNode* Node : Nodes)
		{
			if (Node)
			{
				Comment->AddNodeUnderComment(Node);
			}
		}
	}

	static void AddNode(TArray<UEdGraphNode*>& Nodes, UEdGraphNode* Node)
	{
		if (Node)
		{
			Nodes.Add(Node);
		}
	}

	template <typename... NodeTypes>
	static void AddNodes(TArray<UEdGraphNode*>& Nodes, NodeTypes*... InNodes)
	{
		(AddNode(Nodes, static_cast<UEdGraphNode*>(InNodes)), ...);
	}

	static UK2Node_CallFunction* SpawnCall(UEdGraph* Graph, UClass* OwnerClass, const FName FunctionName, const FVector2D Position, FHTToggleMenuWriteResult& Result)
	{
		UFunction* Function = OwnerClass ? OwnerClass->FindFunctionByName(FunctionName) : nullptr;
		if (!Function)
		{
			Result.Errors.Add(FString::Printf(TEXT("Could not find function %s.%s"), OwnerClass ? *OwnerClass->GetName() : TEXT("None"), *FunctionName.ToString()));
			return nullptr;
		}

		return FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_CallFunction>(
			Graph,
			Position,
			EK2NewNodeFlags::None,
			[Function](UK2Node_CallFunction* NewNode)
			{
				NewNode->SetFromFunction(Function);
			});
	}

	static UK2Node_VariableGet* SpawnVariableGet(UEdGraph* Graph, const FName VariableName, UClass* SourceClass, const FVector2D Position)
	{
		return FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_VariableGet>(
			Graph,
			Position,
			EK2NewNodeFlags::None,
			[VariableName, SourceClass](UK2Node_VariableGet* NewNode)
			{
				if (SourceClass)
				{
					NewNode->VariableReference.SetExternalMember(VariableName, SourceClass);
				}
				else
				{
					NewNode->VariableReference.SetSelfMember(VariableName);
				}
			});
	}

	static UK2Node_VariableSet* SpawnVariableSet(UEdGraph* Graph, const FName VariableName, UClass* SourceClass, const FVector2D Position)
	{
		return FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_VariableSet>(
			Graph,
			Position,
			EK2NewNodeFlags::None,
			[VariableName, SourceClass](UK2Node_VariableSet* NewNode)
			{
				if (SourceClass)
				{
					NewNode->VariableReference.SetExternalMember(VariableName, SourceClass);
				}
				else
				{
					NewNode->VariableReference.SetSelfMember(VariableName);
				}
			});
	}

	static UK2Node_Self* SpawnSelf(UEdGraph* Graph, const FVector2D Position)
	{
		return FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_Self>(Graph, Position, EK2NewNodeFlags::None);
	}

	static UK2Node_CustomEvent* SpawnCustomEvent(UEdGraph* Graph, const FName EventName, const FVector2D Position)
	{
		return FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_CustomEvent>(
			Graph,
			Position,
			EK2NewNodeFlags::None,
			[EventName](UK2Node_CustomEvent* NewNode)
			{
				NewNode->CustomFunctionName = EventName;
			});
	}

	static UK2Node_IfThenElse* SpawnBranch(UEdGraph* Graph, const FVector2D Position)
	{
		return FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_IfThenElse>(Graph, Position, EK2NewNodeFlags::None);
	}

	static UK2Node_DynamicCast* SpawnCast(UEdGraph* Graph, UClass* TargetClass, const FVector2D Position)
	{
		return FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_DynamicCast>(
			Graph,
			Position,
			EK2NewNodeFlags::None,
			[TargetClass](UK2Node_DynamicCast* NewNode)
			{
				NewNode->TargetType = TargetClass;
			});
	}

	static UK2Node_SwitchInteger* SpawnSwitchOnInt(UEdGraph* Graph, const FVector2D Position, const int32 CaseCount)
	{
		UK2Node_SwitchInteger* SwitchNode = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_SwitchInteger>(Graph, Position, EK2NewNodeFlags::None);
		if (!SwitchNode)
		{
			return nullptr;
		}

		SwitchNode->StartIndex = 0;
		for (int32 CaseIndex = 0; CaseIndex < FMath::Max(2, CaseCount); ++CaseIndex)
		{
			if (!FindPin(SwitchNode, FName(*FString::FromInt(CaseIndex)), EGPD_Output))
			{
				SwitchNode->AddPinToSwitchNode();
			}
		}
		return SwitchNode;
	}

	static UK2Node_ExecutionSequence* SpawnSequence(UEdGraph* Graph, const FVector2D Position, const int32 ThenCount)
	{
		UK2Node_ExecutionSequence* Sequence = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_ExecutionSequence>(Graph, Position, EK2NewNodeFlags::None);
		if (!Sequence)
		{
			return nullptr;
		}

		int32 OutputCount = 0;
		for (UEdGraphPin* Pin : Sequence->Pins)
		{
			if (Pin && Pin->Direction == EGPD_Output && UEdGraphSchema_K2::IsExecPin(*Pin))
			{
				++OutputCount;
			}
		}
		while (OutputCount < ThenCount)
		{
			Sequence->AddInputPin();
			++OutputCount;
		}
		return Sequence;
	}

	static UK2Node_Event* FindEventNode(UEdGraph* Graph, const FName EventName)
	{
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			UK2Node_Event* EventNode = Cast<UK2Node_Event>(Node);
			if (EventNode && EventNode->GetFunctionName() == EventName)
			{
				return EventNode;
			}
		}
		return nullptr;
	}

	static int32 CountSequenceOutputs(UK2Node_ExecutionSequence* Sequence)
	{
		int32 Count = 0;
		if (!Sequence)
		{
			return Count;
		}

		for (UEdGraphPin* Pin : Sequence->Pins)
		{
			if (Pin && Pin->Direction == EGPD_Output && UEdGraphSchema_K2::IsExecPin(*Pin))
			{
				++Count;
			}
		}
		return Count;
	}

	static UEdGraphPin* FindAvailableThenPin(UK2Node_ExecutionSequence* Sequence)
	{
		if (!Sequence)
		{
			return nullptr;
		}

		for (UEdGraphPin* Pin : Sequence->Pins)
		{
			if (Pin && Pin->Direction == EGPD_Output && UEdGraphSchema_K2::IsExecPin(*Pin) && Pin->LinkedTo.Num() == 0)
			{
				return Pin;
			}
		}

		const int32 OldCount = CountSequenceOutputs(Sequence);
		Sequence->AddInputPin();
		return Sequence->GetThenPinGivenIndex(OldCount);
	}

	static UEdGraphPin* GetEventExecutionEntry(UEdGraph* Graph, const FName EventName, const FVector2D EventPosition, FHTToggleMenuWriteResult& Result)
	{
		UK2Node_Event* EventNode = FindEventNode(Graph, EventName);
		if (!EventNode)
		{
			EventNode = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_Event>(
				Graph,
				EventPosition,
				EK2NewNodeFlags::None,
				[EventName](UK2Node_Event* NewNode)
				{
					NewNode->EventReference.SetExternalMember(EventName, UAnimInstance::StaticClass());
					NewNode->bOverrideFunction = true;
				});
		}

		if (!EventNode)
		{
			Result.Errors.Add(FString::Printf(TEXT("Could not create or find event: %s"), *EventName.ToString()));
			return nullptr;
		}

		UEdGraphPin* EventOutput = GetSchema()->FindExecutionPin(*EventNode, EGPD_Output);
		if (!EventOutput)
		{
			Result.Errors.Add(FString::Printf(TEXT("Event has no execution output: %s"), *EventName.ToString()));
			return nullptr;
		}

		UK2Node_ExecutionSequence* Sequence = nullptr;
		for (UEdGraphPin* LinkedPin : EventOutput->LinkedTo)
		{
			if (LinkedPin && LinkedPin->Direction == EGPD_Input)
			{
				Sequence = Cast<UK2Node_ExecutionSequence>(LinkedPin->GetOwningNode());
				if (Sequence)
				{
					break;
				}
			}
		}

		if (!Sequence)
		{
			TArray<UEdGraphPin*> OldLinks = EventOutput->LinkedTo;
			EventOutput->BreakAllPinLinks();

			Sequence = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_ExecutionSequence>(
				Graph,
				FVector2D(EventNode->NodePosX + 260, EventNode->NodePosY),
				EK2NewNodeFlags::None);

			Connect(EventOutput, FindPin(Sequence, UEdGraphSchema_K2::PN_Execute, EGPD_Input), Result, TEXT("Event -> Sequence"));

			UEdGraphPin* PreservePin = Sequence->GetThenPinGivenIndex(0);
			for (UEdGraphPin* OldLink : OldLinks)
			{
				if (OldLink)
				{
					Connect(PreservePin, OldLink, Result, TEXT("Sequence preserve old event link"));
				}
			}
		}

		return FindAvailableThenPin(Sequence);
	}

	static TArray<int32> GetMaterialElementIndices(const FHTToggleMenuEntry& Entry)
	{
		TArray<int32> Values = Entry.MaterialElementIndices;
		if (Values.Num() == 0)
		{
			Values.Add(0);
		}
		return Values;
	}

	static TArray<FName> BuildMIDVariableNames(const FHTToggleMenuEntry& Entry, const TArray<int32>& MaterialElementIndices)
	{
		TArray<FName> Names;
		for (int32 MaterialIndex = 0; MaterialIndex < MaterialElementIndices.Num(); ++MaterialIndex)
		{
			if (Entry.MIDVariableNames.IsValidIndex(MaterialIndex) && !Entry.MIDVariableNames[MaterialIndex].IsNone())
			{
				Names.Add(Entry.MIDVariableNames[MaterialIndex]);
				continue;
			}

			const FString Suffix = MaterialElementIndices.Num() > 1
				? FString::Printf(TEXT("MID_%d"), MaterialElementIndices[MaterialIndex])
				: TEXT("MID");
			Names.Add(FName(*(Entry.ToggleVariableName.ToString() + Suffix)));
		}
		return Names;
	}

	static UEdGraphPin* AddApplySingleMaterialNodes(
		UEdGraph* Graph,
		const FHTToggleMenuEntry& Entry,
		const int32 MaterialID,
		UEdGraphPin* ExecIn,
		UEdGraphPin* ValuePin,
		const FVector2D Base,
		FHTToggleMenuWriteResult& Result,
		TArray<UEdGraphNode*>& OutNodes)
	{
		UK2Node_SwitchInteger* SwitchNode = SpawnSwitchOnInt(Graph, Base, 2);
		UK2Node_CallFunction* OwningNode = SpawnCall(Graph, UAnimInstance::StaticClass(), TEXT("GetOwningComponent"), Base + FVector2D(-140, 400), Result);
		UK2Node_CallFunction* ShowVisible = SpawnCall(Graph, USkinnedMeshComponent::StaticClass(), TEXT("ShowMaterialSection"), Base + FVector2D(680, -80), Result);
		UK2Node_CallFunction* ShowHidden = SpawnCall(Graph, USkinnedMeshComponent::StaticClass(), TEXT("ShowMaterialSection"), Base + FVector2D(680, 300), Result);
		if (!SwitchNode || !OwningNode || !ShowVisible || !ShowHidden)
		{
			return nullptr;
		}

		AddNode(OutNodes, SwitchNode);
		AddNode(OutNodes, OwningNode);
		AddNode(OutNodes, ShowVisible);
		AddNode(OutNodes, ShowHidden);

		for (UK2Node_CallFunction* ShowNode : { ShowVisible, ShowHidden })
		{
			SetDefaultValue(FindAnyPin(ShowNode, TEXT("MaterialID")), FString::FromInt(MaterialID));
			SetDefaultValue(FindAnyPin(ShowNode, TEXT("SectionIndex")), FString::FromInt(Entry.SectionIndex));
			SetDefaultValue(FindAnyPin(ShowNode, TEXT("LODIndex")), FString::FromInt(Entry.LODIndex));
			Connect(FindAnyPin(OwningNode, UEdGraphSchema_K2::PN_ReturnValue), FindSelfPin(ShowNode), Result, TEXT("OwningComponent -> ShowMaterialSection"));
		}
		SetDefaultValue(FindAnyPin(ShowVisible, TEXT("bShow")), TEXT("true"));
		SetDefaultValue(FindAnyPin(ShowHidden, TEXT("bShow")), TEXT("false"));

		Connect(ExecIn, GetSchema()->FindExecutionPin(*SwitchNode, EGPD_Input), Result, TEXT("Apply material -> Switch"));
		Connect(ValuePin, FindAnyPin(SwitchNode, TEXT("Selection")), Result, TEXT("State -> material switch"));
		Connect(FindPin(SwitchNode, TEXT("0"), EGPD_Output), GetSchema()->FindExecutionPin(*ShowVisible, EGPD_Input), Result, TEXT("State 0 -> visible"));
		Connect(FindPin(SwitchNode, TEXT("1"), EGPD_Output), GetSchema()->FindExecutionPin(*ShowHidden, EGPD_Input), Result, TEXT("State 1 -> hidden"));
		return GetSchema()->FindExecutionPin(*ShowHidden, EGPD_Output);
	}

	static UEdGraphPin* AddApplyMultiMaterialNodes(
		UEdGraph* Graph,
		const FHTToggleMenuEntry& Entry,
		UEdGraphPin* ExecIn,
		UEdGraphPin* ValuePin,
		const FVector2D Base,
		FHTToggleMenuWriteResult& Result,
		TArray<UEdGraphNode*>& OutNodes)
	{
		const int32 StateCount = Entry.MaterialIDs.Num() + 1;
		UK2Node_SwitchInteger* SwitchNode = SpawnSwitchOnInt(Graph, Base, StateCount);
		UK2Node_CallFunction* OwningNode = SpawnCall(Graph, UAnimInstance::StaticClass(), TEXT("GetOwningComponent"), Base + FVector2D(-120, 520), Result);
		if (!SwitchNode || !OwningNode)
		{
			return nullptr;
		}

		AddNode(OutNodes, SwitchNode);
		AddNode(OutNodes, OwningNode);
		Connect(ExecIn, GetSchema()->FindExecutionPin(*SwitchNode, EGPD_Input), Result, TEXT("Apply multi material -> Switch"));
		Connect(ValuePin, FindAnyPin(SwitchNode, TEXT("Selection")), Result, TEXT("State -> multi material switch"));

		UEdGraphPin* LastExecOut = nullptr;
		for (int32 StateIndex = 0; StateIndex < StateCount; ++StateIndex)
		{
			UK2Node_ExecutionSequence* Sequence = SpawnSequence(Graph, Base + FVector2D(520, -80 + StateIndex * 360), Entry.MaterialIDs.Num());
			if (!Sequence)
			{
				continue;
			}
			AddNode(OutNodes, Sequence);
			Connect(FindPin(SwitchNode, FName(*FString::FromInt(StateIndex)), EGPD_Output), FindPin(Sequence, UEdGraphSchema_K2::PN_Execute, EGPD_Input), Result, TEXT("Switch state -> show sequence"));

			for (int32 MaterialIndex = 0; MaterialIndex < Entry.MaterialIDs.Num(); ++MaterialIndex)
			{
				UK2Node_CallFunction* ShowNode = SpawnCall(Graph, USkinnedMeshComponent::StaticClass(), TEXT("ShowMaterialSection"), Base + FVector2D(1050, -170 + StateIndex * 360 + MaterialIndex * 170), Result);
				if (!ShowNode)
				{
					continue;
				}
				AddNode(OutNodes, ShowNode);
				SetDefaultValue(FindAnyPin(ShowNode, TEXT("MaterialID")), FString::FromInt(Entry.MaterialIDs[MaterialIndex]));
				SetDefaultValue(FindAnyPin(ShowNode, TEXT("SectionIndex")), FString::FromInt(Entry.SectionIndex));
				SetDefaultValue(FindAnyPin(ShowNode, TEXT("LODIndex")), FString::FromInt(Entry.LODIndex));
				SetDefaultValue(FindAnyPin(ShowNode, TEXT("bShow")), StateIndex == MaterialIndex ? TEXT("true") : TEXT("false"));
				Connect(FindAnyPin(OwningNode, UEdGraphSchema_K2::PN_ReturnValue), FindSelfPin(ShowNode), Result, TEXT("OwningComponent -> ShowMaterialSection"));
				Connect(Sequence->GetThenPinGivenIndex(MaterialIndex), GetSchema()->FindExecutionPin(*ShowNode, EGPD_Input), Result, TEXT("Material show sequence -> ShowMaterialSection"));
				LastExecOut = GetSchema()->FindExecutionPin(*ShowNode, EGPD_Output);
			}
		}
		return LastExecOut;
	}

	static UEdGraphPin* AddApplyMaterialVisibilityNodes(
		UEdGraph* Graph,
		const FHTToggleMenuEntry& Entry,
		UEdGraphPin* ExecIn,
		UEdGraphPin* ValuePin,
		const FVector2D Base,
		FHTToggleMenuWriteResult& Result,
		TArray<UEdGraphNode*>& OutNodes)
	{
		if (Entry.MaterialIDs.Num() > 1)
		{
			return AddApplyMultiMaterialNodes(Graph, Entry, ExecIn, ValuePin, Base, Result, OutNodes);
		}

		const int32 MaterialID = Entry.MaterialIDs.Num() > 0 ? Entry.MaterialIDs[0] : 0;
		return AddApplySingleMaterialNodes(Graph, Entry, MaterialID, ExecIn, ValuePin, Base, Result, OutNodes);
	}

	static UEdGraphPin* AddApplyTextureNodes(
		UEdGraph* Graph,
		const FHTToggleMenuEntry& Entry,
		UEdGraphPin* ExecIn,
		UEdGraphPin* ValuePin,
		const FVector2D Base,
		FHTToggleMenuWriteResult& Result,
		TArray<UEdGraphNode*>& OutNodes)
	{
		TArray<UTexture*> Textures;
		for (const TSoftObjectPtr<UTexture>& TexturePtr : Entry.Textures)
		{
			if (UTexture* Texture = TexturePtr.LoadSynchronous())
			{
				Textures.Add(Texture);
			}
		}
		if (Textures.Num() == 0)
		{
			Result.Warnings.Add(FString::Printf(TEXT("Skipped texture apply nodes for %s: no textures loaded."), *Entry.ToggleVariableName.ToString()));
			return ExecIn;
		}

		const TArray<int32> MaterialElementIndices = GetMaterialElementIndices(Entry);
		const TArray<FName> MIDVariables = BuildMIDVariableNames(Entry, MaterialElementIndices);
		UK2Node_SwitchInteger* SwitchNode = SpawnSwitchOnInt(Graph, Base, Textures.Num());
		if (!SwitchNode || MIDVariables.Num() != MaterialElementIndices.Num())
		{
			return nullptr;
		}
		AddNode(OutNodes, SwitchNode);
		Connect(ExecIn, GetSchema()->FindExecutionPin(*SwitchNode, EGPD_Input), Result, TEXT("Apply texture -> Switch"));
		Connect(ValuePin, FindAnyPin(SwitchNode, TEXT("Selection")), Result, TEXT("State -> texture switch"));

		TArray<UK2Node_VariableGet*> GetMIDNodes;
		for (int32 MaterialIndex = 0; MaterialIndex < MIDVariables.Num(); ++MaterialIndex)
		{
			UK2Node_VariableGet* GetMID = SpawnVariableGet(Graph, MIDVariables[MaterialIndex], nullptr, Base + FVector2D(1000 + MaterialIndex * 520, Textures.Num() * 360 + 120));
			if (!GetMID)
			{
				continue;
			}
			GetMIDNodes.Add(GetMID);
			AddNode(OutNodes, GetMID);
		}

		UEdGraphPin* LastExecOut = nullptr;
		for (int32 TextureIndex = 0; TextureIndex < Textures.Num(); ++TextureIndex)
		{
			UEdGraphPin* StateExec = FindPin(SwitchNode, FName(*FString::FromInt(TextureIndex)), EGPD_Output);
			UK2Node_ExecutionSequence* Sequence = nullptr;
			if (MIDVariables.Num() > 1)
			{
				Sequence = SpawnSequence(Graph, Base + FVector2D(520, -80 + TextureIndex * 360), MIDVariables.Num());
				AddNode(OutNodes, Sequence);
				Connect(StateExec, FindPin(Sequence, UEdGraphSchema_K2::PN_Execute, EGPD_Input), Result, TEXT("Texture state -> material sequence"));
			}

			for (int32 MaterialIndex = 0; MaterialIndex < GetMIDNodes.Num(); ++MaterialIndex)
			{
				UK2Node_CallFunction* SetTexture = SpawnCall(Graph, UMaterialInstanceDynamic::StaticClass(), TEXT("SetTextureParameterValue"), Base + FVector2D(1050 + MaterialIndex * 520, -80 + TextureIndex * 360), Result);
				if (!SetTexture)
				{
					continue;
				}
				AddNode(OutNodes, SetTexture);
				SetDefaultValue(FindAnyPin(SetTexture, TEXT("ParameterName")), Entry.TextureParameterName.ToString());
				SetDefaultObject(FindAnyPin(SetTexture, TEXT("Value")), Textures[TextureIndex]);
				Connect(FindAnyPin(GetMIDNodes[MaterialIndex], MIDVariables[MaterialIndex]), FindSelfPin(SetTexture), Result, TEXT("MID -> SetTexture target"));
				if (Sequence)
				{
					Connect(Sequence->GetThenPinGivenIndex(MaterialIndex), GetSchema()->FindExecutionPin(*SetTexture, EGPD_Input), Result, TEXT("Material sequence -> SetTexture"));
				}
				else
				{
					Connect(StateExec, GetSchema()->FindExecutionPin(*SetTexture, EGPD_Input), Result, TEXT("Texture state -> SetTexture"));
				}
				LastExecOut = GetSchema()->FindExecutionPin(*SetTexture, EGPD_Output);
			}
		}
		return LastExecOut;
	}

	static UEdGraphPin* AddApplyMaterialSwitchNodes(
		UEdGraph* Graph,
		const FHTToggleMenuEntry& Entry,
		UEdGraphPin* ExecIn,
		UEdGraphPin* ValuePin,
		const FVector2D Base,
		FHTToggleMenuWriteResult& Result,
		TArray<UEdGraphNode*>& OutNodes)
	{
		TArray<UMaterialInterface*> Materials;
		for (const TSoftObjectPtr<UMaterialInterface>& MaterialPtr : Entry.MaterialInterfaces)
		{
			if (UMaterialInterface* Material = MaterialPtr.LoadSynchronous())
			{
				Materials.Add(Material);
			}
		}
		if (Materials.Num() == 0)
		{
			Result.Warnings.Add(FString::Printf(TEXT("Skipped material apply nodes for %s: no materials loaded."), *Entry.ToggleVariableName.ToString()));
			return ExecIn;
		}

		const TArray<int32> MaterialElementIndices = GetMaterialElementIndices(Entry);
		UK2Node_SwitchInteger* SwitchNode = SpawnSwitchOnInt(Graph, Base, Materials.Num());
		UK2Node_CallFunction* OwningNode = SpawnCall(Graph, UAnimInstance::StaticClass(), TEXT("GetOwningComponent"), Base + FVector2D(-120, Materials.Num() * 360 + 120), Result);
		if (!SwitchNode || !OwningNode)
		{
			return nullptr;
		}
		AddNode(OutNodes, SwitchNode);
		AddNode(OutNodes, OwningNode);
		Connect(ExecIn, GetSchema()->FindExecutionPin(*SwitchNode, EGPD_Input), Result, TEXT("Apply material interface -> Switch"));
		Connect(ValuePin, FindAnyPin(SwitchNode, TEXT("Selection")), Result, TEXT("State -> material interface switch"));

		UEdGraphPin* LastExecOut = nullptr;
		for (int32 MaterialStateIndex = 0; MaterialStateIndex < Materials.Num(); ++MaterialStateIndex)
		{
			UEdGraphPin* StateExec = FindPin(SwitchNode, FName(*FString::FromInt(MaterialStateIndex)), EGPD_Output);
			UK2Node_ExecutionSequence* Sequence = nullptr;
			if (MaterialElementIndices.Num() > 1)
			{
				Sequence = SpawnSequence(Graph, Base + FVector2D(520, -80 + MaterialStateIndex * 360), MaterialElementIndices.Num());
				AddNode(OutNodes, Sequence);
				Connect(StateExec, FindPin(Sequence, UEdGraphSchema_K2::PN_Execute, EGPD_Input), Result, TEXT("Material state -> slot sequence"));
			}

			for (int32 MaterialSlotIndex = 0; MaterialSlotIndex < MaterialElementIndices.Num(); ++MaterialSlotIndex)
			{
				UK2Node_CallFunction* SetMaterial = SpawnCall(Graph, UPrimitiveComponent::StaticClass(), TEXT("SetMaterial"), Base + FVector2D(1050 + MaterialSlotIndex * 520, -80 + MaterialStateIndex * 360), Result);
				if (!SetMaterial)
				{
					continue;
				}
				AddNode(OutNodes, SetMaterial);
				SetDefaultValue(FindAnyPin(SetMaterial, TEXT("ElementIndex")), FString::FromInt(MaterialElementIndices[MaterialSlotIndex]));
				SetDefaultObject(FindAnyPin(SetMaterial, TEXT("Material")), Materials[MaterialStateIndex]);
				Connect(FindAnyPin(OwningNode, UEdGraphSchema_K2::PN_ReturnValue), FindSelfPin(SetMaterial), Result, TEXT("OwningComponent -> SetMaterial"));
				if (Sequence)
				{
					Connect(Sequence->GetThenPinGivenIndex(MaterialSlotIndex), GetSchema()->FindExecutionPin(*SetMaterial, EGPD_Input), Result, TEXT("Slot sequence -> SetMaterial"));
				}
				else
				{
					Connect(StateExec, GetSchema()->FindExecutionPin(*SetMaterial, EGPD_Input), Result, TEXT("Material state -> SetMaterial"));
				}
				LastExecOut = GetSchema()->FindExecutionPin(*SetMaterial, EGPD_Output);
			}
		}
		return LastExecOut;
	}

	static UEdGraphPin* AddApplyEntryNodes(
		UEdGraph* Graph,
		const FHTToggleMenuEntry& Entry,
		UEdGraphPin* ExecIn,
		UEdGraphPin* ValuePin,
		const FVector2D Base,
		FHTToggleMenuWriteResult& Result,
		TArray<UEdGraphNode*>& OutNodes)
	{
		switch (Entry.Mode)
		{
		case EHTToggleMenuEntryMode::TextureSwitch:
			return AddApplyTextureNodes(Graph, Entry, ExecIn, ValuePin, Base, Result, OutNodes);
		case EHTToggleMenuEntryMode::MaterialSwitch:
			return AddApplyMaterialSwitchNodes(Graph, Entry, ExecIn, ValuePin, Base, Result, OutNodes);
		case EHTToggleMenuEntryMode::MaterialVisibility:
		default:
			return AddApplyMaterialVisibilityNodes(Graph, Entry, ExecIn, ValuePin, Base, Result, OutNodes);
		}
	}

	static void ConfigureSaveSlotPins(UK2Node_CallFunction* Node, const FString& SlotName)
	{
		SetDefaultValue(FindAnyPin(Node, TEXT("SlotName")), SlotName);
		SetDefaultValue(FindAnyPin(Node, TEXT("UserIndex")), TEXT("0"));
	}

	static void AddCycleEntryCase(
		UEdGraph* Graph,
		UClass* SaveClass,
		const FHTToggleMenuEntry& Entry,
		const int32 Step,
		UEdGraphPin* ExecIn,
		const FVector2D Base,
		TArray<UEdGraphNode*>& OutNodes,
		FHTToggleMenuWriteResult& Result)
	{
		const int32 StateCount = FMath::Max(1, Entry.GetStateCount());
		const int32 AddValue = Step >= 0 ? Step : StateCount - 1;
		UK2Node_VariableGet* GetAnimValue = SpawnVariableGet(Graph, Entry.ToggleVariableName, nullptr, Base + FVector2D(0, 200));
		UK2Node_CallFunction* AddNode = SpawnCall(Graph, UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"), Base + FVector2D(280, 180), Result);
		UK2Node_CallFunction* ModNode = SpawnCall(Graph, UKismetMathLibrary::StaticClass(), TEXT("Percent_IntInt"), Base + FVector2D(560, 180), Result);
		UK2Node_VariableSet* SetAnimValue = SpawnVariableSet(Graph, Entry.ToggleVariableName, nullptr, Base + FVector2D(860, 0));
		UK2Node_CallFunction* CreateSave = SpawnCall(Graph, UGameplayStatics::StaticClass(), TEXT("CreateSaveGameObject"), Base + FVector2D(1200, 0), Result);
		UK2Node_VariableSet* SetSaveValue = SpawnVariableSet(Graph, Entry.GetEffectiveSaveVariableName(), SaveClass, Base + FVector2D(1540, 0));
		UK2Node_CallFunction* SaveSlot = SpawnCall(Graph, UGameplayStatics::StaticClass(), TEXT("SaveGameToSlot"), Base + FVector2D(1880, 0), Result);

		AddNodes(OutNodes, GetAnimValue, AddNode, ModNode, SetAnimValue, CreateSave, SetSaveValue, SaveSlot);
		if (!GetAnimValue || !AddNode || !ModNode || !SetAnimValue || !CreateSave || !SetSaveValue || !SaveSlot)
		{
			return;
		}

		SetDefaultValue(FindAnyPin(AddNode, TEXT("B")), FString::FromInt(AddValue));
		SetDefaultValue(FindAnyPin(ModNode, TEXT("B")), FString::FromInt(StateCount));
		SetDefaultObject(FindAnyPin(CreateSave, TEXT("SaveGameClass")), SaveClass);
		ConfigureSaveSlotPins(SaveSlot, Entry.GetEffectiveSlotName());
		Connect(ExecIn, GetSchema()->FindExecutionPin(*SetAnimValue, EGPD_Input), Result, TEXT("Entry case -> Set Anim"));
		Connect(FindAnyPin(GetAnimValue, Entry.ToggleVariableName), FindAnyPin(AddNode, TEXT("A")), Result, TEXT("Anim value -> Add"));
		Connect(FindAnyPin(AddNode, UEdGraphSchema_K2::PN_ReturnValue), FindAnyPin(ModNode, TEXT("A")), Result, TEXT("Add -> Percent"));
		Connect(FindAnyPin(ModNode, UEdGraphSchema_K2::PN_ReturnValue), FindAnyPin(SetAnimValue, Entry.ToggleVariableName), Result, TEXT("Percent -> Set Anim"));
		Connect(GetSchema()->FindExecutionPin(*SetAnimValue, EGPD_Output), GetSchema()->FindExecutionPin(*CreateSave, EGPD_Input), Result, TEXT("Set Anim -> Create Save"));
		Connect(GetSchema()->FindExecutionPin(*CreateSave, EGPD_Output), GetSchema()->FindExecutionPin(*SetSaveValue, EGPD_Input), Result, TEXT("Create Save -> Set Save"));
		Connect(FindAnyPin(CreateSave, UEdGraphSchema_K2::PN_ReturnValue), FindSelfPin(SetSaveValue), Result, TEXT("Save object -> Set Save target"));
		Connect(FindSetOutputPin(SetAnimValue), FindAnyPin(SetSaveValue, Entry.GetEffectiveSaveVariableName()), Result, TEXT("Anim output -> Save variable"));
		Connect(GetSchema()->FindExecutionPin(*SetSaveValue, EGPD_Output), GetSchema()->FindExecutionPin(*SaveSlot, EGPD_Input), Result, TEXT("Set Save -> SaveGameToSlot"));
		Connect(FindAnyPin(CreateSave, UEdGraphSchema_K2::PN_ReturnValue), FindAnyPin(SaveSlot, TEXT("SaveGameObject")), Result, TEXT("Save object -> SaveGameToSlot"));

		AddApplyEntryNodes(Graph, Entry, GetSchema()->FindExecutionPin(*SaveSlot, EGPD_Output), FindSetOutputPin(SetAnimValue), Base + FVector2D(2260, 0), Result, OutNodes);
	}

	static FString MakeSafeNamePart(FString Value)
	{
		Value.TrimStartAndEndInline();
		for (TCHAR& Character : Value)
		{
			if (!FChar::IsAlnum(Character) && Character != TEXT('_'))
			{
				Character = TEXT('_');
			}
		}
		return Value.IsEmpty() ? TEXT("Menu") : Value;
	}

	static TArray<TSharedPtr<FJsonValue>> MakeIntJsonArray(const TArray<int32>& Values)
	{
		TArray<TSharedPtr<FJsonValue>> JsonValues;
		for (const int32 Value : Values)
		{
			JsonValues.Add(MakeShared<FJsonValueNumber>(Value));
		}
		return JsonValues;
	}

	static TArray<TSharedPtr<FJsonValue>> MakeNameJsonArray(const TArray<FName>& Values)
	{
		TArray<TSharedPtr<FJsonValue>> JsonValues;
		for (const FName& Value : Values)
		{
			JsonValues.Add(MakeShared<FJsonValueString>(Value.IsNone() ? FString() : Value.ToString()));
		}
		return JsonValues;
	}

	static TArray<TSharedPtr<FJsonValue>> MakeTextJsonArray(const TArray<FText>& Values)
	{
		TArray<TSharedPtr<FJsonValue>> JsonValues;
		for (const FText& Value : Values)
		{
			JsonValues.Add(MakeShared<FJsonValueString>(Value.ToString()));
		}
		return JsonValues;
	}

	template <typename ObjectType>
	static TArray<TSharedPtr<FJsonValue>> MakeSoftObjectJsonArray(const TArray<TSoftObjectPtr<ObjectType>>& Values)
	{
		TArray<TSharedPtr<FJsonValue>> JsonValues;
		for (const TSoftObjectPtr<ObjectType>& Value : Values)
		{
			JsonValues.Add(MakeShared<FJsonValueString>(Value.ToSoftObjectPath().ToString()));
		}
		return JsonValues;
	}

	template <typename ObjectType>
	static FString SoftObjectPathString(const TSoftObjectPtr<ObjectType>& Value)
	{
		return Value.ToSoftObjectPath().ToString();
	}

	static FString BuildGeneratedEntriesJson(const TArray<FHTToggleMenuEntry>& Entries)
	{
		TSharedRef<FJsonObject> RootObject = MakeShared<FJsonObject>();
		TArray<TSharedPtr<FJsonValue>> EntryValues;

		for (const FHTToggleMenuEntry& Entry : Entries)
		{
			TSharedRef<FJsonObject> EntryObject = MakeShared<FJsonObject>();
			EntryObject->SetStringField(TEXT("displayName"), Entry.GetEffectiveDisplayName().ToString());
			EntryObject->SetStringField(TEXT("toggleVariableName"), Entry.ToggleVariableName.IsNone() ? FString() : Entry.ToggleVariableName.ToString());
			EntryObject->SetStringField(TEXT("saveVariableName"), Entry.GetEffectiveSaveVariableName().IsNone() ? FString() : Entry.GetEffectiveSaveVariableName().ToString());
			EntryObject->SetStringField(TEXT("slotName"), Entry.GetEffectiveSlotName());
			EntryObject->SetNumberField(TEXT("mode"), static_cast<int32>(Entry.Mode));
			EntryObject->SetArrayField(TEXT("materialIDs"), MakeIntJsonArray(Entry.MaterialIDs));
			EntryObject->SetNumberField(TEXT("sectionIndex"), Entry.SectionIndex);
			EntryObject->SetNumberField(TEXT("lodIndex"), Entry.LODIndex);
			EntryObject->SetArrayField(TEXT("materialElementIndices"), MakeIntJsonArray(Entry.MaterialElementIndices));
			EntryObject->SetStringField(TEXT("sourceMaterial"), SoftObjectPathString(Entry.SourceMaterial));
			EntryObject->SetStringField(TEXT("textureParameterName"), Entry.TextureParameterName.IsNone() ? FString() : Entry.TextureParameterName.ToString());
			EntryObject->SetArrayField(TEXT("textures"), MakeSoftObjectJsonArray(Entry.Textures));
			EntryObject->SetArrayField(TEXT("materialInterfaces"), MakeSoftObjectJsonArray(Entry.MaterialInterfaces));
			EntryObject->SetArrayField(TEXT("midVariableNames"), MakeNameJsonArray(Entry.MIDVariableNames));
			EntryObject->SetArrayField(TEXT("stateLabels"), MakeTextJsonArray(Entry.StateLabels));
			EntryObject->SetStringField(TEXT("hotkeyHint"), Entry.HotkeyHint);
			EntryObject->SetStringField(TEXT("componentTag"), Entry.ComponentTag.IsNone() ? FString() : Entry.ComponentTag.ToString());
			EntryObject->SetNumberField(TEXT("defaultState"), Entry.DefaultState);
			EntryObject->SetBoolField(TEXT("visibleInMenu"), Entry.bVisibleInMenu);

			EntryValues.Add(MakeShared<FJsonValueObject>(EntryObject));
		}

		RootObject->SetArrayField(TEXT("entries"), EntryValues);

		FString Output;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
			TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Output);
		FJsonSerializer::Serialize(RootObject, Writer);
		return Output;
	}

	static FString BuildMenuWidgetAssetName(const UBlueprint* AnimBlueprint)
	{
		const FString SourceName = AnimBlueprint ? AnimBlueprint->GetName() : TEXT("Anim");
		return TEXT("WBP_HTToggleMenu_") + MakeSafeNamePart(SourceName);
	}

	static FString BuildMenuWidgetPackageName(const UBlueprint* AnimBlueprint, FString& OutAssetName)
	{
		OutAssetName = BuildMenuWidgetAssetName(AnimBlueprint);
		const FString AnimPackageName = AnimBlueprint && AnimBlueprint->GetOutermost()
			? AnimBlueprint->GetOutermost()->GetName()
			: FString(TEXT("/Game"));
		return FPackageName::GetLongPackagePath(AnimPackageName) / OutAssetName;
	}

	static FString BuildMenuInterfaceAssetName(const UBlueprint* AnimBlueprint)
	{
		const FString SourceName = AnimBlueprint ? AnimBlueprint->GetName() : TEXT("Anim");
		return TEXT("BPI_HTToggleMenuTarget_") + MakeSafeNamePart(SourceName);
	}

	static FString BuildMenuInterfacePackageName(const UBlueprint* AnimBlueprint, FString& OutAssetName)
	{
		OutAssetName = BuildMenuInterfaceAssetName(AnimBlueprint);
		const FString AnimPackageName = AnimBlueprint && AnimBlueprint->GetOutermost()
			? AnimBlueprint->GetOutermost()->GetName()
			: FString(TEXT("/Game"));
		return FPackageName::GetLongPackagePath(AnimPackageName) / OutAssetName;
	}

	static UWidgetBlueprint* LoadGeneratedMenuWidgetBlueprint(UBlueprint* AnimBlueprint)
	{
		FString AssetName;
		const FString PackageName = BuildMenuWidgetPackageName(AnimBlueprint, AssetName);
		const FString ObjectPath = PackageName + TEXT(".") + AssetName;
		return LoadObject<UWidgetBlueprint>(nullptr, *ObjectPath);
	}

	static UBlueprint* LoadGeneratedMenuInterfaceBlueprint(UBlueprint* AnimBlueprint)
	{
		FString AssetName;
		const FString PackageName = BuildMenuInterfacePackageName(AnimBlueprint, AssetName);
		const FString ObjectPath = PackageName + TEXT(".") + AssetName;
		return LoadObject<UBlueprint>(nullptr, *ObjectPath);
	}

	static bool DeleteAssetObject(UObject* Object, const FString& Label, FHTToggleMenuWriteResult& Result)
	{
		if (!Object)
		{
			Result.Messages.Add(FString::Printf(TEXT("No generated %s asset was found to delete."), *Label));
			return true;
		}

		const FString ObjectPath = Object->GetPathName();
		TArray<UObject*> ObjectsToDelete;
		ObjectsToDelete.Add(Object);
		const int32 DeletedCount = ObjectTools::DeleteObjectsUnchecked(ObjectsToDelete);
		if (DeletedCount > 0)
		{
			Result.Messages.Add(FString::Printf(TEXT("Deleted generated %s asset: %s"), *Label, *ObjectPath));
			return true;
		}

		Result.Errors.Add(FString::Printf(TEXT("Failed to delete generated %s asset: %s"), *Label, *ObjectPath));
		return false;
	}

	static bool DeleteGeneratedMenuWidgetAsset(UBlueprint* AnimBlueprint, FHTToggleMenuWriteResult& Result)
	{
		return DeleteAssetObject(LoadGeneratedMenuWidgetBlueprint(AnimBlueprint), TEXT("menu Widget Blueprint"), Result);
	}

	static bool DeleteGeneratedMenuInterfaceAsset(UBlueprint* AnimBlueprint, FHTToggleMenuWriteResult& Result)
	{
		return DeleteAssetObject(LoadGeneratedMenuInterfaceBlueprint(AnimBlueprint), TEXT("menu Blueprint Interface"), Result);
	}

	static UEdGraph* FindFunctionGraph(UBlueprint* Blueprint, const FName FunctionName)
	{
		if (!Blueprint)
		{
			return nullptr;
		}

		for (UEdGraph* Graph : Blueprint->FunctionGraphs)
		{
			if (Graph && Graph->GetFName() == FunctionName)
			{
				return Graph;
			}
		}
		return nullptr;
	}

	static FEdGraphPinType MakeIntPinType()
	{
		FEdGraphPinType PinType;
		PinType.PinCategory = UEdGraphSchema_K2::PC_Int;
		return PinType;
	}

	static bool EnsureInterfaceCycleFunction(UBlueprint* InterfaceBlueprint, FHTToggleMenuWriteResult& Result)
	{
		if (!InterfaceBlueprint)
		{
			Result.Errors.Add(TEXT("Menu Blueprint Interface is not valid."));
			return false;
		}

		UEdGraph* Graph = FindFunctionGraph(InterfaceBlueprint, InterfaceCycleFunction);
		if (!Graph)
		{
			Graph = FBlueprintEditorUtils::CreateNewGraph(
				InterfaceBlueprint,
				InterfaceCycleFunction,
				UEdGraph::StaticClass(),
				UEdGraphSchema_K2::StaticClass());
			FBlueprintEditorUtils::AddFunctionGraph<UClass>(InterfaceBlueprint, Graph, true, nullptr);
		}

		if (!Graph)
		{
			Result.Errors.Add(TEXT("Failed to create HT menu interface function graph."));
			return false;
		}

		TArray<UK2Node_FunctionEntry*> EntryNodes;
		Graph->GetNodesOfClass<UK2Node_FunctionEntry>(EntryNodes);
		if (EntryNodes.Num() == 0 || !EntryNodes[0])
		{
			Result.Errors.Add(TEXT("HT menu interface function has no entry node."));
			return false;
		}

		UK2Node_FunctionEntry* EntryNode = EntryNodes[0];
		if (!FindAnyPin(EntryNode, InterfaceEntryIndexPin))
		{
			EntryNode->Modify();
			EntryNode->CreateUserDefinedPin(InterfaceEntryIndexPin, MakeIntPinType(), EGPD_Output, false);
			EntryNode->ReconstructNode();
		}

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(InterfaceBlueprint);
		FKismetEditorUtilities::CompileBlueprint(InterfaceBlueprint);
		if (InterfaceBlueprint->Status == BS_Error)
		{
			Result.Errors.Add(TEXT("Generated menu Blueprint Interface has compile errors."));
			return false;
		}

		return true;
	}

	static UBlueprint* CreateFreshMenuInterfaceBlueprint(UBlueprint* AnimBlueprint, FHTToggleMenuWriteResult& Result)
	{
		FString AssetName;
		const FString PackageName = BuildMenuInterfacePackageName(AnimBlueprint, AssetName);
		const FString ObjectPath = PackageName + TEXT(".") + AssetName;

		UPackage* Package = CreatePackage(*PackageName);
		if (!Package)
		{
			Result.Errors.Add(FString::Printf(TEXT("Failed to create interface package: %s"), *PackageName));
			return nullptr;
		}
		Package->FullyLoad();

		UBlueprintInterfaceFactory* Factory = NewObject<UBlueprintInterfaceFactory>();
		UBlueprint* InterfaceBlueprint = Cast<UBlueprint>(Factory->FactoryCreateNew(
			UBlueprint::StaticClass(),
			Package,
			FName(*AssetName),
			RF_Public | RF_Standalone | RF_Transactional,
			nullptr,
			GWarn,
			NAME_None));
		if (!InterfaceBlueprint)
		{
			Result.Errors.Add(FString::Printf(TEXT("Failed to create Blueprint Interface: %s"), *ObjectPath));
			return nullptr;
		}

		FAssetRegistryModule::AssetCreated(InterfaceBlueprint);
		Package->MarkPackageDirty();
		Result.Messages.Add(FString::Printf(TEXT("Created menu Blueprint Interface: %s"), *ObjectPath));

		return EnsureInterfaceCycleFunction(InterfaceBlueprint, Result) ? InterfaceBlueprint : nullptr;
	}

	static bool BlueprintImplementsInterface(UBlueprint* Blueprint, UClass* InterfaceClass)
	{
		if (!Blueprint || !InterfaceClass)
		{
			return false;
		}

		for (const FBPInterfaceDescription& InterfaceDesc : Blueprint->ImplementedInterfaces)
		{
			if (InterfaceDesc.Interface == InterfaceClass)
			{
				return true;
			}
		}
		return false;
	}

	static bool EnsureAnimBlueprintImplementsInterface(UBlueprint* AnimBlueprint, UBlueprint* InterfaceBlueprint, FHTToggleMenuWriteResult& Result)
	{
		UClass* InterfaceClass = InterfaceBlueprint && InterfaceBlueprint->GeneratedClass
			? InterfaceBlueprint->GeneratedClass.Get()
			: (InterfaceBlueprint ? InterfaceBlueprint->SkeletonGeneratedClass.Get() : nullptr);
		if (!AnimBlueprint || !InterfaceClass)
		{
			Result.Errors.Add(TEXT("Could not resolve generated menu interface class."));
			return false;
		}

		if (BlueprintImplementsInterface(AnimBlueprint, InterfaceClass))
		{
			return true;
		}

		if (!FBlueprintEditorUtils::ImplementNewInterface(AnimBlueprint, InterfaceClass->GetClassPathName()))
		{
			Result.Errors.Add(TEXT("Failed to add generated menu interface to the Anim Blueprint."));
			return false;
		}

		Result.Messages.Add(FString::Printf(TEXT("Anim Blueprint now implements: %s"), *InterfaceClass->GetName()));
		return true;
	}

	static void RemoveGeneratedMenuInterfaceIfPresent(UBlueprint* AnimBlueprint, FHTToggleMenuWriteResult& Result)
	{
		UBlueprint* InterfaceBlueprint = LoadGeneratedMenuInterfaceBlueprint(AnimBlueprint);
		UClass* InterfaceClass = InterfaceBlueprint && InterfaceBlueprint->GeneratedClass
			? InterfaceBlueprint->GeneratedClass.Get()
			: (InterfaceBlueprint ? InterfaceBlueprint->SkeletonGeneratedClass.Get() : nullptr);
		if (!AnimBlueprint || !InterfaceClass || !BlueprintImplementsInterface(AnimBlueprint, InterfaceClass))
		{
			return;
		}

		FBlueprintEditorUtils::RemoveInterface(AnimBlueprint, InterfaceClass->GetClassPathName(), false);
		Result.Messages.Add(FString::Printf(TEXT("Removed generated menu interface from Anim Blueprint: %s"), *InterfaceClass->GetName()));
	}

	static UWidgetBlueprint* FindOrCreateMenuWidgetBlueprint(UBlueprint* AnimBlueprint, FHTToggleMenuWriteResult& Result)
	{
		FString AssetName;
		const FString PackageName = BuildMenuWidgetPackageName(AnimBlueprint, AssetName);
		const FString ObjectPath = PackageName + TEXT(".") + AssetName;

		if (UWidgetBlueprint* ExistingWidget = LoadObject<UWidgetBlueprint>(nullptr, *ObjectPath))
		{
			Result.Messages.Add(FString::Printf(TEXT("Updating menu Widget Blueprint: %s"), *ObjectPath));
			return ExistingWidget;
		}

		UPackage* Package = CreatePackage(*PackageName);
		if (!Package)
		{
			Result.Errors.Add(FString::Printf(TEXT("Failed to create widget package: %s"), *PackageName));
			return nullptr;
		}
		Package->FullyLoad();

		UWidgetBlueprintFactory* Factory = NewObject<UWidgetBlueprintFactory>();
		Factory->ParentClass = UUserWidget::StaticClass();
		UWidgetBlueprint* WidgetBlueprint = Cast<UWidgetBlueprint>(Factory->FactoryCreateNew(
			UWidgetBlueprint::StaticClass(),
			Package,
			FName(*AssetName),
			RF_Public | RF_Standalone | RF_Transactional,
			nullptr,
			GWarn));
		if (!WidgetBlueprint)
		{
			Result.Errors.Add(FString::Printf(TEXT("Failed to create Widget Blueprint: %s"), *ObjectPath));
			return nullptr;
		}

		FAssetRegistryModule::AssetCreated(WidgetBlueprint);
		Package->MarkPackageDirty();
		Result.Messages.Add(FString::Printf(TEXT("Created menu Widget Blueprint: %s"), *ObjectPath));
		return WidgetBlueprint;
	}

	static void ResetWidgetTree(UWidgetBlueprint* WidgetBlueprint)
	{
		if (!WidgetBlueprint)
		{
			return;
		}

		WidgetBlueprint->Modify();
		if (!WidgetBlueprint->WidgetTree)
		{
			WidgetBlueprint->WidgetTree = NewObject<UWidgetTree>(WidgetBlueprint, TEXT("WidgetTree"), RF_Transactional);
		}
		else
		{
			WidgetBlueprint->WidgetTree->Modify();
			TArray<UWidget*> OldWidgets;
			WidgetBlueprint->WidgetTree->GetAllWidgets(OldWidgets);
			for (UWidget* OldWidget : OldWidgets)
			{
				if (OldWidget)
				{
					OldWidget->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_ForceNoResetLoaders | REN_DoNotDirty);
				}
			}
			WidgetBlueprint->WidgetTree->RootWidget = nullptr;
		}

		WidgetBlueprint->Bindings.Reset();
	}

	static void ConfigureButtonStyle(UButton* Button)
	{
		if (!Button)
		{
			return;
		}

		FButtonStyle Style = Button->GetStyle();
		Style.Normal.TintColor = FSlateColor(FLinearColor(0.075f, 0.090f, 0.105f, 0.88f));
		Style.Hovered.TintColor = FSlateColor(FLinearColor(0.12f, 0.19f, 0.22f, 0.96f));
		Style.Pressed.TintColor = FSlateColor(FLinearColor(0.72f, 0.42f, 0.19f, 1.0f));
		Style.Disabled.TintColor = FSlateColor(FLinearColor(0.045f, 0.052f, 0.060f, 0.74f));
		Style.NormalPadding = FMargin(12.0f, 8.0f);
		Style.PressedPadding = FMargin(13.0f, 9.0f, 11.0f, 7.0f);
		Button->SetStyle(Style);
		Button->SetBackgroundColor(FLinearColor::White);
		Button->SetColorAndOpacity(FLinearColor::White);
		Button->bIsVariable = true;
	}

	static UObject* GetMenuFont()
	{
		static UObject* FontObject = StaticLoadObject(UObject::StaticClass(), nullptr, TEXT("/Engine/EngineFonts/Roboto.Roboto"));
		if (!FontObject)
		{
			FontObject = StaticLoadObject(UObject::StaticClass(), nullptr, TEXT("/Engine/EngineFonts/RobotoDistanceField.RobotoDistanceField"));
		}
		return FontObject;
	}

	static FSlateFontInfo MakeFont(const int32 Size, const FName Typeface = NAME_None, const int32 OutlineSize = 0)
	{
		FFontOutlineSettings Outline;
		Outline.OutlineSize = OutlineSize;
		Outline.OutlineColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.82f);
		return FSlateFontInfo(GetMenuFont(), static_cast<float>(Size), Typeface, Outline);
	}

	static bool BuildMenuWidgetTree(UWidgetBlueprint* WidgetBlueprint, const TArray<FHTToggleMenuEntry>& Entries, const FString& MenuTitle, FHTToggleMenuWriteResult& Result)
	{
		if (!WidgetBlueprint || !WidgetBlueprint->WidgetTree)
		{
			Result.Errors.Add(TEXT("Menu Widget Blueprint has no WidgetTree."));
			return false;
		}

		UWidgetTree* Tree = WidgetBlueprint->WidgetTree;
		UCanvasPanel* Root = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
		UBorder* PanelBackground = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("MenuPanelBackground"));
		UBorder* TitleAccent = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("MenuTitleAccent"));
		UBorder* HeaderLine = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("MenuHeaderLine"));
		UTextBlock* Title = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("MenuTitle"));
		UTextBlock* Hint = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("MenuHint"));
		if (!Root || !PanelBackground || !TitleAccent || !HeaderLine || !Title || !Hint)
		{
			Result.Errors.Add(TEXT("Failed to construct menu widget hierarchy."));
			return false;
		}

		Tree->RootWidget = Root;

		const int32 ColumnCount = Entries.Num() <= 1 ? 1 : 2;
		const int32 RowCount = FMath::Max(1, FMath::CeilToInt(static_cast<float>(Entries.Num()) / static_cast<float>(ColumnCount)));
		const float ButtonWidth = ColumnCount == 1 ? 300.0f : 260.0f;
		const float ButtonHeight = 48.0f;
		const float Gap = 9.0f;
		const float PanelPadding = 16.0f;
		const float HeaderHeight = 58.0f;
		const float PanelWidth = PanelPadding * 2.0f + ColumnCount * ButtonWidth + FMath::Max(0, ColumnCount - 1) * Gap;
		const float PanelHeight = PanelPadding * 2.0f + HeaderHeight + RowCount * ButtonHeight + FMath::Max(0, RowCount - 1) * Gap;
		const float StartLeft = 36.0f;
		const float StartTop = 128.0f;
		const float ContentLeft = StartLeft + PanelPadding;
		const float ContentTop = StartTop + PanelPadding;

		PanelBackground->SetBrushColor(FLinearColor(0.025f, 0.034f, 0.043f, 0.78f));
		PanelBackground->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UCanvasPanelSlot* PanelSlot = Cast<UCanvasPanelSlot>(Root->AddChild(PanelBackground)))
		{
			PanelSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
			PanelSlot->SetAlignment(FVector2D(0.0f, 0.0f));
			PanelSlot->SetPosition(FVector2D(StartLeft, StartTop));
			PanelSlot->SetSize(FVector2D(PanelWidth, PanelHeight));
			PanelSlot->SetZOrder(0);
		}

		TitleAccent->SetBrushColor(FLinearColor(0.06f, 0.72f, 0.78f, 0.90f));
		TitleAccent->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UCanvasPanelSlot* AccentSlot = Cast<UCanvasPanelSlot>(Root->AddChild(TitleAccent)))
		{
			AccentSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
			AccentSlot->SetAlignment(FVector2D(0.0f, 0.0f));
			AccentSlot->SetPosition(FVector2D(StartLeft, StartTop));
			AccentSlot->SetSize(FVector2D(5.0f, PanelHeight));
			AccentSlot->SetZOrder(1);
		}

		HeaderLine->SetBrushColor(FLinearColor(0.68f, 0.78f, 0.82f, 0.38f));
		HeaderLine->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UCanvasPanelSlot* LineSlot = Cast<UCanvasPanelSlot>(Root->AddChild(HeaderLine)))
		{
			LineSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
			LineSlot->SetAlignment(FVector2D(0.0f, 0.0f));
			LineSlot->SetPosition(FVector2D(ContentLeft, ContentTop + 43.0f));
			LineSlot->SetSize(FVector2D(PanelWidth - PanelPadding * 2.0f, 1.0f));
			LineSlot->SetZOrder(1);
		}

		Title->SetText(FText::FromString(MenuTitle.IsEmpty() ? TEXT("HT Toggle Menu") : MenuTitle));
		Title->SetFont(MakeFont(22, TEXT("Bold"), 1));
		Title->SetColorAndOpacity(FSlateColor(FLinearColor(0.96f, 0.98f, 1.0f, 1.0f)));
		Title->SetJustification(ETextJustify::Left);
		Title->SetShadowOffset(FVector2D(1.0f, 1.0f));
		Title->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.78f));
		Title->SetClipping(EWidgetClipping::ClipToBounds);
		if (UCanvasPanelSlot* TitleSlot = Cast<UCanvasPanelSlot>(Root->AddChild(Title)))
		{
			TitleSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
			TitleSlot->SetAlignment(FVector2D(0.0f, 0.0f));
			TitleSlot->SetPosition(FVector2D(ContentLeft, ContentTop - 1.0f));
			TitleSlot->SetSize(FVector2D(PanelWidth - PanelPadding * 2.0f, 30.0f));
			TitleSlot->SetZOrder(3);
		}

		Hint->SetText(FText::FromString(FString::Printf(TEXT("%d TOGGLES"), Entries.Num())));
		Hint->SetFont(MakeFont(11));
		Hint->SetColorAndOpacity(FSlateColor(FLinearColor(0.62f, 0.78f, 0.82f, 0.95f)));
		Hint->SetJustification(ETextJustify::Left);
		Hint->SetClipping(EWidgetClipping::ClipToBounds);
		if (UCanvasPanelSlot* HintSlot = Cast<UCanvasPanelSlot>(Root->AddChild(Hint)))
		{
			HintSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
			HintSlot->SetAlignment(FVector2D(0.0f, 0.0f));
			HintSlot->SetPosition(FVector2D(ContentLeft, ContentTop + 27.0f));
			HintSlot->SetSize(FVector2D(PanelWidth - PanelPadding * 2.0f, 18.0f));
			HintSlot->SetZOrder(3);
		}

		for (int32 EntryIndex = 0; EntryIndex < Entries.Num(); ++EntryIndex)
		{
			const FHTToggleMenuEntry& Entry = Entries[EntryIndex];
			const FString LabelText = Entry.ToggleVariableName.IsNone()
				? Entry.GetEffectiveDisplayName().ToString()
				: Entry.ToggleVariableName.ToString();
			const FName ButtonName(*FString::Printf(TEXT("HTMenuButton_%02d_%s"), EntryIndex, *MakeSafeNamePart(LabelText)));
			const FName TextName(*FString::Printf(TEXT("HTMenuButtonText_%02d"), EntryIndex));
			UButton* Button = Tree->ConstructWidget<UButton>(UButton::StaticClass(), ButtonName);
			UTextBlock* Label = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TextName);
			if (!Button || !Label)
			{
				Result.Errors.Add(FString::Printf(TEXT("Failed to construct menu button for %s."), *LabelText));
				return false;
			}

			ConfigureButtonStyle(Button);
			Label->SetText(FText::FromString(LabelText));
			Label->SetFont(MakeFont(14, NAME_None, 1));
			Label->SetColorAndOpacity(FSlateColor(FLinearColor(0.92f, 0.98f, 1.0f, 1.0f)));
			Label->SetJustification(ETextJustify::Center);
			Label->SetShadowOffset(FVector2D(1.0f, 1.0f));
			Label->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.68f));
			Label->SetAutoWrapText(false);
			Label->SetClipping(EWidgetClipping::ClipToBounds);
			Button->AddChild(Label);

			const int32 Row = EntryIndex / ColumnCount;
			const int32 Column = EntryIndex % ColumnCount;
			if (UCanvasPanelSlot* ButtonSlot = Cast<UCanvasPanelSlot>(Root->AddChild(Button)))
			{
				ButtonSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
				ButtonSlot->SetAlignment(FVector2D(0.0f, 0.0f));
				ButtonSlot->SetPosition(FVector2D(ContentLeft + Column * (ButtonWidth + Gap), ContentTop + HeaderHeight + Row * (ButtonHeight + Gap)));
				ButtonSlot->SetSize(FVector2D(ButtonWidth, ButtonHeight));
				ButtonSlot->SetZOrder(2);
			}
		}

		return true;
	}

	static UWidgetBlueprint* CreateOrUpdateMenuWidgetBlueprint(UBlueprint* AnimBlueprint, const TArray<FHTToggleMenuEntry>& Entries, const FHTToggleMenuWriteOptions& Options, FHTToggleMenuWriteResult& Result)
	{
		UWidgetBlueprint* WidgetBlueprint = FindOrCreateMenuWidgetBlueprint(AnimBlueprint, Result);
		if (!WidgetBlueprint)
		{
			return nullptr;
		}

		ResetWidgetTree(WidgetBlueprint);
		if (!EnsureObjectVariable(WidgetBlueprint, WidgetTargetAnimVariable, UObject::StaticClass(), TEXT("Widget target object"), Result))
		{
			return nullptr;
		}
		if (!BuildMenuWidgetTree(WidgetBlueprint, Entries, Options.MenuTitle, Result))
		{
			return nullptr;
		}

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WidgetBlueprint);
		FKismetEditorUtilities::CompileBlueprint(WidgetBlueprint);
		if (WidgetBlueprint->Status == BS_Error)
		{
			Result.Errors.Add(TEXT("The generated menu Widget Blueprint has compile errors."));
			return nullptr;
		}
		return WidgetBlueprint;
	}

	static FName BuildMenuEntryEventName(const FHTToggleMenuEntry& Entry, const int32 EntryIndex)
	{
		const FString SourceName = Entry.ToggleVariableName.IsNone()
			? FString::Printf(TEXT("Entry_%02d"), EntryIndex)
			: Entry.ToggleVariableName.ToString();
		return FName(*(TEXT("HTMenu_Cycle_") + MakeSafeNamePart(SourceName)));
	}

	static void AddMenuEntryCustomEvent(UEdGraph* Graph, UClass* SaveClass, const FHTToggleMenuEntry& Entry, const int32 EntryIndex, const FVector2D Base, TArray<UEdGraphNode*>& OutNodes, FHTToggleMenuWriteResult& Result)
	{
		UK2Node_CustomEvent* EventNode = SpawnCustomEvent(Graph, BuildMenuEntryEventName(Entry, EntryIndex), Base);
		AddNode(OutNodes, EventNode);
		if (!EventNode)
		{
			Result.Errors.Add(FString::Printf(TEXT("Failed to create menu click event for %s."), *Entry.ToggleVariableName.ToString()));
			return;
		}

		UEdGraphPin* EventExec = GetSchema()->FindExecutionPin(*EventNode, EGPD_Output);
		AddCycleEntryCase(Graph, SaveClass, Entry, 1, EventExec, Base + FVector2D(360.0f, -80.0f), OutNodes, Result);
	}

	static UK2Node_Event* SpawnInterfaceEvent(UEdGraph* Graph, UClass* InterfaceClass, const FVector2D Position, FHTToggleMenuWriteResult& Result)
	{
		if (!InterfaceClass)
		{
			Result.Errors.Add(TEXT("Generated menu interface class is not valid."));
			return nullptr;
		}

		return FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_Event>(
			Graph,
			Position,
			EK2NewNodeFlags::None,
			[InterfaceClass](UK2Node_Event* NewNode)
			{
				NewNode->EventReference.SetExternalMember(InterfaceCycleFunction, InterfaceClass);
				NewNode->bOverrideFunction = true;
			});
	}

	static void AddInterfaceCycleEventBlock(
		UEdGraph* Graph,
		UClass* SaveClass,
		UClass* InterfaceClass,
		const TArray<FHTToggleMenuEntry>& Entries,
		const FVector2D Base,
		TArray<UEdGraphNode*>& OutNodes,
		FHTToggleMenuWriteResult& Result)
	{
		UK2Node_Event* EventNode = SpawnInterfaceEvent(Graph, InterfaceClass, Base, Result);
		UK2Node_SwitchInteger* SwitchNode = SpawnSwitchOnInt(Graph, Base + FVector2D(420.0f, 20.0f), Entries.Num());
		AddNodes(OutNodes, EventNode, SwitchNode);
		if (!EventNode || !SwitchNode)
		{
			return;
		}

		UEdGraphPin* EventExec = GetSchema()->FindExecutionPin(*EventNode, EGPD_Output);
		UEdGraphPin* EntryIndexPin = FindAnyPin(EventNode, InterfaceEntryIndexPin);
		if (!EntryIndexPin)
		{
			Result.Errors.Add(TEXT("Generated menu interface event has no EntryIndex pin."));
			return;
		}

		Connect(EventExec, GetSchema()->FindExecutionPin(*SwitchNode, EGPD_Input), Result, TEXT("Menu interface event -> Switch"));
		Connect(EntryIndexPin, FindAnyPin(SwitchNode, TEXT("Selection")), Result, TEXT("EntryIndex -> Switch"));

		for (int32 EntryIndex = 0; EntryIndex < Entries.Num(); ++EntryIndex)
		{
			const FHTToggleMenuEntry& Entry = Entries[EntryIndex];
			const FName CasePinName(*FString::FromInt(EntryIndex));
			UEdGraphPin* CaseExec = FindPin(SwitchNode, CasePinName, EGPD_Output);
			if (!CaseExec)
			{
				Result.Errors.Add(FString::Printf(TEXT("Generated menu switch is missing case %d."), EntryIndex));
				continue;
			}

			AddCycleEntryCase(
				Graph,
				SaveClass,
				Entry,
				1,
				CaseExec,
				Base + FVector2D(860.0f, -80.0f + EntryIndex * 980.0f),
				OutNodes,
				Result);
		}
	}

	static UEdGraphPin* AddSetCursorNode(UEdGraph* Graph, UEdGraphPin* ExecIn, UEdGraphPin* PlayerControllerPin, const bool bShowCursor, const FVector2D Base, TArray<UEdGraphNode*>& OutNodes, FHTToggleMenuWriteResult& Result)
	{
		UK2Node_VariableSet* SetCursor = SpawnVariableSet(Graph, TEXT("bShowMouseCursor"), APlayerController::StaticClass(), Base);
		AddNode(OutNodes, SetCursor);
		if (!SetCursor)
		{
			return ExecIn;
		}

		SetDefaultValue(FindAnyPin(SetCursor, TEXT("bShowMouseCursor")), bShowCursor ? TEXT("true") : TEXT("false"));
		Connect(ExecIn, GetSchema()->FindExecutionPin(*SetCursor, EGPD_Input), Result, TEXT("Set cursor exec"));
		Connect(PlayerControllerPin, FindSelfPin(SetCursor), Result, TEXT("PlayerController -> cursor target"));
		return GetSchema()->FindExecutionPin(*SetCursor, EGPD_Output);
	}

	static UEdGraphPin* AddGameAndUIInputNodes(UEdGraph* Graph, UEdGraphPin* ExecIn, UEdGraphPin* PlayerControllerPin, UEdGraphPin* WidgetPin, const FVector2D Base, TArray<UEdGraphNode*>& OutNodes, FHTToggleMenuWriteResult& Result)
	{
		UK2Node_CallFunction* SetInput = SpawnCall(Graph, UWidgetBlueprintLibrary::StaticClass(), TEXT("SetInputMode_GameAndUIEx"), Base, Result);
		AddNode(OutNodes, SetInput);
		if (!SetInput)
		{
			return ExecIn;
		}

		SetDefaultValue(FindAnyPin(SetInput, TEXT("bHideCursorDuringCapture")), TEXT("false"));
		Connect(ExecIn, GetSchema()->FindExecutionPin(*SetInput, EGPD_Input), Result, TEXT("Show menu -> SetInputMode GameAndUI"));
		Connect(PlayerControllerPin, FindAnyPin(SetInput, TEXT("PlayerController")), Result, TEXT("PlayerController -> GameAndUI"));
		Connect(WidgetPin, FindAnyPin(SetInput, TEXT("InWidgetToFocus")), Result, TEXT("Widget -> input focus"));
		return AddSetCursorNode(Graph, GetSchema()->FindExecutionPin(*SetInput, EGPD_Output), PlayerControllerPin, true, Base + FVector2D(360.0f, 0.0f), OutNodes, Result);
	}

	static UEdGraphPin* AddGameOnlyInputNodes(UEdGraph* Graph, UEdGraphPin* ExecIn, UEdGraphPin* PlayerControllerPin, const FVector2D Base, TArray<UEdGraphNode*>& OutNodes, FHTToggleMenuWriteResult& Result)
	{
		UK2Node_CallFunction* SetInput = SpawnCall(Graph, UWidgetBlueprintLibrary::StaticClass(), TEXT("SetInputMode_GameOnly"), Base, Result);
		AddNode(OutNodes, SetInput);
		if (!SetInput)
		{
			return ExecIn;
		}

		Connect(ExecIn, GetSchema()->FindExecutionPin(*SetInput, EGPD_Input), Result, TEXT("Hide menu -> SetInputMode GameOnly"));
		Connect(PlayerControllerPin, FindAnyPin(SetInput, TEXT("PlayerController")), Result, TEXT("PlayerController -> GameOnly"));
		return AddSetCursorNode(Graph, GetSchema()->FindExecutionPin(*SetInput, EGPD_Output), PlayerControllerPin, false, Base + FVector2D(360.0f, 0.0f), OutNodes, Result);
	}

	static void AddViewportMenuToggleBlock(UEdGraph* Graph, UEdGraphPin* EntryExec, UClass* WidgetClass, const FHTToggleMenuWriteOptions& Options, const FVector2D Base, TArray<UEdGraphNode*>& OutNodes, FHTToggleMenuWriteResult& Result)
	{
		if (!WidgetClass)
		{
			Result.Errors.Add(TEXT("Generated menu widget has no class."));
			return;
		}

		UK2Node_CallFunction* GetController = SpawnCall(Graph, UGameplayStatics::StaticClass(), TEXT("GetPlayerController"), Base + FVector2D(0.0f, 120.0f), Result);
		UK2Node_CallFunction* WasPressed = SpawnCall(Graph, APlayerController::StaticClass(), TEXT("WasInputKeyJustPressed"), Base + FVector2D(340.0f, 60.0f), Result);
		UK2Node_IfThenElse* PressBranch = SpawnBranch(Graph, Base + FVector2D(680.0f, 0.0f));
		UK2Node_VariableGet* GetWidget = SpawnVariableGet(Graph, WidgetVariable, nullptr, Base + FVector2D(680.0f, 260.0f));
		UK2Node_CallFunction* IsValid = SpawnCall(Graph, UKismetSystemLibrary::StaticClass(), TEXT("IsValid"), Base + FVector2D(980.0f, 180.0f), Result);
		UK2Node_IfThenElse* ValidBranch = SpawnBranch(Graph, Base + FVector2D(1260.0f, 0.0f));
		UK2Node_CallFunction* IsInViewport = SpawnCall(Graph, UWidget::StaticClass(), TEXT("IsInViewport"), Base + FVector2D(1560.0f, 120.0f), Result);
		UK2Node_IfThenElse* ViewportBranch = SpawnBranch(Graph, Base + FVector2D(1860.0f, 0.0f));

		UK2Node_CallFunction* RemoveWidget = SpawnCall(Graph, UWidget::StaticClass(), TEXT("RemoveFromParent"), Base + FVector2D(2240.0f, -180.0f), Result);
		UK2Node_CallFunction* AddExisting = SpawnCall(Graph, UUserWidget::StaticClass(), TEXT("AddToViewport"), Base + FVector2D(2240.0f, 260.0f), Result);

		UK2Node_CallFunction* CreateWidget = SpawnCall(Graph, UWidgetBlueprintLibrary::StaticClass(), TEXT("Create"), Base + FVector2D(1560.0f, 640.0f), Result);
		UK2Node_DynamicCast* CastWidget = SpawnCast(Graph, WidgetClass, Base + FVector2D(1900.0f, 640.0f));
		UK2Node_Self* SelfNode = SpawnSelf(Graph, Base + FVector2D(1900.0f, 960.0f));
		UK2Node_VariableSet* SetTargetAnim = SpawnVariableSet(Graph, WidgetTargetAnimVariable, WidgetClass, Base + FVector2D(2240.0f, 620.0f));
		UK2Node_VariableSet* SetWidget = SpawnVariableSet(Graph, WidgetVariable, nullptr, Base + FVector2D(2580.0f, 620.0f));
		UK2Node_CallFunction* AddCreated = SpawnCall(Graph, UUserWidget::StaticClass(), TEXT("AddToViewport"), Base + FVector2D(2920.0f, 620.0f), Result);

		AddNodes(OutNodes, GetController, WasPressed, PressBranch, GetWidget, IsValid, ValidBranch, IsInViewport, ViewportBranch, RemoveWidget, AddExisting, CreateWidget, CastWidget, SelfNode, SetTargetAnim, SetWidget, AddCreated);
		if (!GetController || !WasPressed || !PressBranch || !GetWidget || !IsValid || !ValidBranch || !IsInViewport || !ViewportBranch || !RemoveWidget || !AddExisting || !CreateWidget || !CastWidget || !SelfNode || !SetTargetAnim || !SetWidget || !AddCreated)
		{
			return;
		}

		SetDefaultValue(FindAnyPin(GetController, TEXT("PlayerIndex")), TEXT("0"));
		SetDefaultValue(FindAnyPin(WasPressed, TEXT("Key")), Options.MenuToggleKey.ToString());
		SetDefaultValue(FindAnyPin(AddExisting, TEXT("ZOrder")), TEXT("90"));
		SetDefaultValue(FindAnyPin(AddCreated, TEXT("ZOrder")), TEXT("90"));
		SetDefaultObject(FindAnyPin(CreateWidget, TEXT("WidgetType")), WidgetClass);

		UEdGraphPin* ControllerOut = FindAnyPin(GetController, UEdGraphSchema_K2::PN_ReturnValue);
		UEdGraphPin* WidgetValue = FindAnyPin(GetWidget, WidgetVariable);

		Connect(EntryExec, GetSchema()->FindExecutionPin(*PressBranch, EGPD_Input), Result, TEXT("Menu key -> Branch"));
		Connect(ControllerOut, FindSelfPin(WasPressed), Result, TEXT("Controller -> menu key"));
		Connect(FindAnyPin(WasPressed, UEdGraphSchema_K2::PN_ReturnValue), FindAnyPin(PressBranch, UEdGraphSchema_K2::PN_Condition), Result, TEXT("Menu key bool -> Branch"));
		Connect(FindAnyPin(PressBranch, UEdGraphSchema_K2::PN_Then), GetSchema()->FindExecutionPin(*ValidBranch, EGPD_Input), Result, TEXT("Pressed -> widget valid branch"));
		Connect(WidgetValue, FindAnyPin(IsValid, TEXT("Object")), Result, TEXT("Widget var -> IsValid"));
		Connect(FindAnyPin(IsValid, UEdGraphSchema_K2::PN_ReturnValue), FindAnyPin(ValidBranch, UEdGraphSchema_K2::PN_Condition), Result, TEXT("IsValid -> Branch"));

		Connect(FindAnyPin(ValidBranch, UEdGraphSchema_K2::PN_Then), GetSchema()->FindExecutionPin(*ViewportBranch, EGPD_Input), Result, TEXT("Valid -> viewport branch"));
		Connect(WidgetValue, FindSelfPin(IsInViewport), Result, TEXT("Widget var -> IsInViewport"));
		Connect(FindAnyPin(IsInViewport, UEdGraphSchema_K2::PN_ReturnValue), FindAnyPin(ViewportBranch, UEdGraphSchema_K2::PN_Condition), Result, TEXT("IsInViewport -> Branch"));

		Connect(FindAnyPin(ViewportBranch, UEdGraphSchema_K2::PN_Then), GetSchema()->FindExecutionPin(*RemoveWidget, EGPD_Input), Result, TEXT("Visible -> RemoveFromParent"));
		Connect(WidgetValue, FindSelfPin(RemoveWidget), Result, TEXT("Widget var -> RemoveFromParent"));
		AddGameOnlyInputNodes(Graph, GetSchema()->FindExecutionPin(*RemoveWidget, EGPD_Output), ControllerOut, Base + FVector2D(2580.0f, -180.0f), OutNodes, Result);

		Connect(FindAnyPin(ViewportBranch, UEdGraphSchema_K2::PN_Else), GetSchema()->FindExecutionPin(*AddExisting, EGPD_Input), Result, TEXT("Hidden existing -> AddToViewport"));
		Connect(WidgetValue, FindSelfPin(AddExisting), Result, TEXT("Widget var -> AddToViewport"));
		AddGameAndUIInputNodes(Graph, GetSchema()->FindExecutionPin(*AddExisting, EGPD_Output), ControllerOut, WidgetValue, Base + FVector2D(2580.0f, 260.0f), OutNodes, Result);

		Connect(FindAnyPin(ValidBranch, UEdGraphSchema_K2::PN_Else), GetSchema()->FindExecutionPin(*CreateWidget, EGPD_Input), Result, TEXT("Invalid -> CreateWidget"));
		Connect(ControllerOut, FindAnyPin(CreateWidget, TEXT("OwningPlayer")), Result, TEXT("Controller -> CreateWidget"));
		Connect(GetSchema()->FindExecutionPin(*CreateWidget, EGPD_Output), GetSchema()->FindExecutionPin(*CastWidget, EGPD_Input), Result, TEXT("CreateWidget -> Cast"));
		Connect(FindAnyPin(CreateWidget, UEdGraphSchema_K2::PN_ReturnValue), FindAnyPin(CastWidget, TEXT("Object")), Result, TEXT("CreateWidget return -> Cast"));
		Connect(GetSchema()->FindExecutionPin(*CastWidget, EGPD_Output), GetSchema()->FindExecutionPin(*SetTargetAnim, EGPD_Input), Result, TEXT("Cast widget -> Set target anim"));
		Connect(FindFirstObjectOutputPin(CastWidget), FindSelfPin(SetTargetAnim), Result, TEXT("Cast widget -> target anim set target"));
		Connect(FindSelfPin(SelfNode), FindAnyPin(SetTargetAnim, WidgetTargetAnimVariable), Result, TEXT("Anim self -> widget target anim"));
		Connect(GetSchema()->FindExecutionPin(*SetTargetAnim, EGPD_Output), GetSchema()->FindExecutionPin(*SetWidget, EGPD_Input), Result, TEXT("Set target anim -> Set widget var"));
		Connect(FindAnyPin(CreateWidget, UEdGraphSchema_K2::PN_ReturnValue), FindAnyPin(SetWidget, WidgetVariable), Result, TEXT("CreateWidget return -> widget var"));
		Connect(GetSchema()->FindExecutionPin(*SetWidget, EGPD_Output), GetSchema()->FindExecutionPin(*AddCreated, EGPD_Input), Result, TEXT("Set widget var -> AddToViewport"));
		Connect(FindSetOutputPin(SetWidget), FindSelfPin(AddCreated), Result, TEXT("Widget var output -> AddToViewport"));
		AddGameAndUIInputNodes(Graph, GetSchema()->FindExecutionPin(*AddCreated, EGPD_Output), ControllerOut, FindSetOutputPin(SetWidget), Base + FVector2D(3260.0f, 620.0f), OutNodes, Result);
	}

	static void AddGeneratedSlateMenuToggleBlock(
		UEdGraph* Graph,
		UEdGraphPin* EntryExec,
		UClass* SaveClass,
		const FHTToggleMenuWriteOptions& Options,
		const FString& EntriesJson,
		const FVector2D Base,
		TArray<UEdGraphNode*>& OutNodes,
		FHTToggleMenuWriteResult& Result)
	{
		if (!SaveClass)
		{
			Result.Errors.Add(TEXT("SaveGame Blueprint has no generated class for the generated menu call."));
			return;
		}

		UK2Node_CallFunction* GetController = SpawnCall(Graph, UGameplayStatics::StaticClass(), TEXT("GetPlayerController"), Base + FVector2D(0.0f, 120.0f), Result);
		UK2Node_CallFunction* WasPressed = SpawnCall(Graph, APlayerController::StaticClass(), TEXT("WasInputKeyJustPressed"), Base + FVector2D(340.0f, 60.0f), Result);
		UK2Node_IfThenElse* PressBranch = SpawnBranch(Graph, Base + FVector2D(680.0f, 0.0f));
		UK2Node_Self* SelfNode = SpawnSelf(Graph, Base + FVector2D(680.0f, 300.0f));
		UK2Node_CallFunction* ToggleGeneratedMenu = SpawnCall(Graph, UHTToggleMenuBlueprintLibrary::StaticClass(), TEXT("ToggleHTGeneratedMenu"), Base + FVector2D(1040.0f, 0.0f), Result);

		AddNodes(OutNodes, GetController, WasPressed, PressBranch, SelfNode, ToggleGeneratedMenu);
		if (!GetController || !WasPressed || !PressBranch || !SelfNode || !ToggleGeneratedMenu)
		{
			return;
		}

		SetDefaultValue(FindAnyPin(GetController, TEXT("PlayerIndex")), TEXT("0"));
		SetDefaultValue(FindAnyPin(WasPressed, TEXT("Key")), Options.MenuToggleKey.ToString());
		SetDefaultObject(FindAnyPin(ToggleGeneratedMenu, TEXT("SaveGameClass")), SaveClass);
		SetDefaultText(FindAnyPin(ToggleGeneratedMenu, TEXT("MenuTitle")), FText::FromString(Options.MenuTitle.IsEmpty() ? TEXT("HT Toggle Menu") : Options.MenuTitle));
		SetDefaultStringValue(FindAnyPin(ToggleGeneratedMenu, TEXT("EntriesJson")), EntriesJson);
		SetDefaultValue(FindAnyPin(ToggleGeneratedMenu, TEXT("Columns")), TEXT("2"));

		UEdGraphPin* ControllerOut = FindAnyPin(GetController, UEdGraphSchema_K2::PN_ReturnValue);
		UEdGraphPin* SelfOut = FindSelfPin(SelfNode);

		Connect(EntryExec, GetSchema()->FindExecutionPin(*PressBranch, EGPD_Input), Result, TEXT("Menu key -> Branch"));
		Connect(ControllerOut, FindSelfPin(WasPressed), Result, TEXT("Controller -> menu key"));
		Connect(FindAnyPin(WasPressed, UEdGraphSchema_K2::PN_ReturnValue), FindAnyPin(PressBranch, UEdGraphSchema_K2::PN_Condition), Result, TEXT("Menu key bool -> Branch"));
		Connect(FindAnyPin(PressBranch, UEdGraphSchema_K2::PN_Then), GetSchema()->FindExecutionPin(*ToggleGeneratedMenu, EGPD_Input), Result, TEXT("Pressed -> Toggle generated menu"));
		Connect(SelfOut, FindAnyPin(ToggleGeneratedMenu, TEXT("TargetAnimInstance")), Result, TEXT("Anim self -> generated menu target"));
		if (UEdGraphPin* WorldContextPin = FindAnyPin(ToggleGeneratedMenu, TEXT("WorldContextObject")))
		{
			Connect(SelfOut, WorldContextPin, Result, TEXT("Anim self -> generated menu world context"));
		}
	}

	static UK2Node_ComponentBoundEvent* FindMutableBoundEventForButton(UWidgetBlueprint* WidgetBlueprint, const FName ButtonName)
	{
		const UK2Node_ComponentBoundEvent* ExistingEvent = FKismetEditorUtilities::FindBoundEventForComponent(WidgetBlueprint, TEXT("OnClicked"), ButtonName);
		return const_cast<UK2Node_ComponentBoundEvent*>(ExistingEvent);
	}

	static UK2Node_ComponentBoundEvent* EnsureButtonClickedEvent(UWidgetBlueprint* WidgetBlueprint, UButton* Button, const FVector2D Position, FHTToggleMenuWriteResult& Result)
	{
		if (!WidgetBlueprint || !Button)
		{
			return nullptr;
		}

		FObjectProperty* ButtonProperty = WidgetBlueprint->SkeletonGeneratedClass
			? FindFProperty<FObjectProperty>(WidgetBlueprint->SkeletonGeneratedClass, Button->GetFName())
			: nullptr;
		if (!ButtonProperty)
		{
			Result.Errors.Add(FString::Printf(TEXT("Could not find generated button variable: %s"), *Button->GetName()));
			return nullptr;
		}

		if (!FindMutableBoundEventForButton(WidgetBlueprint, Button->GetFName()))
		{
			UEdGraph* Graph = FBlueprintEditorUtils::FindEventGraph(WidgetBlueprint);
			FMulticastDelegateProperty* ClickedDelegate = FindFProperty<FMulticastDelegateProperty>(UButton::StaticClass(), TEXT("OnClicked"));
			if (!Graph || !ClickedDelegate)
			{
				Result.Errors.Add(FString::Printf(TEXT("Could not create button click event for: %s"), *Button->GetName()));
				return nullptr;
			}

			FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_ComponentBoundEvent>(
				Graph,
				Position,
				EK2NewNodeFlags::None,
				[ButtonProperty, ClickedDelegate](UK2Node_ComponentBoundEvent* NewNode)
				{
					NewNode->InitializeComponentBoundEventParams(ButtonProperty, ClickedDelegate);
				});
		}

		UK2Node_ComponentBoundEvent* EventNode = FindMutableBoundEventForButton(WidgetBlueprint, Button->GetFName());
		if (EventNode)
		{
			EventNode->NodePosX = FMath::RoundToInt(Position.X);
			EventNode->NodePosY = FMath::RoundToInt(Position.Y);
		}
		return EventNode;
	}

	static UK2Node_Message* SpawnInterfaceMessage(UEdGraph* Graph, UFunction* Function, const FVector2D Position, FHTToggleMenuWriteResult& Result)
	{
		if (!Function)
		{
			Result.Errors.Add(TEXT("Could not find HT menu interface function for widget button message."));
			return nullptr;
		}

		return FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_Message>(
			Graph,
			Position,
			EK2NewNodeFlags::None,
			[Function](UK2Node_Message* NewNode)
			{
				NewNode->SetFromFunction(Function);
				NewNode->FunctionReference.SetFromField<UFunction>(Function, false);
			});
	}

	static void AddWidgetButtonEventNodes(UWidgetBlueprint* WidgetBlueprint, UBlueprint* InterfaceBlueprint, const TArray<FHTToggleMenuEntry>& Entries, FHTToggleMenuWriteResult& Result)
	{
		if (!WidgetBlueprint || !InterfaceBlueprint || !WidgetBlueprint->WidgetTree)
		{
			return;
		}

		UClass* InterfaceClass = InterfaceBlueprint->GeneratedClass ? InterfaceBlueprint->GeneratedClass.Get() : InterfaceBlueprint->SkeletonGeneratedClass.Get();
		UFunction* CycleFunction = InterfaceClass ? InterfaceClass->FindFunctionByName(InterfaceCycleFunction) : nullptr;
		if (!InterfaceClass || !CycleFunction)
		{
			Result.Errors.Add(TEXT("Generated menu interface has no cycle function for widget button events."));
			return;
		}

		UEdGraph* Graph = FBlueprintEditorUtils::FindEventGraph(WidgetBlueprint);
		if (!Graph)
		{
			Result.Errors.Add(TEXT("Generated menu Widget Blueprint has no EventGraph."));
			return;
		}

		RemoveExistingGeneratedBlocks(WidgetBlueprint, Graph, Result);

		TArray<UEdGraphNode*> GeneratedNodes;
		constexpr float BaseX = -1200.0f;
		const int32 BaseY = FindNextLayoutBaseY(Graph);

		for (int32 EntryIndex = 0; EntryIndex < Entries.Num(); ++EntryIndex)
		{
			const FHTToggleMenuEntry& Entry = Entries[EntryIndex];
			const FString LabelText = Entry.ToggleVariableName.IsNone()
				? Entry.GetEffectiveDisplayName().ToString()
				: Entry.ToggleVariableName.ToString();
			const FName ButtonName(*FString::Printf(TEXT("HTMenuButton_%02d_%s"), EntryIndex, *MakeSafeNamePart(LabelText)));
			UButton* Button = WidgetBlueprint->WidgetTree->FindWidget<UButton>(ButtonName);
			const FVector2D EventPosition(BaseX, BaseY + EntryIndex * 420.0f);
			UK2Node_ComponentBoundEvent* EventNode = EnsureButtonClickedEvent(WidgetBlueprint, Button, EventPosition, Result);
			UK2Node_VariableGet* GetTargetAnim = SpawnVariableGet(Graph, WidgetTargetAnimVariable, nullptr, EventPosition + FVector2D(340.0f, 170.0f));
			UK2Node_CallFunction* IsValid = SpawnCall(Graph, UKismetSystemLibrary::StaticClass(), TEXT("IsValid"), EventPosition + FVector2D(640.0f, 100.0f), Result);
			UK2Node_IfThenElse* Branch = SpawnBranch(Graph, EventPosition + FVector2D(920.0f, 0.0f));
			UK2Node_Message* CallCycle = SpawnInterfaceMessage(Graph, CycleFunction, EventPosition + FVector2D(1260.0f, 0.0f), Result);
			AddNodes(GeneratedNodes, EventNode, GetTargetAnim, IsValid, Branch, CallCycle);
			if (!EventNode || !GetTargetAnim || !IsValid || !Branch || !CallCycle)
			{
				continue;
			}

			SetDefaultValue(FindAnyPin(CallCycle, InterfaceEntryIndexPin), FString::FromInt(EntryIndex));
			Connect(GetSchema()->FindExecutionPin(*EventNode, EGPD_Output), GetSchema()->FindExecutionPin(*Branch, EGPD_Input), Result, TEXT("Button clicked -> valid branch"));
			Connect(FindAnyPin(GetTargetAnim, WidgetTargetAnimVariable), FindAnyPin(IsValid, TEXT("Object")), Result, TEXT("Target anim -> IsValid"));
			Connect(FindAnyPin(IsValid, UEdGraphSchema_K2::PN_ReturnValue), FindAnyPin(Branch, UEdGraphSchema_K2::PN_Condition), Result, TEXT("Target anim valid -> Branch"));
			Connect(FindAnyPin(Branch, UEdGraphSchema_K2::PN_Then), GetSchema()->FindExecutionPin(*CallCycle, EGPD_Input), Result, TEXT("Valid target -> cycle event"));
			Connect(FindAnyPin(GetTargetAnim, WidgetTargetAnimVariable), FindSelfPin(CallCycle), Result, TEXT("Target anim -> cycle target"));
		}

		UEdGraphNode_Comment* Comment = SpawnCommentBox(
			Graph,
			GeneratedWidgetEventCommentPrefix + TEXT(" - ") + (WidgetBlueprint->GetName()),
			FVector2D(BaseX - 240.0f, BaseY - 260.0f),
			FVector2D(3000.0f, FMath::Max(900.0f, Entries.Num() * 430.0f + 300.0f)));
		AddNodesToComment(Comment, GeneratedNodes);

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WidgetBlueprint);
		FKismetEditorUtilities::CompileBlueprint(WidgetBlueprint);
		if (WidgetBlueprint->Status == BS_Error)
		{
			Result.Errors.Add(TEXT("The generated menu Widget Blueprint has compile errors after adding button events."));
		}
	}

	static void RemoveMenuVariableIfPresent(UBlueprint* Blueprint, const FName VariableName, FHTToggleMenuWriteResult& Result)
	{
		if (!Blueprint || VariableName.IsNone())
		{
			return;
		}

		if (FBlueprintEditorUtils::FindNewVariableIndex(Blueprint, VariableName) != INDEX_NONE)
		{
			FBlueprintEditorUtils::RemoveMemberVariable(Blueprint, VariableName);
			Result.Messages.Add(FString::Printf(TEXT("Removed menu variable: %s"), *VariableName.ToString()));
		}
	}
}

FHTToggleMenuWriteResult FHTToggleMenuBlueprintWriter::WriteMenuNodes(
	UBlueprint* AnimBlueprint,
	UBlueprint* SaveGameBlueprint,
	const TArray<FHTToggleMenuEntry>& Entries,
	const FHTToggleMenuWriteOptions& Options)
{
	using namespace HTToggleMenuBlueprintWriter;

	FHTToggleMenuWriteResult Result;
	if (!AnimBlueprint)
	{
		Result.Errors.Add(TEXT("Anim Blueprint is not set."));
		return Result;
	}
	if (!SaveGameBlueprint)
	{
		Result.Errors.Add(TEXT("SaveGame Blueprint is not set."));
		return Result;
	}
	if (Entries.Num() == 0)
	{
		Result.Errors.Add(TEXT("No HT toggle entries were scanned."));
		return Result;
	}

	if (!ValidateToggleVariables(AnimBlueprint, SaveGameBlueprint, Entries, Result))
	{
		return Result;
	}

	FKismetEditorUtilities::CompileBlueprint(SaveGameBlueprint);
	FKismetEditorUtilities::CompileBlueprint(AnimBlueprint);

	UClass* SaveClass = SaveGameBlueprint->GeneratedClass ? SaveGameBlueprint->GeneratedClass.Get() : SaveGameBlueprint->SkeletonGeneratedClass.Get();
	if (!SaveClass)
	{
		Result.Errors.Add(TEXT("SaveGame Blueprint has no generated class."));
		return Result;
	}
	if (!SaveClass->IsChildOf(USaveGame::StaticClass()))
	{
		Result.Warnings.Add(TEXT("Selected SaveGame Blueprint is not a USaveGame subclass; generated nodes will still reference it."));
	}

	UEdGraph* Graph = FBlueprintEditorUtils::FindEventGraph(AnimBlueprint);
	if (!Graph)
	{
		Result.Errors.Add(TEXT("Anim Blueprint has no EventGraph."));
		return Result;
	}

	RemoveExistingGeneratedBlocks(AnimBlueprint, Graph, Result);
	RemoveMenuVariableIfPresent(AnimBlueprint, WidgetVariable, Result);
	RemoveMenuVariableIfPresent(AnimBlueprint, TEXT("HTMenuOpen"), Result);
	RemoveMenuVariableIfPresent(AnimBlueprint, TEXT("HTMenuSelectedIndex"), Result);
	RemoveMenuVariableIfPresent(AnimBlueprint, TEXT("HTMenuTextRender"), Result);
	RemoveGeneratedMenuInterfaceIfPresent(AnimBlueprint, Result);
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(AnimBlueprint);
	FKismetEditorUtilities::CompileBlueprint(AnimBlueprint);
	if (!DeleteGeneratedMenuWidgetAsset(AnimBlueprint, Result))
	{
		return Result;
	}
	if (!DeleteGeneratedMenuInterfaceAsset(AnimBlueprint, Result))
	{
		return Result;
	}
	if (Result.Errors.Num() > 0)
	{
		return Result;
	}

	UBlueprint* InterfaceBlueprint = CreateFreshMenuInterfaceBlueprint(AnimBlueprint, Result);
	if (!InterfaceBlueprint)
	{
		return Result;
	}
	if (!EnsureAnimBlueprintImplementsInterface(AnimBlueprint, InterfaceBlueprint, Result))
	{
		return Result;
	}

	UClass* InterfaceClass = InterfaceBlueprint->GeneratedClass ? InterfaceBlueprint->GeneratedClass.Get() : InterfaceBlueprint->SkeletonGeneratedClass.Get();
	UWidgetBlueprint* WidgetBlueprint = CreateOrUpdateMenuWidgetBlueprint(AnimBlueprint, Entries, Options, Result);
	if (!WidgetBlueprint)
	{
		return Result;
	}
	UClass* WidgetClass = WidgetBlueprint->GeneratedClass ? WidgetBlueprint->GeneratedClass.Get() : WidgetBlueprint->SkeletonGeneratedClass.Get();
	if (!WidgetClass)
	{
		Result.Errors.Add(TEXT("Generated menu Widget Blueprint has no class."));
		return Result;
	}
	if (!EnsureMenuVariables(AnimBlueprint, Result))
	{
		return Result;
	}
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(AnimBlueprint);
	FKismetEditorUtilities::CompileBlueprint(AnimBlueprint);
	if (AnimBlueprint->Status == BS_Error)
	{
		Result.Errors.Add(TEXT("The Anim Blueprint has compile errors after adding menu variables."));
		return Result;
	}

	const int32 BaseY = FindNextLayoutBaseY(Graph);
	constexpr float BaseX = -1500.0f;
	TArray<UEdGraphNode*> ViewportNodes;
	TArray<UEdGraphNode*> InterfaceNodes;

	UEdGraphPin* ToggleEntry = GetEventExecutionEntry(Graph, TEXT("BlueprintUpdateAnimation"), FVector2D(BaseX, BaseY), Result);
	if (!ToggleEntry)
	{
		return Result;
	}

	AddViewportMenuToggleBlock(Graph, ToggleEntry, WidgetClass, Options, FVector2D(BaseX, BaseY + 220.0f), ViewportNodes, Result);

	UEdGraphNode_Comment* ViewportComment = SpawnCommentBox(
		Graph,
		GeneratedCommentPrefix + TEXT(" - WBP Toggle - ") + (Options.MenuTitle.IsEmpty() ? TEXT("Toggle Menu") : Options.MenuTitle),
		FVector2D(BaseX - 260.0f, BaseY - 300.0f),
		FVector2D(4100.0f, 1500.0f));
	AddNodesToComment(ViewportComment, ViewportNodes);

	const float InterfaceBlockY = BaseY + 2100.0f;
	AddInterfaceCycleEventBlock(Graph, SaveClass, InterfaceClass, Entries, FVector2D(BaseX, InterfaceBlockY), InterfaceNodes, Result);
	UEdGraphNode_Comment* InterfaceComment = SpawnCommentBox(
		Graph,
		GeneratedCommentPrefix + TEXT(" - BPI Button Dispatch - ") + (Options.MenuTitle.IsEmpty() ? TEXT("Toggle Menu") : Options.MenuTitle),
		FVector2D(BaseX - 260.0f, InterfaceBlockY - 300.0f),
		FVector2D(6400.0f, FMath::Max(1350.0f, Entries.Num() * 980.0f + 420.0f)));
	AddNodesToComment(InterfaceComment, InterfaceNodes);

	AddWidgetButtonEventNodes(WidgetBlueprint, InterfaceBlueprint, Entries, Result);

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(AnimBlueprint);
	FKismetEditorUtilities::CompileBlueprint(SaveGameBlueprint);
	FKismetEditorUtilities::CompileBlueprint(InterfaceBlueprint);
	FKismetEditorUtilities::CompileBlueprint(WidgetBlueprint);
	FKismetEditorUtilities::CompileBlueprint(AnimBlueprint);
	if (SaveGameBlueprint->Status == BS_Error)
	{
		Result.Errors.Add(TEXT("The SaveGame Blueprint has compile errors after writing menu nodes."));
	}
	if (InterfaceBlueprint->Status == BS_Error)
	{
		Result.Errors.Add(TEXT("The generated menu Blueprint Interface has compile errors after writing menu nodes."));
	}
	if (WidgetBlueprint->Status == BS_Error)
	{
		Result.Errors.Add(TEXT("The generated menu Widget Blueprint has compile errors after writing menu nodes."));
	}
	if (AnimBlueprint->Status == BS_Error)
	{
		Result.Errors.Add(TEXT("The Anim Blueprint has compile errors after writing menu nodes."));
	}

	if (Options.bSaveAssets)
	{
		TArray<UPackage*> Packages;
		Packages.AddUnique(AnimBlueprint->GetOutermost());
		Packages.AddUnique(WidgetBlueprint->GetOutermost());
		Packages.AddUnique(InterfaceBlueprint->GetOutermost());
		if (SaveGameBlueprint->GetOutermost()->IsDirty())
		{
			Packages.AddUnique(SaveGameBlueprint->GetOutermost());
		}
		TArray<UPackage*> FailedPackages;
		FEditorFileUtils::PromptForCheckoutAndSave(Packages, false, false, &FailedPackages, true, false);
		if (FailedPackages.Num() > 0)
		{
			Result.Errors.Add(TEXT("Menu nodes were generated, but one or more Blueprint assets failed to save."));
		}
	}

	Result.Messages.Add(FString::Printf(TEXT("Wrote HT WBP menu nodes for %d entries. Generated Widget Blueprint and Blueprint Interface in the AnimBP folder."), Entries.Num()));
	Result.bSuccess = Result.Errors.Num() == 0;
	return Result;
}

FHTToggleMenuWriteResult FHTToggleMenuBlueprintWriter::RevertMenuEdits(
	UBlueprint* AnimBlueprint,
	const bool bSaveAssets)
{
	using namespace HTToggleMenuBlueprintWriter;

	FHTToggleMenuWriteResult Result;
	if (!AnimBlueprint)
	{
		Result.Errors.Add(TEXT("Anim Blueprint is not set."));
		return Result;
	}

	UEdGraph* Graph = FBlueprintEditorUtils::FindEventGraph(AnimBlueprint);
	if (Graph)
	{
		RemoveExistingGeneratedBlocks(AnimBlueprint, Graph, Result);
	}
	else
	{
		Result.Warnings.Add(TEXT("Anim Blueprint has no EventGraph; only variables and generated widget asset were checked."));
	}

	RemoveMenuVariableIfPresent(AnimBlueprint, WidgetVariable, Result);
	RemoveMenuVariableIfPresent(AnimBlueprint, TEXT("HTMenuOpen"), Result);
	RemoveMenuVariableIfPresent(AnimBlueprint, TEXT("HTMenuSelectedIndex"), Result);
	RemoveMenuVariableIfPresent(AnimBlueprint, TEXT("HTMenuTextRender"), Result);
	RemoveGeneratedMenuInterfaceIfPresent(AnimBlueprint, Result);

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(AnimBlueprint);
	FKismetEditorUtilities::CompileBlueprint(AnimBlueprint);
	if (AnimBlueprint->Status == BS_Error)
	{
		Result.Errors.Add(TEXT("The Anim Blueprint has compile errors after reverting menu edits."));
	}

	if (Result.Errors.Num() == 0)
	{
		DeleteGeneratedMenuWidgetAsset(AnimBlueprint, Result);
		DeleteGeneratedMenuInterfaceAsset(AnimBlueprint, Result);
	}

	if (bSaveAssets)
	{
		TArray<UPackage*> Packages;
		Packages.AddUnique(AnimBlueprint->GetOutermost());
		TArray<UPackage*> FailedPackages;
		FEditorFileUtils::PromptForCheckoutAndSave(Packages, false, false, &FailedPackages, true, false);
		if (FailedPackages.Num() > 0)
		{
			Result.Errors.Add(TEXT("Menu edits were reverted, but the Anim Blueprint failed to save."));
		}
	}

	if (Result.Messages.Num() == 0 && Result.Warnings.Num() == 0)
	{
		Result.Messages.Add(TEXT("No HT menu edits were found on the selected Anim Blueprint."));
	}

	Result.bSuccess = Result.Errors.Num() == 0;
	return Result;
}
