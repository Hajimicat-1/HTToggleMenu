#include "HTToggleMenuTypes.h"

int32 FHTToggleMenuEntry::GetStateCount() const
{
	if (Mode == EHTToggleMenuEntryMode::TextureSwitch)
	{
		return FMath::Max(2, Textures.Num());
	}

	if (Mode == EHTToggleMenuEntryMode::MaterialSwitch)
	{
		return FMath::Max(2, MaterialInterfaces.Num());
	}

	return MaterialIDs.Num() > 1 ? MaterialIDs.Num() + 1 : 2;
}

FName FHTToggleMenuEntry::GetEffectiveSaveVariableName() const
{
	if (!SaveVariableName.IsNone())
	{
		return SaveVariableName;
	}

	return ToggleVariableName.IsNone()
		? NAME_None
		: FName(*(ToggleVariableName.ToString() + TEXT("Save")));
}

FString FHTToggleMenuEntry::GetEffectiveSlotName() const
{
	if (!SlotName.IsEmpty())
	{
		return SlotName;
	}

	return ToggleVariableName.ToString();
}

FText FHTToggleMenuEntry::GetEffectiveDisplayName() const
{
	return DisplayName.IsEmpty() ? FText::FromName(ToggleVariableName) : DisplayName;
}
