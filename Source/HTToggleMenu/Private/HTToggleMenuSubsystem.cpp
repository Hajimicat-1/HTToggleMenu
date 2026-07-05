#include "HTToggleMenuSubsystem.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HTToggleMenuSettings.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SHTToggleMenuWidget.h"
#include "UObject/UObjectIterator.h"
#include "UObject/UnrealType.h"
#include "Widgets/SWeakWidget.h"

namespace HTToggleMenuSubsystem
{
	static FProperty* FindProperty(UObject* Object, const FName PropertyName)
	{
		return Object && !PropertyName.IsNone() ? FindFProperty<FProperty>(Object->GetClass(), PropertyName) : nullptr;
	}

	static bool GetIntegerProperty(UObject* Object, const FName PropertyName, int32& OutValue)
	{
		FProperty* Property = FindProperty(Object, PropertyName);
		FNumericProperty* NumericProperty = CastField<FNumericProperty>(Property);
		if (!NumericProperty || !NumericProperty->IsInteger())
		{
			return false;
		}

		void* ValuePtr = NumericProperty->ContainerPtrToValuePtr<void>(Object);
		OutValue = static_cast<int32>(NumericProperty->GetSignedIntPropertyValue(ValuePtr));
		return true;
	}

	static bool SetIntegerProperty(UObject* Object, const FName PropertyName, const int32 Value)
	{
		FProperty* Property = FindProperty(Object, PropertyName);
		FNumericProperty* NumericProperty = CastField<FNumericProperty>(Property);
		if (!NumericProperty || !NumericProperty->IsInteger())
		{
			return false;
		}

		void* ValuePtr = NumericProperty->ContainerPtrToValuePtr<void>(Object);
		NumericProperty->SetIntPropertyValue(ValuePtr, static_cast<int64>(Value));
		return true;
	}

	static UObject* GetObjectProperty(UObject* Object, const FName PropertyName)
	{
		FObjectPropertyBase* ObjectProperty = CastField<FObjectPropertyBase>(FindProperty(Object, PropertyName));
		return ObjectProperty ? ObjectProperty->GetObjectPropertyValue(ObjectProperty->ContainerPtrToValuePtr<void>(Object)) : nullptr;
	}

	static bool SetObjectProperty(UObject* Object, const FName PropertyName, UObject* Value)
	{
		FObjectPropertyBase* ObjectProperty = CastField<FObjectPropertyBase>(FindProperty(Object, PropertyName));
		if (!ObjectProperty)
		{
			return false;
		}

		ObjectProperty->SetObjectPropertyValue(ObjectProperty->ContainerPtrToValuePtr<void>(Object), Value);
		return true;
	}

	static TArray<int32> GetMaterialElementIndices(const FHTToggleMenuEntry& Entry)
	{
		TArray<int32> MaterialElementIndices = Entry.MaterialElementIndices;
		if (MaterialElementIndices.Num() == 0)
		{
			MaterialElementIndices.Add(0);
		}
		return MaterialElementIndices;
	}

	static FName BuildMIDVariableName(const FHTToggleMenuEntry& Entry, const TArray<int32>& MaterialElementIndices, const int32 MaterialIndex)
	{
		if (Entry.MIDVariableNames.IsValidIndex(MaterialIndex) && !Entry.MIDVariableNames[MaterialIndex].IsNone())
		{
			return Entry.MIDVariableNames[MaterialIndex];
		}

		if (Entry.ToggleVariableName.IsNone())
		{
			return NAME_None;
		}

		const FString Suffix = MaterialElementIndices.Num() > 1 && MaterialElementIndices.IsValidIndex(MaterialIndex)
			? FString::Printf(TEXT("MID_%d"), MaterialElementIndices[MaterialIndex])
			: TEXT("MID");
		return FName(*(Entry.ToggleVariableName.ToString() + Suffix));
	}

	static FString GetAssetDisplayName(const FSoftObjectPath& ObjectPath, const TCHAR* FallbackPrefix, const int32 Index)
	{
		if (ObjectPath.IsValid())
		{
			return ObjectPath.GetAssetName();
		}
		return FString::Printf(TEXT("%s %d"), FallbackPrefix, Index + 1);
	}

	static int32 WrapState(const int32 Value, const int32 StateCount)
	{
		if (StateCount <= 0)
		{
			return 0;
		}

		const int32 Remainder = Value % StateCount;
		return Remainder < 0 ? Remainder + StateCount : Remainder;
	}
}

void UHTToggleMenuSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	const UHTToggleMenuSettings* Settings = GetDefault<UHTToggleMenuSettings>();
	if (Settings && !Settings->DefaultConfig.IsNull())
	{
		ActiveConfig = Settings->DefaultConfig.LoadSynchronous();
	}
}

void UHTToggleMenuSubsystem::Deinitialize()
{
	HideMenu();
	ActiveConfig = nullptr;
	ActiveTargetAnimInstance.Reset();
	CachedTargetComponent.Reset();
	Super::Deinitialize();
}

void UHTToggleMenuSubsystem::Tick(float DeltaTime)
{
	const UHTToggleMenuSettings* Settings = GetDefault<UHTToggleMenuSettings>();
	if (!Settings || !Settings->bEnableRuntimeHotkey)
	{
		return;
	}

	APlayerController* PlayerController = GetFirstPlayerController();
	if (WasMenuHotkeyPressed(PlayerController))
	{
		ToggleMenu();
	}
}

TStatId UHTToggleMenuSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHTToggleMenuSubsystem, STATGROUP_Tickables);
}

bool UHTToggleMenuSubsystem::IsTickable() const
{
	return !IsTemplate() && GetGameInstance() != nullptr;
}

bool UHTToggleMenuSubsystem::IsTickableWhenPaused() const
{
	return true;
}

void UHTToggleMenuSubsystem::SetActiveConfig(UHTToggleMenuConfig* InConfig)
{
	ActiveConfig = InConfig;
	CachedTargetComponent.Reset();
	if (MenuWidget.IsValid())
	{
		MenuWidget->Refresh();
	}
}

void UHTToggleMenuSubsystem::SetActiveTargetAnimInstance(UAnimInstance* InTargetAnimInstance)
{
	ActiveTargetAnimInstance = InTargetAnimInstance;
	CachedTargetComponent.Reset();
}

UHTToggleMenuConfig* UHTToggleMenuSubsystem::GetActiveConfig() const
{
	return ActiveConfig;
}

bool UHTToggleMenuSubsystem::ShowMenu(UHTToggleMenuConfig* InConfig)
{
	if (InConfig)
	{
		SetActiveConfig(InConfig);
	}
	else if (!ActiveConfig)
	{
		const UHTToggleMenuSettings* Settings = GetDefault<UHTToggleMenuSettings>();
		if (Settings && !Settings->DefaultConfig.IsNull())
		{
			ActiveConfig = Settings->DefaultConfig.LoadSynchronous();
		}
	}

	if (!ActiveConfig || !GEngine || !GEngine->GameViewport)
	{
		return false;
	}

	if (!MenuWidget.IsValid())
	{
		SAssignNew(MenuWidget, SHTToggleMenuWidget)
			.Subsystem(this)
			.Config(ActiveConfig);

		ViewportWidget = SNew(SWeakWidget).PossiblyNullContent(MenuWidget.ToSharedRef());
		GEngine->GameViewport->AddViewportWidgetContent(
			ViewportWidget.ToSharedRef(),
			90);
	}
	else
	{
		MenuWidget->Refresh();
	}

	SetMenuInputMode(true);
	return true;
}

void UHTToggleMenuSubsystem::HideMenu()
{
	if (ViewportWidget.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(ViewportWidget.ToSharedRef());
	}

	ViewportWidget.Reset();
	MenuWidget.Reset();
	SetMenuInputMode(false);
}

bool UHTToggleMenuSubsystem::ToggleMenu(UHTToggleMenuConfig* InConfig)
{
	if (IsMenuVisible())
	{
		HideMenu();
		return true;
	}

	return ShowMenu(InConfig);
}

bool UHTToggleMenuSubsystem::IsMenuVisible() const
{
	return MenuWidget.IsValid();
}

int32 UHTToggleMenuSubsystem::GetEntryState(const int32 EntryIndex) const
{
	if (!ActiveConfig || !ActiveConfig->Entries.IsValidIndex(EntryIndex))
	{
		return 0;
	}

	const FHTToggleMenuEntry& Entry = ActiveConfig->Entries[EntryIndex];
	const int32 StateCount = FMath::Max(1, Entry.GetStateCount());
	int32 CurrentState = Entry.DefaultState;

	if (USkeletalMeshComponent* Component = FindTargetComponent(Entry))
	{
		if (UAnimInstance* AnimInstance = Component->GetAnimInstance())
		{
			if (HTToggleMenuSubsystem::GetIntegerProperty(AnimInstance, Entry.ToggleVariableName, CurrentState))
			{
				return HTToggleMenuSubsystem::WrapState(CurrentState, StateCount);
			}
		}
	}

	if (LoadSavedEntryState(Entry, CurrentState))
	{
		return HTToggleMenuSubsystem::WrapState(CurrentState, StateCount);
	}

	return HTToggleMenuSubsystem::WrapState(CurrentState, StateCount);
}

FText UHTToggleMenuSubsystem::GetEntryStateText(const int32 EntryIndex) const
{
	if (!ActiveConfig || !ActiveConfig->Entries.IsValidIndex(EntryIndex))
	{
		return FText::GetEmpty();
	}

	const FHTToggleMenuEntry& Entry = ActiveConfig->Entries[EntryIndex];
	const int32 State = GetEntryState(EntryIndex);
	return BuildStateLabel(Entry, State);
}

bool UHTToggleMenuSubsystem::CycleEntry(const int32 EntryIndex, const int32 Step)
{
	if (!ActiveConfig || !ActiveConfig->Entries.IsValidIndex(EntryIndex))
	{
		return false;
	}

	const FHTToggleMenuEntry& Entry = ActiveConfig->Entries[EntryIndex];
	const int32 StateCount = FMath::Max(1, Entry.GetStateCount());
	const int32 CurrentState = GetEntryState(EntryIndex);
	return SetEntryState(EntryIndex, HTToggleMenuSubsystem::WrapState(CurrentState + Step, StateCount), true);
}

bool UHTToggleMenuSubsystem::SetEntryState(const int32 EntryIndex, const int32 NewState, const bool bSaveState)
{
	if (!ActiveConfig || !ActiveConfig->Entries.IsValidIndex(EntryIndex))
	{
		return false;
	}

	const FHTToggleMenuEntry& Entry = ActiveConfig->Entries[EntryIndex];
	const int32 StateCount = FMath::Max(1, Entry.GetStateCount());
	const int32 NormalizedState = HTToggleMenuSubsystem::WrapState(NewState, StateCount);
	return ApplyEntryState(Entry, NormalizedState, bSaveState);
}

bool UHTToggleMenuSubsystem::ApplyEntryState(const FHTToggleMenuEntry& Entry, const int32 NewState, const bool bSaveState)
{
	USkeletalMeshComponent* Component = FindTargetComponent(Entry);
	if (!Component)
	{
		return false;
	}

	if (UAnimInstance* AnimInstance = Component->GetAnimInstance())
	{
		HTToggleMenuSubsystem::SetIntegerProperty(AnimInstance, Entry.ToggleVariableName, NewState);
	}

	if (bSaveState)
	{
		SaveEntryState(Entry, NewState);
	}

	switch (Entry.Mode)
	{
	case EHTToggleMenuEntryMode::TextureSwitch:
		ApplyTextureSwitch(Component, Entry, NewState);
		break;
	case EHTToggleMenuEntryMode::MaterialSwitch:
		ApplyMaterialSwitch(Component, Entry, NewState);
		break;
	case EHTToggleMenuEntryMode::MaterialVisibility:
	default:
		ApplyMaterialVisibility(Component, Entry, NewState);
		break;
	}

	if (MenuWidget.IsValid())
	{
		MenuWidget->Refresh();
	}

	return true;
}

FText UHTToggleMenuSubsystem::BuildStateLabel(const FHTToggleMenuEntry& Entry, const int32 State) const
{
	if (Entry.StateLabels.IsValidIndex(State) && !Entry.StateLabels[State].IsEmpty())
	{
		return Entry.StateLabels[State];
	}

	if (Entry.Mode == EHTToggleMenuEntryMode::TextureSwitch)
	{
		const FString Name = Entry.Textures.IsValidIndex(State)
			? HTToggleMenuSubsystem::GetAssetDisplayName(Entry.Textures[State].ToSoftObjectPath(), TEXT("Texture"), State)
			: FString::Printf(TEXT("State %d"), State);
		return FText::FromString(FString::Printf(TEXT("%d/%d  %s"), State + 1, Entry.GetStateCount(), *Name));
	}

	if (Entry.Mode == EHTToggleMenuEntryMode::MaterialSwitch)
	{
		const FString Name = Entry.MaterialInterfaces.IsValidIndex(State)
			? HTToggleMenuSubsystem::GetAssetDisplayName(Entry.MaterialInterfaces[State].ToSoftObjectPath(), TEXT("Material"), State)
			: FString::Printf(TEXT("State %d"), State);
		return FText::FromString(FString::Printf(TEXT("%d/%d  %s"), State + 1, Entry.GetStateCount(), *Name));
	}

	if (Entry.MaterialIDs.Num() > 1)
	{
		if (Entry.MaterialIDs.IsValidIndex(State))
		{
			return FText::FromString(FString::Printf(TEXT("%d/%d  Material %d"), State + 1, Entry.GetStateCount(), Entry.MaterialIDs[State]));
		}
		return FText::FromString(FString::Printf(TEXT("%d/%d  Hidden"), State + 1, Entry.GetStateCount()));
	}

	return FText::FromString(State == 0 ? TEXT("1/2  Visible") : TEXT("2/2  Hidden"));
}

UWorld* UHTToggleMenuSubsystem::GetSubsystemWorld() const
{
	return GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
}

APlayerController* UHTToggleMenuSubsystem::GetFirstPlayerController() const
{
	UWorld* World = GetSubsystemWorld();
	return World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
}

bool UHTToggleMenuSubsystem::WasMenuHotkeyPressed(APlayerController* PlayerController) const
{
	const UHTToggleMenuSettings* Settings = GetDefault<UHTToggleMenuSettings>();
	if (!Settings || !PlayerController || !Settings->MenuKey.IsValid())
	{
		return false;
	}

	if (!PlayerController->WasInputKeyJustPressed(Settings->MenuKey))
	{
		return false;
	}

	if (Settings->bRequireCtrl && !ModifierIsDown(PlayerController, EKeys::LeftControl, EKeys::RightControl))
	{
		return false;
	}
	if (Settings->bRequireShift && !ModifierIsDown(PlayerController, EKeys::LeftShift, EKeys::RightShift))
	{
		return false;
	}
	if (Settings->bRequireAlt && !ModifierIsDown(PlayerController, EKeys::LeftAlt, EKeys::RightAlt))
	{
		return false;
	}

	return true;
}

bool UHTToggleMenuSubsystem::ModifierIsDown(APlayerController* PlayerController, const FKey& LeftKey, const FKey& RightKey) const
{
	return PlayerController && (PlayerController->IsInputKeyDown(LeftKey) || PlayerController->IsInputKeyDown(RightKey));
}

USkeletalMeshComponent* UHTToggleMenuSubsystem::FindTargetComponent(const FHTToggleMenuEntry& Entry) const
{
	if (!ActiveConfig)
	{
		return nullptr;
	}

	UClass* TargetAnimClass = ActiveConfig->TargetAnimInstanceClass.LoadSynchronous();
	if (ActiveTargetAnimInstance.IsValid())
	{
		USkeletalMeshComponent* TargetComponent = ActiveTargetAnimInstance->GetOwningComponent();
		if (ComponentMatches(TargetComponent, Entry, TargetAnimClass))
		{
			CachedTargetComponent = TargetComponent;
			return TargetComponent;
		}
	}

	if (CachedTargetComponent.IsValid() && ComponentMatches(CachedTargetComponent.Get(), Entry, TargetAnimClass))
	{
		return CachedTargetComponent.Get();
	}

	if (APlayerController* PlayerController = GetFirstPlayerController())
	{
		if (APawn* Pawn = PlayerController->GetPawn())
		{
			TArray<USkeletalMeshComponent*> Components;
			Pawn->GetComponents<USkeletalMeshComponent>(Components);
			for (USkeletalMeshComponent* Component : Components)
			{
				if (ComponentMatches(Component, Entry, TargetAnimClass))
				{
					CachedTargetComponent = Component;
					return Component;
				}
			}
		}
	}

	UWorld* World = GetSubsystemWorld();
	for (TObjectIterator<USkeletalMeshComponent> It; It; ++It)
	{
		USkeletalMeshComponent* Component = *It;
		if (Component && Component->GetWorld() == World && ComponentMatches(Component, Entry, TargetAnimClass))
		{
			CachedTargetComponent = Component;
			return Component;
		}
	}

	return nullptr;
}

bool UHTToggleMenuSubsystem::ComponentMatches(USkeletalMeshComponent* Component, const FHTToggleMenuEntry& Entry, UClass* TargetAnimClass) const
{
	if (!Component || !Component->IsRegistered())
	{
		return false;
	}

	const FName RequiredTag = !Entry.ComponentTag.IsNone() ? Entry.ComponentTag : (ActiveConfig ? ActiveConfig->TargetComponentTag : NAME_None);
	if (!RequiredTag.IsNone() && !Component->ComponentHasTag(RequiredTag))
	{
		return false;
	}

	if (TargetAnimClass)
	{
		UAnimInstance* AnimInstance = Component->GetAnimInstance();
		if (!AnimInstance || !AnimInstance->IsA(TargetAnimClass))
		{
			return false;
		}
	}

	return true;
}

bool UHTToggleMenuSubsystem::SaveEntryState(const FHTToggleMenuEntry& Entry, const int32 NewState) const
{
	if (!ActiveConfig)
	{
		return false;
	}

	UClass* SaveGameClass = ActiveConfig->SaveGameClass.LoadSynchronous();
	if (!SaveGameClass || !SaveGameClass->IsChildOf(USaveGame::StaticClass()))
	{
		return false;
	}

	const FString SlotName = Entry.GetEffectiveSlotName();
	if (SlotName.IsEmpty())
	{
		return false;
	}

	USaveGame* SaveGame = nullptr;
	if (UGameplayStatics::DoesSaveGameExist(SlotName, 0))
	{
		SaveGame = UGameplayStatics::LoadGameFromSlot(SlotName, 0);
	}
	if (!SaveGame)
	{
		SaveGame = UGameplayStatics::CreateSaveGameObject(SaveGameClass);
	}
	if (!SaveGame)
	{
		return false;
	}

	if (!HTToggleMenuSubsystem::SetIntegerProperty(SaveGame, Entry.GetEffectiveSaveVariableName(), NewState))
	{
		return false;
	}

	return UGameplayStatics::SaveGameToSlot(SaveGame, SlotName, 0);
}

bool UHTToggleMenuSubsystem::LoadSavedEntryState(const FHTToggleMenuEntry& Entry, int32& OutState) const
{
	TArray<FString> SlotCandidates;
	SlotCandidates.Add(Entry.GetEffectiveSlotName());
	const FString LegacySlotName = Entry.ToggleVariableName.ToString();
	if (!LegacySlotName.IsEmpty())
	{
		SlotCandidates.AddUnique(LegacySlotName);
	}

	for (const FString& SlotName : SlotCandidates)
	{
		if (SlotName.IsEmpty() || !UGameplayStatics::DoesSaveGameExist(SlotName, 0))
		{
			continue;
		}

		USaveGame* SaveGame = UGameplayStatics::LoadGameFromSlot(SlotName, 0);
		if (HTToggleMenuSubsystem::GetIntegerProperty(SaveGame, Entry.GetEffectiveSaveVariableName(), OutState))
		{
			return true;
		}
	}

	return false;
}

void UHTToggleMenuSubsystem::ApplyMaterialVisibility(USkeletalMeshComponent* Component, const FHTToggleMenuEntry& Entry, const int32 NewState) const
{
	if (!Component)
	{
		return;
	}

	const TArray<int32>& MaterialIDs = Entry.MaterialIDs;
	if (MaterialIDs.Num() <= 1)
	{
		const int32 MaterialID = MaterialIDs.Num() > 0 ? MaterialIDs[0] : 0;
		Component->ShowMaterialSection(MaterialID, Entry.SectionIndex, NewState == 0, Entry.LODIndex);
		return;
	}

	for (int32 MaterialIndex = 0; MaterialIndex < MaterialIDs.Num(); ++MaterialIndex)
	{
		const bool bShow = NewState == MaterialIndex;
		Component->ShowMaterialSection(MaterialIDs[MaterialIndex], Entry.SectionIndex, bShow, Entry.LODIndex);
	}
}

void UHTToggleMenuSubsystem::ApplyTextureSwitch(USkeletalMeshComponent* Component, const FHTToggleMenuEntry& Entry, const int32 NewState) const
{
	if (!Component || !Entry.Textures.IsValidIndex(NewState))
	{
		return;
	}

	UTexture* Texture = Entry.Textures[NewState].LoadSynchronous();
	if (!Texture || Entry.TextureParameterName.IsNone())
	{
		return;
	}

	UAnimInstance* AnimInstance = Component->GetAnimInstance();
	UMaterialInterface* SourceMaterial = Entry.SourceMaterial.LoadSynchronous();
	const TArray<int32> MaterialElementIndices = HTToggleMenuSubsystem::GetMaterialElementIndices(Entry);

	for (int32 MaterialIndex = 0; MaterialIndex < MaterialElementIndices.Num(); ++MaterialIndex)
	{
		const int32 ElementIndex = MaterialElementIndices[MaterialIndex];
		const FName MIDVariableName = HTToggleMenuSubsystem::BuildMIDVariableName(Entry, MaterialElementIndices, MaterialIndex);
		UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(HTToggleMenuSubsystem::GetObjectProperty(AnimInstance, MIDVariableName));

		if (!MID)
		{
			MID = Cast<UMaterialInstanceDynamic>(Component->GetMaterial(ElementIndex));
		}

		if (!MID)
		{
			MID = Component->CreateDynamicMaterialInstance(ElementIndex, SourceMaterial);
			if (AnimInstance && MID)
			{
				HTToggleMenuSubsystem::SetObjectProperty(AnimInstance, MIDVariableName, MID);
			}
		}

		if (MID)
		{
			MID->SetTextureParameterValue(Entry.TextureParameterName, Texture);
		}
	}
}

void UHTToggleMenuSubsystem::ApplyMaterialSwitch(USkeletalMeshComponent* Component, const FHTToggleMenuEntry& Entry, const int32 NewState) const
{
	if (!Component || !Entry.MaterialInterfaces.IsValidIndex(NewState))
	{
		return;
	}

	UMaterialInterface* Material = Entry.MaterialInterfaces[NewState].LoadSynchronous();
	if (!Material)
	{
		return;
	}

	const TArray<int32> MaterialElementIndices = HTToggleMenuSubsystem::GetMaterialElementIndices(Entry);
	for (const int32 ElementIndex : MaterialElementIndices)
	{
		Component->SetMaterial(ElementIndex, Material);
	}
}

void UHTToggleMenuSubsystem::SetMenuInputMode(const bool bOpen)
{
	const UHTToggleMenuSettings* Settings = GetDefault<UHTToggleMenuSettings>();
	APlayerController* PlayerController = GetFirstPlayerController();
	if (!Settings || !PlayerController)
	{
		return;
	}

	if (bOpen)
	{
		bPreviousMouseCursor = PlayerController->bShowMouseCursor;
		if (Settings->bShowMouseCursorWhenOpen)
		{
			PlayerController->bShowMouseCursor = true;
		}
		if (Settings->bChangeInputModeWhenOpen)
		{
			FInputModeGameAndUI InputMode;
			InputMode.SetHideCursorDuringCapture(false);
			PlayerController->SetInputMode(InputMode);
		}
	}
	else
	{
		if (Settings->bShowMouseCursorWhenOpen)
		{
			PlayerController->bShowMouseCursor = bPreviousMouseCursor;
		}
		if (Settings->bChangeInputModeWhenOpen)
		{
			FInputModeGameOnly InputMode;
			PlayerController->SetInputMode(InputMode);
		}
	}
}
