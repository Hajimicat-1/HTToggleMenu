#pragma once

#include "CoreMinimal.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInterface.h"
#include "HTToggleMenuTypes.generated.h"

UENUM(BlueprintType)
enum class EHTToggleMenuEntryMode : uint8
{
	MaterialVisibility UMETA(DisplayName = "Material Visibility"),
	TextureSwitch UMETA(DisplayName = "Texture Switch"),
	MaterialSwitch UMETA(DisplayName = "Material Switch")
};

USTRUCT(BlueprintType)
struct HTTOGGLEMENU_API FHTToggleMenuEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle")
	FName ToggleVariableName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle")
	FName SaveVariableName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle")
	FString SlotName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle")
	EHTToggleMenuEntryMode Mode = EHTToggleMenuEntryMode::MaterialVisibility;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle")
	TArray<int32> MaterialIDs;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle")
	int32 SectionIndex = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle")
	int32 LODIndex = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle")
	TArray<int32> MaterialElementIndices;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle")
	TSoftObjectPtr<UMaterialInterface> SourceMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle")
	FName TextureParameterName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle")
	TArray<TSoftObjectPtr<UTexture>> Textures;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle")
	TArray<TSoftObjectPtr<UMaterialInterface>> MaterialInterfaces;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle")
	TArray<FName> MIDVariableNames;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle")
	TArray<FText> StateLabels;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle")
	FString HotkeyHint;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle")
	FName ComponentTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle")
	int32 DefaultState = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HT Toggle")
	bool bVisibleInMenu = true;

	int32 GetStateCount() const;
	FName GetEffectiveSaveVariableName() const;
	FString GetEffectiveSlotName() const;
	FText GetEffectiveDisplayName() const;
};
