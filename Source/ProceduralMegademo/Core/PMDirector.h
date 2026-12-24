#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/DemoClock.h"
#include "Scenes/PMScene.h"
#include "PMDirector.generated.h"

class UCameraComponent;
class FPMAudio;

enum class EPMQuality : uint8 { Low, Medium, High, Ultra };

/** Owns the clock, the chapter scenes and the camera; also drives the unattended screenshot mode. */
UCLASS()
class PROCEDURALMEGADEMO_API APMDirector : public AActor
{
	GENERATED_BODY()
public:
	APMDirector();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	FDemoClock Clock;
	bool bFreeCamera = false;
	/** Generation mode runs on its own 30 second clock while the show waits. */
	bool bGeneration = false;
	bool bShowHud = true;
	bool bTechnical = false;
	TSharedPtr<FPMAudio, ESPMode::ThreadSafe> Audio;

	EPMQuality GetQuality() const { return Quality; }
	void SetQuality(EPMQuality InQuality);
	/** Move is in camera space, Look in degrees. Any input while in cinematic mode starts free flight from the current shot. */
	void MoveFreeCamera(const FVector& Move, const FVector2D& Look, float DeltaSeconds, bool bFast);
	void EnterFreeCamera();
	static void ToggleFullscreen();
	void ReturnToDirector() { bFreeCamera = false; }
	void ScaleFlySpeed(float Factor) { FlySpeed = FMath::Clamp(FlySpeed * Factor, 80.f, 6000.f); }
	float GetFlySpeed() const { return FlySpeed * (Active ? Active->FlyScale() : 1.f); }
	FVector GetCameraLocation() const;
	FRotator GetCameraRotation() const;
	const FPMScene* GetActiveScene() const { return Active.Get(); }

	/** Creates a component owned by this actor and registered for the current chapter. */
	template <typename T> T* Spawn(const TCHAR* Name)
	{
		T* C = NewObject<T>(this, MakeUniqueObjectName(this, T::StaticClass(), Name));
		C->SetMobility(EComponentMobility::Movable);
		C->SetupAttachment(GetRootComponent());
		SceneComponents.Add(C);
		return C;
	}
	void DestroySceneComponents();
	/** Publishes shader time and subject position, together with last frame's values for motion vectors. */
	void SetMaterialState(float Time, const FVector& Subject, float Dissolve);
	void SetParam(const TCHAR* Name, float Value);
	void SetGeneration(bool bOn);
	void SetGenerationKind(int32 Kind);
	void SeekGeneration(double T);
	int32 GetGenerationKind() const { return GenKind; }
	double GetGenerationTime() const { return GenTime; }
	/** While true, every chapter is drawn once behind the loading card, so that no shader is compiled during the show. */
	bool IsWarming() const { return WarmIndex < Warm.Num(); }
	float GetWarmth() const { return Warm.Num() ? float(WarmIndex) / Warm.Num() : 1.f; }
	double GetWarmSeconds() const { return WarmSeconds; }
	static bool IsAvailable(EPMChapter Chapter) { return Chapter < EPMChapter::Count; }

private:
	struct FShot { double Time = 0; FString View; };
	static constexpr EPMChapter Workshop = EPMChapter(int32(EPMChapter::Count) + 1);
	double Local() const { return bGeneration ? GenTime : Clock.GetTime() - FDemoClock::Chapters()[int32(ActiveChapter)].Start; }
	void TickWarm();
	void ActivateChapter(EPMChapter Chapter);
	void UpdateCamera();
	void TickShots();
	void TickBench(float DeltaSeconds);

	UPROPERTY() TObjectPtr<UCameraComponent> Camera;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> SceneComponents;
	UPROPERTY() TObjectPtr<class UMaterialParameterCollection> Params;
	UPROPERTY() TObjectPtr<class UAudioComponent> Speaker;
	FVector FlyVelocity = FVector::ZeroVector, LastFrame = FVector::ZeroVector;
	FRotator FlyGoal = FRotator::ZeroRotator;
	float FlySpeed = 700.f;
	float LastTime = 0.f, LastDissolve = 0.f;
	FVector LastSubject = FVector::ZeroVector;
	uint32 LastSeek = MAX_uint32;
	TSharedPtr<FPMScene> Active;
	EPMChapter ActiveChapter = EPMChapter::Count, SeatedChapter = EPMChapter::Count;
	/** Every generated mesh stays loaded, so changing chapter never waits for the disk. */
	UPROPERTY() TArray<TObjectPtr<UObject>> Preloaded;
	EPMQuality Quality = EPMQuality::High;

	double GenTime = 0.0, WarmReturn = 0.0, WarmSeconds = 0.0;
	int32 GenKind = 0, WarmIndex = 0, WarmFrame = 0;
	TArray<double> Warm;

	TArray<FShot> Shots;
	FString ShotDir;

	/** -PMBench: plays the chapter at several qualities and writes one CSV line for each. */
	TArray<EPMQuality> Bench;
	FString BenchFile, BenchReport, BenchHitches;
	TArray<float> BenchFrames;
	double BenchGpu = 0.0, BenchGame = 0.0, BenchRender = 0.0, BenchReal = 0.0, BenchPlay = 12.0;
	int32 BenchIndex = -1, BenchChapter = 2;
	bool bProfiled = false;
	int32 ShotIndex = 0;
	int32 ShotFrame = 0;
};
