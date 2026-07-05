#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "InputCoreTypes.h"
#include "HTToggleMenuConfig.h"
#include "HTToggleMenuSettings.generated.h"

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "HT Toggle Menu"))
class HTTOGGLEMENU_API UHTToggleMenuSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UHTToggleMenuSettings();

	UPROPERTY(EditAnywhere, Config, Category = "Menu")
	TSoftObjectPtr<UHTToggleMenuConfig> DefaultConfig;

	UPROPERTY(EditAnywhere, Config, Category = "Input")
	bool bEnableRuntimeHotkey = true;

	UPROPERTY(EditAnywhere, Config, Category = "Input")
	FKey MenuKey;

	UPROPERTY(EditAnywhere, Config, Category = "Input")
	bool bRequireCtrl = false;

	UPROPERTY(EditAnywhere, Config, Category = "Input")
	bool bRequireShift = false;

	UPROPERTY(EditAnywhere, Config, Category = "Input")
	bool bRequireAlt = false;

	UPROPERTY(EditAnywhere, Config, Category = "Input")
	bool bChangeInputModeWhenOpen = true;

	UPROPERTY(EditAnywhere, Config, Category = "Input")
	bool bShowMouseCursorWhenOpen = true;

#if WITH_EDITOR
	virtual FName GetCategoryName() const override;
#endif
};
