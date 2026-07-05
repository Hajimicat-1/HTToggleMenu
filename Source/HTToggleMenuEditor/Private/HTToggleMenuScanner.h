#pragma once

#include "CoreMinimal.h"
#include "HTToggleMenuTypes.h"

class UBlueprint;
class UEdGraphNode;
class UEdGraphNode_Comment;

struct FHTToggleMenuScanResult
{
	TArray<FHTToggleMenuEntry> Entries;
	TArray<FString> Messages;
	TArray<FString> Warnings;
};

class FHTToggleMenuScanner
{
public:
	static FHTToggleMenuScanResult Scan(UBlueprint* AnimBlueprint, UBlueprint* SaveGameBlueprint);

private:
	static TArray<UEdGraphNode*> GetNodesInsideComment(UBlueprint* Blueprint, UEdGraphNode_Comment* Comment);
};
