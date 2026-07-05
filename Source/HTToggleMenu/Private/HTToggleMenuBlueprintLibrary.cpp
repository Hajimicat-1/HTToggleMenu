#include "HTToggleMenuBlueprintLibrary.h"

#include "Animation/AnimInstance.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "GameFramework/SaveGame.h"
#include "HTToggleMenuSubsystem.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace HTToggleMenuBlueprintLibrary
{
	static UHTToggleMenuSubsystem* GetSubsystem(const UObject* WorldContextObject)
	{
		if (!GEngine || !WorldContextObject)
		{
			return nullptr;
		}

		UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
		UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		return GameInstance ? GameInstance->GetSubsystem<UHTToggleMenuSubsystem>() : nullptr;
	}

	static FString GetStringField(const TSharedPtr<FJsonObject>& Object, const TCHAR* FieldName)
	{
		FString Value;
		if (Object.IsValid())
		{
			Object->TryGetStringField(FieldName, Value);
		}
		return Value;
	}

	static int32 GetIntField(const TSharedPtr<FJsonObject>& Object, const TCHAR* FieldName, const int32 DefaultValue = 0)
	{
		if (!Object.IsValid())
		{
			return DefaultValue;
		}

		double Number = 0.0;
		return Object->TryGetNumberField(FieldName, Number) ? static_cast<int32>(Number) : DefaultValue;
	}

	static bool GetBoolField(const TSharedPtr<FJsonObject>& Object, const TCHAR* FieldName, const bool DefaultValue = false)
	{
		if (!Object.IsValid())
		{
			return DefaultValue;
		}

		bool bValue = false;
		return Object->TryGetBoolField(FieldName, bValue) ? bValue : DefaultValue;
	}

	static FName GetNameField(const TSharedPtr<FJsonObject>& Object, const TCHAR* FieldName)
	{
		const FString Value = GetStringField(Object, FieldName);
		return Value.IsEmpty() ? NAME_None : FName(*Value);
	}

	static FText GetTextField(const TSharedPtr<FJsonObject>& Object, const TCHAR* FieldName)
	{
		const FString Value = GetStringField(Object, FieldName);
		return Value.IsEmpty() ? FText::GetEmpty() : FText::FromString(Value);
	}

	static void ReadIntArray(const TSharedPtr<FJsonObject>& Object, const TCHAR* FieldName, TArray<int32>& OutValues)
	{
		OutValues.Reset();
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Object.IsValid() || !Object->TryGetArrayField(FieldName, Values))
		{
			return;
		}

		for (const TSharedPtr<FJsonValue>& Value : *Values)
		{
			if (Value.IsValid())
			{
				OutValues.Add(static_cast<int32>(Value->AsNumber()));
			}
		}
	}

	static void ReadNameArray(const TSharedPtr<FJsonObject>& Object, const TCHAR* FieldName, TArray<FName>& OutValues)
	{
		OutValues.Reset();
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Object.IsValid() || !Object->TryGetArrayField(FieldName, Values))
		{
			return;
		}

		for (const TSharedPtr<FJsonValue>& Value : *Values)
		{
			const FString NameString = Value.IsValid() ? Value->AsString() : FString();
			OutValues.Add(NameString.IsEmpty() ? NAME_None : FName(*NameString));
		}
	}

	static void ReadTextArray(const TSharedPtr<FJsonObject>& Object, const TCHAR* FieldName, TArray<FText>& OutValues)
	{
		OutValues.Reset();
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Object.IsValid() || !Object->TryGetArrayField(FieldName, Values))
		{
			return;
		}

		for (const TSharedPtr<FJsonValue>& Value : *Values)
		{
			const FString TextString = Value.IsValid() ? Value->AsString() : FString();
			OutValues.Add(TextString.IsEmpty() ? FText::GetEmpty() : FText::FromString(TextString));
		}
	}

	template <typename ObjectType>
	static void ReadSoftObjectArray(const TSharedPtr<FJsonObject>& Object, const TCHAR* FieldName, TArray<TSoftObjectPtr<ObjectType>>& OutValues)
	{
		OutValues.Reset();
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Object.IsValid() || !Object->TryGetArrayField(FieldName, Values))
		{
			return;
		}

		for (const TSharedPtr<FJsonValue>& Value : *Values)
		{
			const FString PathString = Value.IsValid() ? Value->AsString() : FString();
			OutValues.Add(TSoftObjectPtr<ObjectType>(FSoftObjectPath(PathString)));
		}
	}

	static bool ParseGeneratedEntriesJson(const FString& EntriesJson, TArray<FHTToggleMenuEntry>& OutEntries)
	{
		OutEntries.Reset();

		TSharedPtr<FJsonObject> RootObject;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(EntriesJson);
		if (!FJsonSerializer::Deserialize(Reader, RootObject) || !RootObject.IsValid())
		{
			return false;
		}

		const TArray<TSharedPtr<FJsonValue>>* EntryValues = nullptr;
		if (!RootObject->TryGetArrayField(TEXT("entries"), EntryValues))
		{
			return false;
		}

		for (const TSharedPtr<FJsonValue>& EntryValue : *EntryValues)
		{
			const TSharedPtr<FJsonObject> EntryObject = EntryValue.IsValid() ? EntryValue->AsObject() : nullptr;
			if (!EntryObject.IsValid())
			{
				continue;
			}

			FHTToggleMenuEntry Entry;
			Entry.DisplayName = GetTextField(EntryObject, TEXT("displayName"));
			Entry.ToggleVariableName = GetNameField(EntryObject, TEXT("toggleVariableName"));
			Entry.SaveVariableName = GetNameField(EntryObject, TEXT("saveVariableName"));
			Entry.SlotName = GetStringField(EntryObject, TEXT("slotName"));
			Entry.Mode = static_cast<EHTToggleMenuEntryMode>(FMath::Clamp(GetIntField(EntryObject, TEXT("mode")), 0, 2));
			Entry.SectionIndex = GetIntField(EntryObject, TEXT("sectionIndex"));
			Entry.LODIndex = GetIntField(EntryObject, TEXT("lodIndex"));
			Entry.SourceMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(GetStringField(EntryObject, TEXT("sourceMaterial"))));
			Entry.TextureParameterName = GetNameField(EntryObject, TEXT("textureParameterName"));
			Entry.HotkeyHint = GetStringField(EntryObject, TEXT("hotkeyHint"));
			Entry.ComponentTag = GetNameField(EntryObject, TEXT("componentTag"));
			Entry.DefaultState = GetIntField(EntryObject, TEXT("defaultState"));
			Entry.bVisibleInMenu = GetBoolField(EntryObject, TEXT("visibleInMenu"), true);

			ReadIntArray(EntryObject, TEXT("materialIDs"), Entry.MaterialIDs);
			ReadIntArray(EntryObject, TEXT("materialElementIndices"), Entry.MaterialElementIndices);
			ReadSoftObjectArray(EntryObject, TEXT("textures"), Entry.Textures);
			ReadSoftObjectArray(EntryObject, TEXT("materialInterfaces"), Entry.MaterialInterfaces);
			ReadNameArray(EntryObject, TEXT("midVariableNames"), Entry.MIDVariableNames);
			ReadTextArray(EntryObject, TEXT("stateLabels"), Entry.StateLabels);

			OutEntries.Add(MoveTemp(Entry));
		}

		return OutEntries.Num() > 0;
	}
}

bool UHTToggleMenuBlueprintLibrary::ShowHTToggleMenu(const UObject* WorldContextObject, UHTToggleMenuConfig* Config)
{
	if (UHTToggleMenuSubsystem* Subsystem = HTToggleMenuBlueprintLibrary::GetSubsystem(WorldContextObject))
	{
		return Subsystem->ShowMenu(Config);
	}
	return false;
}

void UHTToggleMenuBlueprintLibrary::HideHTToggleMenu(const UObject* WorldContextObject)
{
	if (UHTToggleMenuSubsystem* Subsystem = HTToggleMenuBlueprintLibrary::GetSubsystem(WorldContextObject))
	{
		Subsystem->HideMenu();
	}
}

bool UHTToggleMenuBlueprintLibrary::ToggleHTToggleMenu(const UObject* WorldContextObject, UHTToggleMenuConfig* Config)
{
	if (UHTToggleMenuSubsystem* Subsystem = HTToggleMenuBlueprintLibrary::GetSubsystem(WorldContextObject))
	{
		return Subsystem->ToggleMenu(Config);
	}
	return false;
}

bool UHTToggleMenuBlueprintLibrary::ToggleHTGeneratedMenu(
	const UObject* WorldContextObject,
	UAnimInstance* TargetAnimInstance,
	const TSubclassOf<USaveGame> SaveGameClass,
	const FText MenuTitle,
	const FString& EntriesJson,
	const int32 Columns)
{
	UHTToggleMenuSubsystem* Subsystem = HTToggleMenuBlueprintLibrary::GetSubsystem(WorldContextObject);
	if (!Subsystem || !TargetAnimInstance || !SaveGameClass)
	{
		return false;
	}

	TArray<FHTToggleMenuEntry> Entries;
	if (!HTToggleMenuBlueprintLibrary::ParseGeneratedEntriesJson(EntriesJson, Entries))
	{
		return false;
	}

	UHTToggleMenuConfig* RuntimeConfig = NewObject<UHTToggleMenuConfig>(Subsystem);
	RuntimeConfig->MenuTitle = MenuTitle.IsEmpty() ? FText::FromString(TEXT("HT Toggle Menu")) : MenuTitle;
	RuntimeConfig->TargetAnimInstanceClass = TargetAnimInstance->GetClass();
	RuntimeConfig->SaveGameClass = SaveGameClass.Get();
	RuntimeConfig->Columns = FMath::Clamp(Columns, 1, 4);
	RuntimeConfig->Entries = MoveTemp(Entries);

	Subsystem->SetActiveConfig(RuntimeConfig);
	Subsystem->SetActiveTargetAnimInstance(TargetAnimInstance);
	return Subsystem->ToggleMenu(RuntimeConfig);
}

bool UHTToggleMenuBlueprintLibrary::SetHTToggleMenuEntryState(const UObject* WorldContextObject, const int32 EntryIndex, const int32 NewState, const bool bSaveState)
{
	if (UHTToggleMenuSubsystem* Subsystem = HTToggleMenuBlueprintLibrary::GetSubsystem(WorldContextObject))
	{
		return Subsystem->SetEntryState(EntryIndex, NewState, bSaveState);
	}
	return false;
}
