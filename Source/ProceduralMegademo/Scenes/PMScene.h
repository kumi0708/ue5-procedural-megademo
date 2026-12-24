#pragma once
#include "CoreMinimal.h"
#include "Engine/Scene.h"

class APMDirector;

struct FPMCameraPose
{
	FVector Position = FVector::ZeroVector;
	FVector Target = FVector::ForwardVector;
	float Fov = 60.f;
	float Roll = 0.f;
};

/** One chapter. Everything shown must be a function of the local time passed in, so that seeking just works. */
class FPMScene
{
public:
	virtual ~FPMScene() = default;
	virtual void Build(APMDirector& Director) = 0;
	virtual void Update(APMDirector& Director, double LocalTime, double DemoTime) = 0;
	virtual void Release(APMDirector& Director) = 0;
	virtual FPMCameraPose Camera(double LocalTime) const = 0;
	/** Named inspection views for screenshots. Returns false for an unknown name. */
	virtual bool View(const FString& Name, double LocalTime, FPMCameraPose& Out) const { return false; }
	virtual void Grade(FPostProcessSettings& Settings, double LocalTime) const {}
	/** Keeps the free camera inside the finished part of the world. */
	virtual FVector ClampFree(const FVector& P) const { FVector Q = P.GetClampedToMaxSize2D(9000.0); Q.Z = FMath::Clamp(Q.Z, -900.0, 2200.0); return Q; }
	/** Where the moving subject is: a free camera travels along with it. */
	virtual FVector Frame(double LocalTime) const { return FVector::ZeroVector; }
	/** Chapters built to a larger scale are flown through faster. */
	virtual float FlyScale() const { return 1.f; }
	virtual FString Stats() const { return FString(); }
	/** Title and explanation of what is on screen, one line each. */
	virtual FString Caption() const { return FString(); }
};

TSharedPtr<FPMScene> MakeOriginScene();
TSharedPtr<FPMScene> MakeGenesisScene();
TSharedPtr<FPMScene> MakeLifeScene();
TSharedPtr<FPMScene> MakeCivilizationScene();
TSharedPtr<FPMScene> MakeCollapseScene();
TSharedPtr<FPMScene> MakeBeyondScene();
TSharedPtr<FPMScene> MakeReturnScene();
/** The workshop of Generation mode: 0 whale, 1 tower, 2 ship, 3 gate. */
TSharedPtr<FPMScene> MakeGenerationScene(int32 Kind);
/** Starts the slow part of the Genesis chapter in the background. */
void PreloadGenesis();
