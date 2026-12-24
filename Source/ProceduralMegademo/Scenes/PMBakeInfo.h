#pragma once
#include "Engine/DataAsset.h"
#include "PMBakeInfo.generated.h"

/** Column layout of the baked rigid body motion: ground cars first, then the signs of the breaking lots, then their pieces. */
UCLASS()
class PROCEDURALMEGADEMO_API UPMBakeInfo : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<int32> Lots;
	UPROPERTY() TArray<int32> First;
	UPROPERTY() TArray<int32> Signs;
	UPROPERTY() int32 Bodies = 0;
};
