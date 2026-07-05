#pragma once

#include "Commandlets/Commandlet.h"
#include "HTToggleMenuRepairCommandlet.generated.h"

UCLASS()
class UHTToggleMenuRepairCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UHTToggleMenuRepairCommandlet();

	virtual int32 Main(const FString& Params) override;
};
