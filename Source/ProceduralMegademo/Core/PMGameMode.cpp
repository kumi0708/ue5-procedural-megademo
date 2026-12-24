#include "Core/PMGameMode.h"
#include "Core/PMDirector.h"
#include "UI/PMOverlay.h"
#include "Audio/PMAudio.h"
#include "Core/PMSelfTest.h"
#include "Scenes/Generation.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

APMGameMode::APMGameMode()
{
	DefaultPawnClass = nullptr;
	PlayerControllerClass = APMPlayerController::StaticClass();
	HUDClass = nullptr;
}

void APMGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	if (APMPlayerController* PC = Cast<APMPlayerController>(NewPlayer))
	{
		PC->Director = GetWorld()->SpawnActor<APMDirector>();
		PC->SetViewTarget(PC->Director);
		PC->ShowOverlay();
	}
}

APMPlayerController::APMPlayerController()
{
	bAutoManageActiveCameraTarget = false;
	bShowMouseCursor = true;
}

void APMPlayerController::ShowOverlay()
{
	UGameViewportClient* View = GetWorld()->GetGameViewport();
	if (!View || !Director || !Director->bShowHud || FParse::Param(FCommandLine::Get(), TEXT("PMNoUI"))) { return; }
	View->AddViewportWidgetContent(SAssignNew(Overlay, SPMOverlay).Director(Director), 10);
	FInputModeGameAndUI Mode;
	Mode.SetHideCursorDuringCapture(true);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(Mode);
	if (FParse::Param(FCommandLine::Get(), TEXT("PMSelfTest"))) { SelfTest = MakeShared<FPMSelfTest>(this, Overlay); }
}

void APMPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Overlay && GetWorld() && GetWorld()->GetGameViewport()) { GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(Overlay.ToSharedRef()); }
	SelfTest.Reset();
	Overlay.Reset();
	Super::EndPlay(Reason);
}

void APMPlayerController::PlayerTick(float DeltaSeconds)
{
	Super::PlayerTick(DeltaSeconds);
	if (!Director) { return; }
	if (Director->IsWarming() && SelfTest && Director->GetWarmSeconds() > 1.0) { SelfTest->Loading(); }
	if (Director->IsWarming()) { if (WasInputKeyJustPressed(EKeys::Escape)) { ConsoleCommand(TEXT("quit")); } return; }
	if (SelfTest) { SelfTest->Tick(DeltaSeconds); }
	FDemoClock& Clock = Director->Clock;
	auto Pressed = [this](const FKey& K)
	{
		const bool bHit = WasInputKeyJustPressed(K);
		if (bHit && Overlay) { Overlay->Touch(); }
		return bHit;
	};
	auto Axis = [this](const FKey& Plus, const FKey& Minus) { return double(IsInputKeyDown(Plus)) - double(IsInputKeyDown(Minus)); };

	if (Pressed(EKeys::SpaceBar)) { Clock.SetPaused(!Clock.IsPaused()); }
	if (Pressed(EKeys::F)) { Clock.SetRate(Clock.GetRate() < 1.0 ? 1.0 : 0.25); }
	if (Pressed(EKeys::R)) { Director->ReturnToDirector(); }
	if (Pressed(EKeys::H)) { Director->bShowHud = !Director->bShowHud; }
	if (Pressed(EKeys::T)) { Director->bTechnical = !Director->bTechnical; }
	auto Jump = [this, &Clock](double S) { if (Director->bGeneration) { Director->SeekGeneration(Director->GetGenerationTime() + S); } else { Clock.Seek(Clock.GetTime() + S); } };
	if (Pressed(EKeys::Left)) { Jump(-5.0); }
	if (Pressed(EKeys::Right)) { Jump(5.0); }
	if (Pressed(EKeys::G)) { if (Overlay) { Overlay->DismissTitle(); } Director->SetGeneration(!Director->bGeneration); }
	if (Pressed(EKeys::M) && Director->Audio) { Director->Audio->SetMuted(!Director->Audio->IsMuted()); }
	if (Pressed(EKeys::F11)) { APMDirector::ToggleFullscreen(); }
	if (Pressed(EKeys::Escape)) { ConsoleCommand(TEXT("quit")); }
	static const FKey Digits[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven };
	for (int32 I = 0; I < 7; ++I) { if (!Pressed(Digits[I])) { continue; }
		if (Director->bGeneration) { if (I < FPMGeneration::Stages) { Director->SeekGeneration(FPMGeneration::Starts()[I]); } } else { Clock.SeekChapter(EPMChapter(I)); } }
	static const FKey Functions[] = { EKeys::F5, EKeys::F6, EKeys::F7, EKeys::F8 };
	for (int32 I = 0; I < 4; ++I) { if (Pressed(Functions[I])) { Director->SetQuality(EPMQuality(I)); } }

	if (Pressed(EKeys::C)) { if (Director->bFreeCamera) { Director->ReturnToDirector(); } else { Director->EnterFreeCamera(); } }
	if (Pressed(EKeys::F1) && Overlay) { Overlay->ToggleHelp(); }
	if (Pressed(EKeys::MouseScrollUp)) { Director->ScaleFlySpeed(1.2f); }
	if (Pressed(EKeys::MouseScrollDown)) { Director->ScaleFlySpeed(1.f / 1.2f); }

	// Hold the right button to look around; the cursor stays free for the interface otherwise.
	bLooking = IsInputKeyDown(EKeys::RightMouseButton);
	FVector2D Look = FVector2D::ZeroVector;
	if (bLooking)
	{
		float MX = 0.f, MY = 0.f;
		GetInputMouseDelta(MX, MY);
		Look = FVector2D(MX, MY) * 1.8;
	}
	bShowMouseCursor = !bLooking;
	const FVector Move(Axis(EKeys::W, EKeys::S), Axis(EKeys::D, EKeys::A), Axis(EKeys::E, EKeys::Q));
	if (Overlay && (!Move.IsNearlyZero() || bLooking)) { Overlay->DismissTitle(); }
	Director->MoveFreeCamera(Move, Look, DeltaSeconds, IsInputKeyDown(EKeys::LeftShift));
}
