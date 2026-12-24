#pragma once
#include "CoreMinimal.h"

class APMPlayerController;
class SPMOverlay;

/**
 * -PMSelfTest: drives the running app through real Slate key and pointer events and checks what happened.
 * Works in packaged builds too; the verdict goes to -PMReport=<file> because Shipping has no log.
 */
class FPMSelfTest
{
public:
	FPMSelfTest(APMPlayerController* InPC, TSharedPtr<SPMOverlay> InUi);
	void Loading() { if (!bSawLoading) { bSawLoading = true; Shot(TEXT("ui_loading.png")); } }   // one picture of the loading card
	bool bSawLoading = false;
	void Tick(float DeltaSeconds);
private:
	struct FStep { FString Name; TFunction<void()> Begin; float Wait; TFunction<bool()> Check; };
	void Add(const TCHAR* Name, float Wait, TFunction<void()> Begin, TFunction<bool()> Check);
	void Key(const FKey& K, bool bDown);
	void Tap(const FKey& K) { Key(K, true); Release.Add(K); }
	void PointerAt(const FVector2D& Screen, const FKey& Button, bool bDown);
	void Click(const TCHAR* Id, float Along = 0.5f);
	void Shot(const TCHAR* Name);

	APMPlayerController* PC;
	TSharedPtr<SPMOverlay> Ui;
	TArray<FStep> Steps;
	TArray<FKey> Release;
	FString ReportFile, Dir, Report;
	FVector P0; FRotator R0; double T0 = 0; int32 Q0 = 0;
	FVector2D Mouse = FVector2D::ZeroVector;
	int32 Index = -1, Failed = 0;
	float Left = 0.f;
};
