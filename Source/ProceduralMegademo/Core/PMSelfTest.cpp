#include "Core/PMSelfTest.h"
#include "ProceduralMegademo.h"
#include "Core/PMDirector.h"
#include "Audio/PMAudio.h"
#include "Scenes/Land.h"
#include "Scenes/City.h"
#include "Core/PMGameMode.h"
#include "UI/PMOverlay.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformMisc.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "RHI.h"
#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "UnrealClient.h"

void FPMSelfTest::Add(const TCHAR* Name, float Wait, TFunction<void()> Begin, TFunction<bool()> Check) { Steps.Add({ Name, MoveTemp(Begin), Wait, MoveTemp(Check) }); }

void FPMSelfTest::Key(const FKey& K, bool bDown)
{
	const uint32* Code = nullptr; const uint32* Char = nullptr;
	FInputKeyManager::Get().GetCodesFromKey(K, Code, Char);
	const FKeyEvent E(K, FModifierKeysState(), 0, false, Char ? *Char : 0, Code ? *Code : 0);
	if (bDown) { FSlateApplication::Get().ProcessKeyDownEvent(E); } else { FSlateApplication::Get().ProcessKeyUpEvent(E); }
}

void FPMSelfTest::PointerAt(const FVector2D& Screen, const FKey& Button, bool bDown)
{
	TSet<FKey> Down; if (bDown) { Down.Add(Button); }
	const FPointerEvent E(0u, 0u, Screen, Mouse, Down, Button, 0.f, FModifierKeysState());
	Mouse = Screen;
	if (bDown) { FSlateApplication::Get().ProcessMouseButtonDownEvent(nullptr, E); } else { FSlateApplication::Get().ProcessMouseButtonUpEvent(E); }
}

void FPMSelfTest::Click(const TCHAR* Id, float Along)
{
	const TSharedPtr<SWidget> W = Ui->Find(Id);
	if (!W) { UE_LOG(LogMegademo, Error, TEXT("SELFTEST no widget %s"), Id); return; }
	const FGeometry& G = W->GetTickSpaceGeometry();
	const FVector2D At = FVector2D(G.LocalToAbsolute(FVector2f(G.GetLocalSize().X * Along, G.GetLocalSize().Y * 0.6f)));
	FSlateApplication::Get().ProcessMouseMoveEvent(FPointerEvent(0u, 0u, At, Mouse, TSet<FKey>(), EKeys::Invalid, 0.f, FModifierKeysState()));
	PointerAt(At, EKeys::LeftMouseButton, true);
	PointerAt(At, EKeys::LeftMouseButton, false);
}

void FPMSelfTest::Shot(const TCHAR* Name) { FScreenshotRequest::RequestScreenshot(Dir / Name, true, false); }

FPMSelfTest::FPMSelfTest(APMPlayerController* InPC, TSharedPtr<SPMOverlay> InUi) : PC(InPC), Ui(InUi)
{
	FParse::Value(FCommandLine::Get(), TEXT("PMReport="), ReportFile, false);
	FParse::Value(FCommandLine::Get(), TEXT("PMShotDir="), Dir, false);
	APMDirector* D = PC->Director;
	auto None = []() {};
	auto Yes = []() { return true; };
	Add(TEXT("warm up"), 6.f, None, [D]() { return D->GetActiveScene() != nullptr; });
	Add(TEXT("title screenshot"), 1.f, [this]() { Shot(TEXT("ui_title.png")); }, Yes);
	Add(TEXT("click: swim freely"), 1.2f, [this]() { Click(TEXT("swim")); }, [D]() { return D->bFreeCamera; });
	Add(TEXT("help screenshot"), 0.6f, [this]() { Shot(TEXT("ui_help.png")); }, Yes);
	Add(TEXT("click: close help"), 0.4f, [this]() { Click(TEXT("closehelp")); }, [this]() { return !Ui->IsHelpOpen(); });
	Add(TEXT("key W flies forward"), 1.f, [this, D]() { P0 = D->GetCameraLocation(); Key(EKeys::W, true); Release.Add(EKeys::W); }, [this, D]() { return (D->GetCameraLocation() - P0).Size() > 150.0; });
	Add(TEXT("stops after release"), 1.5f, None, [this, D]() { P0 = D->GetCameraLocation(); return true; });
	Add(TEXT("camera is at rest"), 0.5f, None, [this, D]() { return (D->GetCameraLocation() - P0).Size() < 5.0; });
	Add(TEXT("key E rises"), 0.8f, [this, D]() { P0 = D->GetCameraLocation(); Key(EKeys::E, true); Release.Add(EKeys::E); }, [this, D]() { return D->GetCameraLocation().Z - P0.Z > 80.0; });
	Add(TEXT("right drag looks around"), 0.8f, [this, D]()
	{
		R0 = D->GetCameraRotation();
		const FVector2D C(Ui->GetTickSpaceGeometry().LocalToAbsolute(Ui->GetTickSpaceGeometry().GetLocalSize() * 0.4f));
		PointerAt(C, EKeys::RightMouseButton, true);
		TSet<FKey> Held; Held.Add(EKeys::RightMouseButton);
		for (int32 I = 1; I <= 8; ++I) { FSlateApplication::Get().ProcessMouseMoveEvent(FPointerEvent(0u, 0u, C + FVector2D(I * 6, 0), C + FVector2D((I - 1) * 6, 0), FVector2D(6, 0), Held, FModifierKeysState())); }
	}, [this, D]() { const bool bOk = FMath::Abs(FRotator::NormalizeAxis(D->GetCameraRotation().Yaw - R0.Yaw)) > 2.0; PointerAt(Mouse, EKeys::RightMouseButton, false); return bOk; });
	Add(TEXT("click: director camera"), 0.5f, [this]() { Click(TEXT("director")); }, [D]() { return !D->bFreeCamera; });
	Add(TEXT("click: pause"), 0.4f, [this]() { Click(TEXT("play")); }, [D]() { return D->Clock.IsPaused(); });
	Add(TEXT("space resumes after a click"), 0.4f, [this]() { Tap(EKeys::SpaceBar); }, [D]() { return !D->Clock.IsPaused(); });
	Add(TEXT("key F slow motion"), 0.3f, [this]() { Tap(EKeys::F); }, [D]() { return D->Clock.GetRate() < 1.0; });
	Add(TEXT("click: slow off"), 0.3f, [this]() { Click(TEXT("slow")); }, [D]() { return D->Clock.GetRate() == 1.0; });
	Add(TEXT("timeline click seeks"), 0.3f, [this]() { Click(TEXT("timeline"), 0.36f); }, [D]() { return FMath::Abs(D->Clock.GetTime() - 65.0) < 2.0; });
	Add(TEXT("last chapter opens from the timeline"), 0.6f, [this]() { Click(TEXT("timeline"), 0.95f); }, [D]() { return D->GetActiveScene() && FMath::Abs(D->Clock.GetTime() - 171.6) < 2.0; });
	Add(TEXT("right arrow +5 s"), 0.2f, [this, D]() { D->Clock.Seek(65.0); T0 = D->Clock.GetTime(); Tap(EKeys::Right); }, [this, D]() { return FMath::Abs(D->Clock.GetTime() - T0 - 5.0) < 1.5; });
	Add(TEXT("key T technical"), 0.8f, [this]() { Tap(EKeys::T); }, [D]() { return D->bTechnical; });
	Add(TEXT("environment and configuration"), 0.2f, None, [this]() { const FString T = Ui->InfoText(); Report += T + LINE_TERMINATOR; return T.Contains(TEXT("Unreal Engine 5.")) && T.Contains(GRHIAdapterName) && !GRHIAdapterName.IsEmpty() && !T.Contains(TEXT(" 0 x 0")); });
	Add(TEXT("technical screenshot"), 0.6f, [this]() { Shot(TEXT("ui_technical.png")); }, Yes);
	Add(TEXT("click: quality"), 2.f, [this, D]() { Q0 = int32(D->GetQuality()); Click(TEXT("quality")); }, [this, D]() { return int32(D->GetQuality()) == (Q0 + 1) % 4; });
	Add(TEXT("quality restored"), 2.f, [this, D]() { D->SetQuality(EPMQuality(Q0)); Tap(EKeys::T); }, [D]() { return D->GetActiveScene() != nullptr && !D->bTechnical; });
	Add(TEXT("music follows the clock"), 1.5f, [this, D]() { Report += FString::Printf(TEXT("  audio device: %s"), D->Audio ? TEXT("yes") : TEXT("none, not checked")) + LINE_TERMINATOR; },
		[D]() { return !D->Audio || (D->Audio->IsReady() && FMath::Abs(D->Audio->GetPlayhead() - D->Clock.GetTime()) < 0.2); });
	Add(TEXT("interface hides when idle"), 4.5f, None, [this]() { return Ui->GetShown() < 0.02f; });
	Add(TEXT("FPS stays visible"), 0.6f, [this]() { Shot(TEXT("ui_idle.png")); }, [this]() { return Ui->GetFps() > 1.f; });
	Add(TEXT("the end runs into the beginning"), 1.5f, [D]() { D->Clock.Seek(179.4); }, [D]() { return D->GetActiveScene() && D->Clock.GetTime() < 4.0; });
	Add(TEXT("Origin runs on into Genesis"), 2.f, [D]() { D->Clock.Seek(19.0); }, [D]() { return D->GetActiveScene() && D->Clock.GetTime() > 20.0 && D->Clock.GetTime() < 23.0; });
	Add(TEXT("free flight over the island"), 1.5f, [this, D]() { D->Clock.Seek(38.0); Tap(EKeys::C); P0 = D->GetCameraLocation(); Key(EKeys::W, true); Release.Add(EKeys::W); }, [this, D]() { return D->bFreeCamera && (D->GetCameraLocation() - P0).Size() > 1000.0; });
	Add(TEXT("cannot sink into the ground"), 2.f, [this, D]() { D->Clock.SetPaused(true); Key(EKeys::Q, true); Key(EKeys::LeftShift, true); Release.Add(EKeys::Q); Release.Add(EKeys::LeftShift); }, [D]() { const FVector P = D->GetCameraLocation(); return P.Z > FPMLand::Height(P.X, P.Y) + 100.0; });
	Add(TEXT("free camera is re-seated in Life"), 1.f, [D]() { D->Clock.SetPaused(false); D->Clock.Seek(49.5); }, [D]() { return D->bFreeCamera && D->Clock.GetTime() > 50.0 && D->GetCameraLocation().Size() < 9000.0; });
	Add(TEXT("Life runs on into Civilization"), 2.f, [D]() { D->Clock.Seek(79.0); }, [D]() { return D->GetActiveScene() && D->Clock.GetTime() > 80.0 && D->Clock.GetTime() < 83.0; });
	Add(TEXT("buildings are solid"), 2.5f, [this, D]() { D->Clock.Seek(98.0); D->Clock.SetPaused(true); Key(EKeys::D, true); Key(EKeys::LeftShift, true); Release.Add(EKeys::D); Release.Add(EKeys::LeftShift); }, [D]() { const FVector P = D->GetCameraLocation(); D->Clock.SetPaused(false); return FPMCity::PushOut(P).Equals(P, 60.0); });
	Add(TEXT("Civilization runs on into Collapse"), 2.f, [D]() { D->Clock.SetPaused(false); D->Clock.Seek(109.0); }, [D]() { return D->GetActiveScene() && D->Clock.GetTime() > 110.0 && D->Clock.GetTime() < 113.0; });
	Add(TEXT("time runs backwards through the collapse"), 1.f, [D]() { D->Clock.Seek(124.0); }, [D]() { D->Clock.Seek(112.0); return D->GetActiveScene() != nullptr; });
	Add(TEXT("Collapse runs on into Beyond"), 2.f, [D]() { D->Clock.Seek(139.0); }, [D]() { return D->GetActiveScene() && D->Clock.GetTime() > 140.0 && D->Clock.GetTime() < 143.0; });
	Add(TEXT("free camera travels with the fleet"), 1.5f, [this, D]() { D->Clock.Seek(146.0); D->EnterFreeCamera(); P0 = D->GetCameraLocation(); }, [this, D]() { return D->bFreeCamera && D->GetCameraLocation().X - P0.X > 8000.0; });
	Add(TEXT("free camera stays inside the gate"), 1.5f, [D]() { D->Clock.Seek(161.0); }, [D]() { const FVector P = D->GetCameraLocation(); return P.X < 0.0 || FVector2D(P.Y, P.Z).Size() < 16000.0; });
	Add(TEXT("Beyond runs on into Return"), 2.f, [D]() { D->Clock.Seek(169.0); }, [D]() { return D->GetActiveScene() && D->Clock.GetTime() > 170.0 && D->Clock.GetTime() < 173.0; });
	Add(TEXT("controls are up"), 0.6f, [this]() { Ui->Touch(); }, [this]() { return Ui->GetShown() > 0.9f; });
	Add(TEXT("click: generation mode"), 3.2f, [this]() { Click(TEXT("generation")); }, [D]() { return D->bGeneration && !D->bFreeCamera && D->GetGenerationTime() > 1.0; });
	Add(TEXT("generation screenshot"), 0.6f, [this]() { Shot(TEXT("ui_generation.png")); }, Yes);
	Add(TEXT("controls return"), 0.6f, [this]() { Ui->Touch(); }, [this]() { return Ui->GetShown() > 0.9f; });
	Add(TEXT("stage opens from its timeline"), 0.4f, [this]() { Click(TEXT("timeline"), 0.6f); }, [D]() { return FMath::Abs(D->GetGenerationTime() - 18.3) < 1.0 && D->GetActiveScene()->Caption().StartsWith(TEXT("マテリアル")); });
	Add(TEXT("click: another shape"), 1.f, [this]() { Click(TEXT("gen2")); }, [D]() { return D->GetGenerationKind() == 2 && D->GetGenerationTime() < 2.5; });
	Add(TEXT("key 5 shows the motion"), 0.4f, [this]() { Tap(EKeys::Five); }, [D]() { return FMath::Abs(D->GetGenerationTime() - 20.3) < 1.0; });
	Add(TEXT("generation starts over"), 1.5f, [D]() { D->SeekGeneration(29.3); }, [D]() { return D->bGeneration && D->GetGenerationTime() < 3.0; });
	Add(TEXT("the show waited meanwhile"), 1.f, [this, D]() { T0 = D->Clock.GetTime(); Tap(EKeys::G); }, [this, D]() { return !D->bGeneration && D->Clock.GetTime() > T0 && D->Clock.GetTime() - T0 < 2.0; });
	Add(TEXT("interface hides again"), 4.5f, None, [this]() { return Ui->GetShown() < 0.02f; });
	// Flight keys leave the view clear on purpose. The overlay also polls the real cursor, which a test must not move.
	Add(TEXT("a command key brings it back"), 0.8f, [this]() { Tap(EKeys::T); }, [this]() { return Ui->GetShown() > 0.9f; });
	Add(TEXT("back to the director camera"), 0.6f, [this]() { Click(TEXT("director")); }, [D]() { return !D->bFreeCamera; });
	auto Mode = []() { return int32(GEngine->GetGameUserSettings()->GetFullscreenMode()); };
	Add(TEXT("click: full screen"), 1.5f, [this, Mode]() { Q0 = Mode(); Click(TEXT("fullscreen")); }, [this, Mode]() { return Mode() != Q0; });
	Add(TEXT("key F11 goes back"), 1.5f, [this]() { Tap(EKeys::F11); }, [this, Mode, D]() { Report += FString::Printf(TEXT("  loading took %.1f s"), D->GetWarmSeconds()) + LINE_TERMINATOR; return Mode() == Q0; });
	Add(TEXT("controls are up for the last click"), 0.6f, [this]() { Ui->Touch(); }, [this]() { return Ui->GetShown() > 0.9f; });
}

void FPMSelfTest::Tick(float DeltaSeconds)
{
	Left -= DeltaSeconds;
	if (Release.Num() && Left < Steps[FMath::Max(Index, 0)].Wait * 0.25f) { for (const FKey& K : Release) { Key(K, false); } Release.Reset(); }
	if (Left > 0.f) { return; }
	if (Steps.IsValidIndex(Index))
	{
		const bool bOk = Steps[Index].Check();
		Failed += !bOk;
		const FString Line = FString::Printf(TEXT("SELFTEST %s %s"), bOk ? TEXT("ok  ") : TEXT("FAIL"), *Steps[Index].Name);
		Report += Line + LINE_TERMINATOR;
		UE_LOG(LogMegademo, Display, TEXT("%s"), *Line);
	}
	if (++Index >= Steps.Num())
	{
		if (Index == Steps.Num())
		{
			Report += FString::Printf(TEXT("SELFTEST finished: %d of %d passed"), Steps.Num() - Failed, Steps.Num());
			FFileHelper::SaveStringToFile(Report, *ReportFile);
			Click(TEXT("quit"));   // the last button to test: the script notices if the app stays open
		}
		Left = 1000.f;
		return;
	}
	Steps[Index].Begin();
	Left = Steps[Index].Wait;
}
