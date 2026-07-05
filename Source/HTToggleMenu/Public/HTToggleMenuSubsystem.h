#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "HTToggleMenuConfig.h"
#include "HTToggleMenuSubsystem.generated.h"

class SWidget;
class SHTToggleMenuWidget;
class UAnimInstance;
class USkeletalMeshComponent;

UCLASS()
class HTTOGGLEMENU_API UHTToggleMenuSubsystem : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;
	virtual bool IsTickableWhenPaused() const override;

	UFUNCTION(BlueprintCallable, Category = "HT Toggle Menu")
	void SetActiveConfig(UHTToggleMenuConfig* InConfig);

	void SetActiveTargetAnimInstance(UAnimInstance* InTargetAnimInstance);

	UFUNCTION(BlueprintPure, Category = "HT Toggle Menu")
	UHTToggleMenuConfig* GetActiveConfig() const;

	UFUNCTION(BlueprintCallable, Category = "HT Toggle Menu")
	bool ShowMenu(UHTToggleMenuConfig* InConfig = nullptr);

	UFUNCTION(BlueprintCallable, Category = "HT Toggle Menu")
	void HideMenu();

	UFUNCTION(BlueprintCallable, Category = "HT Toggle Menu")
	bool ToggleMenu(UHTToggleMenuConfig* InConfig = nullptr);

	UFUNCTION(BlueprintPure, Category = "HT Toggle Menu")
	bool IsMenuVisible() const;

	UFUNCTION(BlueprintPure, Category = "HT Toggle Menu")
	int32 GetEntryState(int32 EntryIndex) const;

	UFUNCTION(BlueprintPure, Category = "HT Toggle Menu")
	FText GetEntryStateText(int32 EntryIndex) const;

	UFUNCTION(BlueprintCallable, Category = "HT Toggle Menu")
	bool CycleEntry(int32 EntryIndex, int32 Step = 1);

	UFUNCTION(BlueprintCallable, Category = "HT Toggle Menu")
	bool SetEntryState(int32 EntryIndex, int32 NewState, bool bSaveState = true);

	bool ApplyEntryState(const FHTToggleMenuEntry& Entry, int32 NewState, bool bSaveState);
	FText BuildStateLabel(const FHTToggleMenuEntry& Entry, int32 State) const;

private:
	UWorld* GetSubsystemWorld() const;
	APlayerController* GetFirstPlayerController() const;
	bool WasMenuHotkeyPressed(APlayerController* PlayerController) const;
	bool ModifierIsDown(APlayerController* PlayerController, const FKey& LeftKey, const FKey& RightKey) const;
	USkeletalMeshComponent* FindTargetComponent(const FHTToggleMenuEntry& Entry) const;
	bool ComponentMatches(USkeletalMeshComponent* Component, const FHTToggleMenuEntry& Entry, UClass* TargetAnimClass) const;
	bool SaveEntryState(const FHTToggleMenuEntry& Entry, int32 NewState) const;
	bool LoadSavedEntryState(const FHTToggleMenuEntry& Entry, int32& OutState) const;
	void ApplyMaterialVisibility(USkeletalMeshComponent* Component, const FHTToggleMenuEntry& Entry, int32 NewState) const;
	void ApplyTextureSwitch(USkeletalMeshComponent* Component, const FHTToggleMenuEntry& Entry, int32 NewState) const;
	void ApplyMaterialSwitch(USkeletalMeshComponent* Component, const FHTToggleMenuEntry& Entry, int32 NewState) const;
	void SetMenuInputMode(bool bOpen);

	UPROPERTY(Transient)
	TObjectPtr<UHTToggleMenuConfig> ActiveConfig;

	UPROPERTY(Transient)
	TWeakObjectPtr<UAnimInstance> ActiveTargetAnimInstance;

	TSharedPtr<SHTToggleMenuWidget> MenuWidget;
	TSharedPtr<SWidget> ViewportWidget;
	mutable TWeakObjectPtr<USkeletalMeshComponent> CachedTargetComponent;
	bool bPreviousMouseCursor = false;
};
