#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "HTToggleMenuConfig.h"
#include "HTToggleMenuBlueprintLibrary.generated.h"

class UAnimInstance;
class USaveGame;

UCLASS()
class HTTOGGLEMENU_API UHTToggleMenuBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "HT Toggle Menu", meta = (WorldContext = "WorldContextObject"))
	static bool ShowHTToggleMenu(const UObject* WorldContextObject, UHTToggleMenuConfig* Config);

	UFUNCTION(BlueprintCallable, Category = "HT Toggle Menu", meta = (WorldContext = "WorldContextObject"))
	static void HideHTToggleMenu(const UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category = "HT Toggle Menu", meta = (WorldContext = "WorldContextObject"))
	static bool ToggleHTToggleMenu(const UObject* WorldContextObject, UHTToggleMenuConfig* Config);

	UFUNCTION(BlueprintCallable, Category = "HT Toggle Menu", meta = (WorldContext = "WorldContextObject"))
	static bool ToggleHTGeneratedMenu(
		const UObject* WorldContextObject,
		UAnimInstance* TargetAnimInstance,
		TSubclassOf<USaveGame> SaveGameClass,
		FText MenuTitle,
		const FString& EntriesJson,
		int32 Columns = 2);

	UFUNCTION(BlueprintCallable, Category = "HT Toggle Menu", meta = (WorldContext = "WorldContextObject"))
	static bool SetHTToggleMenuEntryState(const UObject* WorldContextObject, int32 EntryIndex, int32 NewState, bool bSaveState = true);
};
