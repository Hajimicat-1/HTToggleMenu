#pragma once

#include "Modules/ModuleManager.h"

class FHTToggleMenuModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
};
