#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "PMGameMode.generated.h"

class APMDirector;

UCLASS()
class PROCEDURALMEGADEMO_API APMPlayerController : public APlayerController
{
	GENERATED_BODY()
public:
	APMPlayerController();
	virtual void PlayerTick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	void ShowOverlay();
	UPROPERTY() TObjectPtr<APMDirector> Director;
private:
	TSharedPtr<class SPMOverlay> Overlay;
	TSharedPtr<class FPMSelfTest> SelfTest;
	bool bLooking = false;
};

UCLASS()
class PROCEDURALMEGADEMO_API APMGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	APMGameMode();
	virtual void PostLogin(APlayerController* NewPlayer) override;
};
