#pragma once
#include "Commandlets/Commandlet.h"
#include "PMGenerateCommandlet.generated.h"

/** UnrealEditor-Cmd Project -run=PMGenerate [-Only=Materials,Meshes]. Rebuilds everything under /Game/Generated. */
UCLASS()
class UPMGenerateCommandlet : public UCommandlet
{
	GENERATED_BODY()
public:
	virtual int32 Main(const FString& Params) override;
};
