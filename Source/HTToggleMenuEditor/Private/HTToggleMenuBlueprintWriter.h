#pragma once

#include "CoreMinimal.h"
#include "HTToggleMenuTypes.h"

class UBlueprint;

struct FHTToggleMenuWriteOptions
{
	FString MenuTitle;
	FName MenuToggleKey = TEXT("F10");
	FName PreviousEntryKey = TEXT("Up");
	FName NextEntryKey = TEXT("Down");
	FName PreviousStateKey = TEXT("Left");
	FName NextStateKey = TEXT("Right");
	bool bSaveAssets = true;
};

struct FHTToggleMenuWriteResult
{
	bool bSuccess = false;
	TArray<FString> Messages;
	TArray<FString> Warnings;
	TArray<FString> Errors;
};

class FHTToggleMenuBlueprintWriter
{
public:
	static FHTToggleMenuWriteResult WriteMenuNodes(
		UBlueprint* AnimBlueprint,
		UBlueprint* SaveGameBlueprint,
		const TArray<FHTToggleMenuEntry>& Entries,
		const FHTToggleMenuWriteOptions& Options);

	static FHTToggleMenuWriteResult RevertMenuEdits(
		UBlueprint* AnimBlueprint,
		bool bSaveAssets = true);
};
