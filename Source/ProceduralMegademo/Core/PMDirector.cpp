#include "Core/PMDirector.h"
#include "ProceduralMegademo.h"
#include "Audio/PMAudio.h"
#include "Components/AudioComponent.h"
#include "Camera/CameraComponent.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformMemory.h"
#include "Misc/FileHelper.h"
#include "DynamicRHI.h"
#include "RenderCore.h"
#include "RenderTimer.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "Components/PrimitiveComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/Material.h"
#include "RHIShaderPlatform.h"
#include "PipelineStateCache.h"
#include "Scenes/Generation.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

APMDirector::APMDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(RootComponent);
	Camera->bConstrainAspectRatio = false;
}

void APMDirector::BeginPlay()
{
	Super::BeginPlay();
	const TCHAR* Cmd = FCommandLine::Get();
	FString Name;
	if (FParse::Value(Cmd, TEXT("PMQuality="), Name))
	{
		static const TCHAR* Names[] = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Ultra") };
		for (int32 I = 0; I < 4; ++I) { if (Name == Names[I]) { Quality = EPMQuality(I); } }
	}
	SetQuality(Quality);
	Params = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Generated/Materials/MPC_Demo.MPC_Demo"));
	PreloadGenesis();
	for (const TCHAR* Asset : { TEXT("Space"), TEXT("Nebula"), TEXT("Stars"), TEXT("Planet"), TEXT("CloudShell"), TEXT("AirShell"), TEXT("Land"), TEXT("Sea"), TEXT("Broadleaf"), TEXT("Conifer"),
		TEXT("Whale"), TEXT("WhaleLite"), TEXT("WhaleParticles"), TEXT("Seabed"), TEXT("Motes"), TEXT("Shafts"), TEXT("Surface"), TEXT("Fish"), TEXT("Rock0"), TEXT("Rock1"), TEXT("Rock2"), TEXT("CoralStag"), TEXT("CoralFan"), TEXT("Sponge"), TEXT("Kelp"),
		TEXT("CitySky"), TEXT("Street"), TEXT("Block"), TEXT("Hero"), TEXT("Car"), TEXT("Sign"), TEXT("Lamp"), TEXT("Rain"), TEXT("Tower0"), TEXT("Tower1"), TEXT("Tower2"), TEXT("Tower3"), TEXT("Tower4"), TEXT("Tower5"), TEXT("Tower6"), TEXT("Tower7"), TEXT("Tower8"), TEXT("Tower9"), TEXT("Tower10"), TEXT("Tower11"),
		TEXT("Broken0"), TEXT("Broken1"), TEXT("Broken2"), TEXT("Broken3"), TEXT("Broken4"), TEXT("Broken5"), TEXT("Broken6"), TEXT("Broken7"), TEXT("Broken8"), TEXT("Broken9"), TEXT("Broken10"), TEXT("Broken11"), TEXT("Dust"), TEXT("Shards"), TEXT("Embers"),
		TEXT("BeyondSky"), TEXT("InnerSpace"), TEXT("Ship"), TEXT("Plumes"), TEXT("Gate"), TEXT("GateInner"), TEXT("Fighter"), TEXT("Trail"), TEXT("Disc"), TEXT("Sparks0"), TEXT("Sparks1"), TEXT("OneLight"),
		TEXT("ForgeFloor"), TEXT("GenCurves0"), TEXT("GenCurves1"), TEXT("GenCurves2"), TEXT("GenCurves3"), TEXT("GenWire0"), TEXT("GenWire1"), TEXT("GenWire2"), TEXT("GenWire3"), TEXT("GenPoints0"), TEXT("GenPoints1"), TEXT("GenPoints2"), TEXT("GenPoints3") })
	{
		Preloaded.Add(LoadObject<UObject>(nullptr, *FString::Printf(TEXT("/Game/Generated/Meshes/SM_%s.SM_%s"), Asset, Asset), nullptr, LOAD_NoWarn | LOAD_Quiet));
	}
	for (const TCHAR* Path : { TEXT("Meshes/DA_Collapse.DA_Collapse"), TEXT("Materials/M_CarFall.M_CarFall"), TEXT("Materials/M_SignFall.M_SignFall"), TEXT("Materials/M_Asteroid.M_Asteroid"), TEXT("Materials/M_Relic.M_Relic"), TEXT("Materials/M_LastSky.M_LastSky"), TEXT("Materials/M_Forge.M_Forge"), TEXT("Materials/M_ForgeWhale.M_ForgeWhale"), TEXT("Materials/M_ForgeSky.M_ForgeSky") }) { Preloaded.Add(LoadObject<UObject>(nullptr, *(FString(TEXT("/Game/Generated/")) + Path))); }
	double Start = FDemoClock::Chapters()[int32(EPMChapter::Life)].Start;   // the whale is the backdrop of the title card
	FParse::Value(Cmd, TEXT("PMStart="), Start);
	Clock.Seek(Start);

	FString List;
	if (FParse::Value(Cmd, TEXT("PMShots="), List, false))
	{
		FParse::Value(Cmd, TEXT("PMShotDir="), ShotDir, false);
		TArray<FString> Items;
		List.ParseIntoArray(Items, TEXT(","));
		for (const FString& Item : Items)
		{
			FString T, V;
			if (!Item.Split(TEXT(":"), &T, &V)) { T = Item; V = TEXT("cam"); }
			Shots.Add({ FCString::Atod(*T), V });
		}
		bShowHud = false;
		Clock.SetPaused(true);
	}
	else if (FParse::Value(Cmd, TEXT("PMBench="), List, false))
	{
		FParse::Value(Cmd, TEXT("PMReport="), BenchFile, false);
		for (const TCHAR C : List) { if (C >= '0' && C <= '3') { Bench.Add(EPMQuality(C - '0')); } }
		FParse::Value(Cmd, TEXT("PMBenchChapter="), BenchChapter);
		BenchChapter = FMath::Clamp(BenchChapter, 0, int32(EPMChapter::Count) + 1);
		if (BenchChapter > int32(EPMChapter::Count)) { BenchPlay = FDemoClock::Duration; }   // the whole show at its real speed
		bGeneration = BenchChapter == int32(EPMChapter::Count);
		bShowHud = false;
	}
	else if (GetWorld()->GetAudioDeviceRaw())
	{
		Audio = MakeShared<FPMAudio, ESPMode::ThreadSafe>();
		Audio->RenderInBackground();
		Speaker = Audio->Attach(this);
	}
	if (!Shots.Num() && !FParse::Param(Cmd, TEXT("PMNoWarm")))
	{
		// Moments that between them show every material; negative numbers are the subjects of Generation mode.
		Warm = { 3.0, 9.0, 17.0, 21.0, 26.0, 29.5, 34.0, 44.0, 49.7, 52.0, 74.0, 81.5, 88.0, 104.0, 111.0, 118.0, 134.0, 141.0, 152.0, 158.0, 167.0, 171.5, 174.0, 178.5, -1.0, -2.0, -3.0, -4.0 };
		WarmReturn = Clock.GetTime();
	}
}

void APMDirector::TickWarm()
{
	const double At = Warm[WarmIndex];
	if (WarmFrame == 0) { bGeneration = At < 0.0; if (bGeneration) { SetGenerationKind(int32(-At) - 1); } else { Clock.Seek(At); } }
	if (bGeneration) { SeekGeneration(FMath::Fmod(WarmFrame * 1.7, 30.0)); }   // the stages use different materials
	if (++WarmFrame < (bGeneration ? 18 : 5) || (PipelineStateCache::NumActivePrecacheRequests() > 0 && WarmFrame < 600)) { return; }
	WarmFrame = 0;
	if (++WarmIndex >= Warm.Num())
	{
		bGeneration = Bench.Num() && BenchChapter == int32(EPMChapter::Count);
		SetGenerationKind(0); GenTime = 0.0; Clock.Seek(WarmReturn);
	}
}

void APMDirector::SetGeneration(bool bOn)
{
	if (bOn == bGeneration) { return; }
	bGeneration = bOn; bFreeCamera = false; GenTime = 0.0;
	Clock.SetPaused(false); Clock.Seek(Clock.GetTime());
}
void APMDirector::SetGenerationKind(int32 Kind)
{
	Kind = (Kind + FPMGeneration::Kinds) % FPMGeneration::Kinds;
	if (Kind == GenKind) { return; }
	GenKind = Kind; SeekGeneration(0.0);
	if (bGeneration) { ActiveChapter = EPMChapter::Count; }
}
void APMDirector::SeekGeneration(double T)
{
	GenTime = FMath::Clamp(T, 0.0, FPMGeneration::Length - 0.01);
	Clock.Seek(Clock.GetTime());   // tells the materials that this is a cut
}

void APMDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Speaker) { Speaker->Stop(); }
	Audio.Reset();
	if (Active) { Active->Release(*this); Active.Reset(); }
	DestroySceneComponents();
	Super::EndPlay(Reason);
}

void APMDirector::SetQuality(EPMQuality InQuality)
{
	Quality = InQuality;
	const int32 Level = int32(Quality);
	for (const TCHAR* Group : { TEXT("sg.ShadowQuality"), TEXT("sg.GlobalIlluminationQuality"), TEXT("sg.ReflectionQuality"), TEXT("sg.PostProcessQuality"), TEXT("sg.EffectsQuality"), TEXT("sg.TextureQuality") })
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Group)) { Var->Set(Level, ECVF_SetByGameSetting); }
	}
	auto Set = [](const TCHAR* Name, float V) { if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name)) { Var->Set(V, ECVF_SetByGameSetting); } };
	// Epic anti-aliasing keeps a 4K history at 1080p, which alone costs a third of the frame: only Ultra pays for it.
	Set(TEXT("sg.AntiAliasingQuality"), float(FMath::Max(Level, 1)));
	static const float Scale[] = { 50.f, 60.f, 70.f, 100.f };
	Set(TEXT("r.ScreenPercentage"), Scale[Level]);
	// Interactive runs trade a little resolution to hold 60 FPS. Captures and benchmarks stay at a fixed resolution.
	const TCHAR* Cmd = FCommandLine::Get();
	const bool bFixed = (FCString::Stristr(Cmd, TEXT("-PMShots=")) || FCString::Stristr(Cmd, TEXT("-PMBench="))) && !FParse::Param(Cmd, TEXT("PMDynRes"));
	Set(TEXT("r.DynamicRes.FrameTimeBudget"), 16.0f);
	Set(TEXT("r.DynamicRes.MinScreenPercentage"), 45.f);
	Set(TEXT("r.DynamicRes.MaxScreenPercentage"), Scale[Level]);
	Set(TEXT("r.DynamicRes.OperationMode"), bFixed || Quality == EPMQuality::Ultra ? 0.f : 2.f);
	ActiveChapter = EPMChapter::Count;   // rebuild with the new particle and mesh budgets
}

void APMDirector::DestroySceneComponents()
{
	for (USceneComponent* C : SceneComponents) { if (IsValid(C)) { C->DestroyComponent(); } }
	SceneComponents.Reset();
}

void APMDirector::ActivateChapter(EPMChapter Chapter)
{
	if (Chapter == ActiveChapter) { return; }
	if (Active) { Active->Release(*this); Active.Reset(); }
	DestroySceneComponents();
	ActiveChapter = Chapter;
	switch (Chapter)
	{
	case EPMChapter::Origin: Active = MakeOriginScene(); break;
	case EPMChapter::Genesis: Active = MakeGenesisScene(); break;
	case EPMChapter::Life: Active = MakeLifeScene(); break;
	case EPMChapter::Civilization: Active = MakeCivilizationScene(); break;
	case EPMChapter::Collapse: Active = MakeCollapseScene(); break;
	case EPMChapter::Beyond: Active = MakeBeyondScene(); break;
	case EPMChapter::Return: Active = MakeReturnScene(); break;
	case Workshop: Active = MakeGenerationScene(GenKind); break;
	default: break;
	}
	if (Active)
	{
		const double Begin = FPlatformTime::Seconds();
		Active->Build(*this);
		UE_LOG(LogMegademo, Display, TEXT("Chapter %s built in %.1f ms"), Chapter == Workshop ? TEXT("Generation") : FDemoClock::Chapters()[int32(Chapter)].Name, (FPlatformTime::Seconds() - Begin) * 1000.0);
	}
}

void APMDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (IsWarming()) { WarmSeconds += DeltaSeconds; TickWarm(); }
	else if (Bench.Num()) { TickBench(DeltaSeconds); }
	if (IsWarming()) {}
	else if (Shots.Num()) { TickShots(); }
	else if (bGeneration)
	{
		if (!Clock.IsPaused()) { GenTime += DeltaSeconds * Clock.GetRate(); }
		if (GenTime >= FPMGeneration::Length) { SeekGeneration(FMath::Fmod(GenTime, FPMGeneration::Length)); }
	}
	else
	{
		Clock.Tick(DeltaSeconds);
		// Past the last finished chapter the show starts over instead of ending on an empty screen.
		if (!IsAvailable(Clock.GetChapter()) || Clock.IsFinished())
		{
			int32 Next = Clock.IsFinished() ? 0 : int32(Clock.GetChapter());
			for (int32 I = 0; I < int32(EPMChapter::Count) && !IsAvailable(EPMChapter(Next)); ++I) { Next = (Next + 1) % int32(EPMChapter::Count); }
			Clock.SeekChapter(EPMChapter(Next));
		}
	}
	if (Audio) { 
		// The workshop borrows the thirty seconds of music that belong to the whale.
		const double At = bGeneration ? FDemoClock::Chapters()[int32(EPMChapter::Life)].Start + GenTime : Clock.GetTime();
		Audio->Sync(At, Clock.GetRate(), !Clock.IsPaused() && !IsWarming());
	 }
	ActivateChapter(bGeneration ? Workshop : Clock.GetChapter());
	if (Active) { Active->Update(*this, Local(), Clock.GetTime()); }
	UpdateCamera();
	if (Active && bFreeCamera && SeatedChapter != ActiveChapter)
	{
		// A visitor in free flight arrives at the new chapter where its own camera begins.
		const FPMCameraPose Pose = Active->Camera(Local());
		FlyGoal = (Pose.Target - Pose.Position).Rotation(); FlyGoal.Pitch = FRotator::NormalizeAxis(FlyGoal.Pitch); FlyVelocity = FVector::ZeroVector;
		Camera->SetWorldLocationAndRotation(Pose.Position, FlyGoal);
	}
	if (Active)
	{
		const FVector Now = Active->Frame(Local());
		if (bFreeCamera && SeatedChapter == ActiveChapter && Now != LastFrame) { Camera->SetWorldLocation(Active->ClampFree(Camera->GetComponentLocation() + Now - LastFrame)); }
		LastFrame = Now;
	}
	SeatedChapter = ActiveChapter;
}

void APMDirector::UpdateCamera()
{
	if (!Active) { return; }
	const double Local = this->Local();
	FPostProcessSettings Settings;
	Active->Grade(Settings, Local);
	if (bFreeCamera)
	{
		Settings.bOverride_MotionBlurAmount = true;
		Settings.MotionBlurAmount = 0.f;
		Settings.bOverride_DepthOfFieldFstop = true;
		Settings.DepthOfFieldFstop = 32.f;
	}
	else
	{
		FPMCameraPose Pose = Active->Camera(Local);
		if (!bGeneration && Shots.IsValidIndex(ShotIndex) && Shots[ShotIndex].View != TEXT("cam") && !Active->View(Shots[ShotIndex].View, Local, Pose))
		{
			UE_LOG(LogMegademo, Error, TEXT("Unknown view '%s'"), *Shots[ShotIndex].View);
		}
		FRotator R = (Pose.Target - Pose.Position).Rotation();
		R.Roll = Pose.Roll;
		Camera->SetWorldLocationAndRotation(Pose.Position, R);
		Camera->SetFieldOfView(Pose.Fov);
		if (Quality >= EPMQuality::High)
		{
			Settings.bOverride_DepthOfFieldFocalDistance = Settings.bOverride_DepthOfFieldFstop = Settings.bOverride_DepthOfFieldSensorWidth = true;
			Settings.DepthOfFieldFocalDistance = float((Pose.Target - Pose.Position).Size()) * 0.95f;
			Settings.DepthOfFieldFstop = 5.6f;
			Settings.DepthOfFieldSensorWidth = 60.f;
		}
	}
	Camera->PostProcessSettings = Settings;
}

FVector APMDirector::GetCameraLocation() const { return Camera->GetComponentLocation(); }
FRotator APMDirector::GetCameraRotation() const { return Camera->GetComponentRotation(); }

void APMDirector::EnterFreeCamera()
{
	if (bFreeCamera) { return; }
	bFreeCamera = true;
	FlyVelocity = FVector::ZeroVector;
	FlyGoal = Camera->GetComponentRotation();
	FlyGoal.Pitch = FRotator::NormalizeAxis(FlyGoal.Pitch);
	FlyGoal.Roll = 0.0;
	Camera->SetFieldOfView(70.f);
}

void APMDirector::MoveFreeCamera(const FVector& Move, const FVector2D& Look, float DeltaSeconds, bool bFast)
{
	if (!bFreeCamera)
	{
		if (Move.IsNearlyZero() && Look.IsNearlyZero()) { return; }
		EnterFreeCamera();
	}
	FlyGoal.Yaw += Look.X;
	FlyGoal.Pitch = FMath::Clamp(FlyGoal.Pitch + Look.Y, -88.0, 88.0);
	// Eased turning and momentum: it should feel like drifting in water, but still stop promptly.
	const FRotator R = FMath::RInterpTo(Camera->GetComponentRotation(), FlyGoal, DeltaSeconds, 16.f);
	const FVector Wish = (FlyGoal.RotateVector(FVector(Move.X, Move.Y, 0)) + FVector(0, 0, Move.Z)).GetClampedToMaxSize(1.0) * GetFlySpeed() * (bFast ? 4.0 : 1.0);
	FlyVelocity = FMath::VInterpTo(FlyVelocity, Wish, DeltaSeconds, 6.f);
	FVector P = Camera->GetComponentLocation() + FlyVelocity * DeltaSeconds;
	if (Active) { P = Active->ClampFree(P); }
	Camera->SetWorldLocationAndRotation(P, R);
}

void APMDirector::TickShots()
{
	// The clock stays frozen on each shot so that temporal AA and Lumen converge before the capture.
	constexpr int32 WarmFrames = 120;
	if (ShotIndex >= Shots.Num())
	{
		if (++ShotFrame > 10) { FPlatformMisc::RequestExit(false); }
		return;
	}
	const FShot& Shot = Shots[ShotIndex];
	if (ShotFrame == 0)
	{
		bGeneration = Shot.View.StartsWith(TEXT("gen"));
		if (bGeneration) { SetGenerationKind(FCString::Atoi(*Shot.View.Mid(3))); SeekGeneration(Shot.Time); } else { Clock.Seek(Shot.Time); }
	}
#if WITH_EDITOR
	// Uncooked runs compile materials on demand and show a grey checker meanwhile: never photograph that.
	if (ShotFrame == 8 || ShotFrame == WarmFrames - 60)
	{
		if (GShaderCompilingManager && GShaderCompilingManager->IsCompiling()) { GShaderCompilingManager->FinishAllCompilation(); }
		for (USceneComponent* C : SceneComponents)
		{
			UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(C);
			UMaterialInterface* Mat = Prim ? Prim->GetMaterial(0) : nullptr;
			if (Mat && ShotFrame > 8 && Mat->GetMaterial()->IsCompilingOrHadCompileError(GMaxRHIShaderPlatform))
			{
				UE_LOG(LogMegademo, Error, TEXT("Material %s did not compile"), *Mat->GetName());
			}
		}
	}
#endif
	if (ShotFrame == WarmFrames)
	{
		FScreenshotRequest::RequestScreenshot(ShotDir / FString::Printf(TEXT("t%06.2f_%s.png"), Shot.Time, *Shot.View), false, false);
	}
	if (++ShotFrame > WarmFrames + 5) { ++ShotIndex; ShotFrame = 0; }
}

void APMDirector::TickBench(float DeltaSeconds)
{
	constexpr double WarmUp = 4.0;
	const FPMChapterInfo Info = bGeneration ? FPMChapterInfo{ EPMChapter::Count, TEXT("Generation"), 0.0, FPMGeneration::Length } : BenchChapter > int32(EPMChapter::Count) ? FPMChapterInfo{ EPMChapter::Count, TEXT("Show"), 0.0, FDemoClock::Duration } : FDemoClock::Chapters()[BenchChapter];
	const double Start = Info.Start, Length = Info.End - Info.Start - 0.5;
	BenchReal += DeltaSeconds;
	if (BenchIndex >= 0 && BenchReal > WarmUp)
	{
		BenchFrames.Add(DeltaSeconds * 1000.f);
		if (DeltaSeconds > 0.05f) { BenchHitches += FString::Printf(TEXT("# hitch %.0f ms at %.2f s, frame %d, game %.0f render %.0f gpu %.0f"), DeltaSeconds * 1000.f, bGeneration ? GenTime : Clock.GetTime(), BenchFrames.Num(), FPlatformTime::ToMilliseconds(GGameThreadTime), FPlatformTime::ToMilliseconds(GRenderThreadTime), FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles())) + LINE_TERMINATOR; }
		BenchGpu += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
		BenchGame += FPlatformTime::ToMilliseconds(GGameThreadTime);
		BenchRender += FPlatformTime::ToMilliseconds(GRenderThreadTime);
#if !UE_BUILD_SHIPPING
		if (!bProfiled && FParse::Param(FCommandLine::Get(), TEXT("PMProfile")) && BenchReal > WarmUp + BenchPlay * 0.4)
		{
			bProfiled = true;
			GEngine->Exec(GetWorld(), TEXT("r.ProfileGPU.ShowUI 0"));
			GEngine->Exec(GetWorld(), TEXT("ProfileGPU"));
		}
#endif
	}
	if (BenchIndex < 0 || BenchReal > WarmUp + BenchPlay)
	{
		if (BenchFrames.Num())
		{
			BenchFrames.Sort();
			const int32 N = BenchFrames.Num(), Worst = FMath::Max(1, N / 100);
			double Sum = 0.0, Slow = 0.0;
			for (float F : BenchFrames) { Sum += F; }
			for (int32 I = N - Worst; I < N; ++I) { Slow += BenchFrames[I]; }
			static const TCHAR* Names[] = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Ultra") };
			BenchReport += FString::Printf(TEXT("%s,%d,%.1f,%.1f,%.2f,%.2f,%.2f,%.0f"), Names[int32(Quality)], N, 1000.0 * N / Sum, 1000.0 * Worst / Slow,
				BenchGpu / N, BenchGame / N, BenchRender / N, FPlatformMemory::GetStats().UsedPhysical / 1048576.0) + LINE_TERMINATOR + BenchHitches;
			BenchHitches.Reset();
		}
		else { BenchReport = FString(TEXT("quality,frames,avg_fps,low1_fps,gpu_ms,game_ms,render_ms,memory_mb")) + LINE_TERMINATOR; }
		if (++BenchIndex >= Bench.Num())
		{
			FFileHelper::SaveStringToFile(BenchReport, *BenchFile);
			UE_LOG(LogMegademo, Display, TEXT("Benchmark finished"));
			Bench.Reset();
			FPlatformMisc::RequestExit(false);
			return;
		}
		SetQuality(Bench[BenchIndex]);
		BenchFrames.Reset();
		BenchGpu = BenchGame = BenchRender = BenchReal = 0.0;
	}
	// The whole chapter is covered in the measured time; warm-up holds the first frame.
	Clock.SetRate(Length / BenchPlay);
	if (BenchReal < WarmUp) { if (bGeneration) { SeekGeneration(0.0); } else { Clock.Seek(Start); } }
}

void APMDirector::SetMaterialState(float Time, const FVector& Subject, float Dissolve)
{
	if (!Params) { return; }
	if (LastSeek != Clock.GetSeekSerial())   // a jump is a cut, not motion
	{
		LastSeek = Clock.GetSeekSerial();
		LastTime = Time; LastSubject = Subject; LastDissolve = Dissolve;
	}
	auto Scalar = [this](const TCHAR* Name, float V) { UKismetMaterialLibrary::SetScalarParameterValue(this, Params, Name, V); };
	auto Vector = [this](const TCHAR* Name, const FVector& V) { UKismetMaterialLibrary::SetVectorParameterValue(this, Params, Name, FLinearColor(V.X, V.Y, V.Z, 0)); };
	Scalar(TEXT("Time"), Time); Scalar(TEXT("PrevTime"), LastTime);
	Scalar(TEXT("Dissolve"), Dissolve); Scalar(TEXT("PrevDissolve"), LastDissolve);
	Vector(TEXT("Whale"), Subject); Vector(TEXT("PrevWhale"), LastSubject);
	LastTime = Time; LastSubject = Subject; LastDissolve = Dissolve;
}

void APMDirector::SetParam(const TCHAR* Name, float Value) { if (Params) { UKismetMaterialLibrary::SetScalarParameterValue(this, Params, Name, Value); } }

void APMDirector::ToggleFullscreen()
{
	UGameUserSettings* S = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (!S) { return; }
	const bool bWindowed = S->GetFullscreenMode() == EWindowMode::Windowed;
	S->SetFullscreenMode(bWindowed ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed);
	S->SetScreenResolution(bWindowed ? S->GetDesktopResolution() : FIntPoint(1600, 900));
	S->ApplyResolutionSettings(false);
}
