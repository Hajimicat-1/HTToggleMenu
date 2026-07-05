#include "HTToggleMenuRepairCommandlet.h"

#include "Engine/Blueprint.h"
#include "HTToggleMenuBlueprintWriter.h"
#include "HTToggleMenuScanner.h"
#include "Misc/Parse.h"

UHTToggleMenuRepairCommandlet::UHTToggleMenuRepairCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

static UBlueprint* LoadHTToggleMenuBlueprintForCommandlet(const FString& ObjectPath, const TCHAR* Label)
{
	if (ObjectPath.IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("%s path is empty."), Label);
		return nullptr;
	}

	UObject* Object = StaticLoadObject(UObject::StaticClass(), nullptr, *ObjectPath);
	UBlueprint* Blueprint = Cast<UBlueprint>(Object);
	if (!Blueprint)
	{
		UE_LOG(LogTemp, Error, TEXT("Failed to load %s Blueprint: %s"), Label, *ObjectPath);
		return nullptr;
	}

	return Blueprint;
}

int32 UHTToggleMenuRepairCommandlet::Main(const FString& Params)
{
	FString AnimPath;
	FString SavePath;
	FString MenuTitle;
	FString MenuKey;
	FParse::Value(*Params, TEXT("Anim="), AnimPath);
	FParse::Value(*Params, TEXT("Save="), SavePath);
	FParse::Value(*Params, TEXT("Title="), MenuTitle);
	FParse::Value(*Params, TEXT("Key="), MenuKey);

	UBlueprint* AnimBlueprint = LoadHTToggleMenuBlueprintForCommandlet(AnimPath, TEXT("Anim"));
	UBlueprint* SaveBlueprint = LoadHTToggleMenuBlueprintForCommandlet(SavePath, TEXT("SaveGame"));
	if (!AnimBlueprint || !SaveBlueprint)
	{
		return 1;
	}

	FHTToggleMenuScanResult ScanResult = FHTToggleMenuScanner::Scan(AnimBlueprint, SaveBlueprint);
	for (const FString& Message : ScanResult.Messages)
	{
		UE_LOG(LogTemp, Display, TEXT("%s"), *Message);
	}
	for (const FString& Warning : ScanResult.Warnings)
	{
		UE_LOG(LogTemp, Warning, TEXT("%s"), *Warning);
	}
	if (ScanResult.Entries.Num() == 0)
	{
		UE_LOG(LogTemp, Error, TEXT("No HT toggle entries were scanned."));
		return 2;
	}

	FHTToggleMenuWriteOptions Options;
	Options.MenuTitle = MenuTitle.IsEmpty() ? TEXT("HT Toggle Menu") : MenuTitle;
	Options.MenuToggleKey = FName(*(MenuKey.IsEmpty() ? FString(TEXT("F10")) : MenuKey));
	Options.bSaveAssets = true;

	FHTToggleMenuWriteResult Result = FHTToggleMenuBlueprintWriter::WriteMenuNodes(
		AnimBlueprint,
		SaveBlueprint,
		ScanResult.Entries,
		Options);

	for (const FString& Message : Result.Messages)
	{
		UE_LOG(LogTemp, Display, TEXT("%s"), *Message);
	}
	for (const FString& Warning : Result.Warnings)
	{
		UE_LOG(LogTemp, Warning, TEXT("%s"), *Warning);
	}
	for (const FString& Error : Result.Errors)
	{
		UE_LOG(LogTemp, Error, TEXT("%s"), *Error);
	}

	return Result.bSuccess ? 0 : 3;
}
