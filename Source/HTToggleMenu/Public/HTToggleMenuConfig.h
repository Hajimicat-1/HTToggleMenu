#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Engine/DataAsset.h"
#include "GameFramework/SaveGame.h"
#include "HTToggleMenuTypes.h"
#include "HTToggleMenuConfig.generated.h"

UCLASS(BlueprintType)
class HTTOGGLEMENU_API UHTToggleMenuConfig : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle Menu")
	FText MenuTitle;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle Menu")
	TSoftClassPtr<UAnimInstance> TargetAnimInstanceClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle Menu")
	TSoftClassPtr<USaveGame> SaveGameClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle Menu")
	FName TargetComponentTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle Menu", meta = (ClampMin = "1", ClampMax = "4"))
	int32 Columns = 2;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle Menu")
	TArray<FHTToggleMenuEntry> Entries;
};
