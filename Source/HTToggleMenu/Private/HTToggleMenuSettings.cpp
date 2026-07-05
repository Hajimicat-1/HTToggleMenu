#include "HTToggleMenuSettings.h"

#include "InputCoreTypes.h"

UHTToggleMenuSettings::UHTToggleMenuSettings()
{
	MenuKey = EKeys::F10;
}

#if WITH_EDITOR
FName UHTToggleMenuSettings::GetCategoryName() const
{
	return TEXT("Plugins");
}
#endif
