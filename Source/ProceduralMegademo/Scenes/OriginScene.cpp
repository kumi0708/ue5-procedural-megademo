#include "Scenes/PMScene.h"
#include "Scenes/SceneKit.h"

/** One light bursts, the sparks wind up into a galaxy, and the camera falls into one of its stars. */
class FOriginScene final : public FPMScene
{
	int32 Stars = 0, March = 0;
	static constexpr double PI2 = 6.283185307;

public:
	/** Kept in the shader as well: the star the camera ends in. */
	static FVector Sun() { return FVector(1530, 900, 24); }

	virtual void Build(APMDirector& D) override
	{
		PMPlace(D, TEXT("SM_Space"), false)->SetWorldScale3D(FVector(4000));
		auto* Gas = PMPlace(D, TEXT("SM_Nebula"), false);
		Gas->SetWorldScale3D(FVector(300));
		Gas->SetTranslucentSortPriority(1);
		static const int32 Steps[] = { 14, 20, 28, 44 };
		March = Steps[int32(D.GetQuality())];
		Gas->SetCustomPrimitiveDataFloat(0, float(March));
		static const int32 Layers[] = { 1, 2, 3, 5 };
		for (int32 I = 0; I < Layers[int32(D.GetQuality())]; ++I)
		{
			auto* S = PMPlace(D, TEXT("SM_Stars"), false);
			S->SetCustomPrimitiveDataFloat(0, I * 7.31f);
			S->SetTranslucentSortPriority(2);
			Stars += 60000;
		}
	}
	virtual void Update(APMDirector& D, double T, double) override
	{
		D.SetMaterialState(float(T), Sun(), float(FMath::SmoothStep(13.5, 19.0, T)));
		D.SetParam(TEXT("Sky"), float(0.9 * FMath::SmoothStep(4.0, 11.0, T)));
		D.SetParam(TEXT("SunDisc"), 0.f);
	}
	virtual void Release(APMDirector&) override {}

	virtual FPMCameraPose Camera(double T) const override
	{
		// Hold on the spark, get swept back by the burst, rise over the disc, then dive.
		const double Back = FMath::SmoothStep(1.4, 8.0, T), Up = FMath::SmoothStep(5.0, 13.0, T), Dive = FMath::Pow(FMath::Clamp((T - 13.2) / 6.8, 0.0, 1.0), 2.2);
		const double A = -0.7 + 0.085 * T, El = FMath::Lerp(0.10, 0.62, Up), R = FMath::Lerp(720.0 - 60.0 * T, 4700.0, Back) - 700.0 * FMath::SmoothStep(8.0, 14.0, T);
		const FVector Orbit = FVector(FMath::Cos(A) * FMath::Cos(El), FMath::Sin(A) * FMath::Cos(El), FMath::Sin(El)) * R;
		const FVector To = (Orbit - Sun()).GetSafeNormal();
		FPMCameraPose C;
		C.Position = FMath::Lerp(Orbit, Sun() + To * 26.0, Dive);
		C.Target = FMath::Lerp(FVector::ZeroVector, Sun() - To * 100.0, FMath::SmoothStep(12.6, 16.0, T));
		C.Fov = float(FMath::Lerp(52.0, 74.0, Dive));
		C.Roll = float(-12.0 * Up * (1.0 - Dive));
		return C;
	}
	virtual bool View(const FString& Name, double, FPMCameraPose& Out) const override
	{
		if (Name == TEXT("top")) { Out = { FVector(1, 0, 6200), FVector::ZeroVector, 60.f, 0.f }; return true; }
		if (Name == TEXT("edge")) { Out = { FVector(5200, 0, 260), FVector::ZeroVector, 60.f, 0.f }; return true; }
		return false;
	}
	virtual FVector ClampFree(const FVector& P) const override { return P.GetClampedToMaxSize(12000.0); }

	virtual void Grade(FPostProcessSettings& S, double T) const override
	{
		PMManualExposure(S, 0.5f);
		S.bOverride_BloomIntensity = true; S.BloomIntensity = 1.1f;
		S.bOverride_VignetteIntensity = true; S.VignetteIntensity = 0.55f;
		S.bOverride_FilmGrainIntensity = true; S.FilmGrainIntensity = 0.15f;
		S.bOverride_SceneFringeIntensity = true; S.SceneFringeIntensity = 0.4f;
		PMFlash(S, FLinearColor(1.f, 0.90f, 0.74f), FMath::Pow(FMath::Clamp((T - 18.6) / 1.4, 0.0, 1.0), 2.0));
	}
	virtual FString Stats() const override { return FString::Printf(TEXT("星 %s / 星雲 レイマーチング %d 歩"), *FString::FormatAsNumber(Stars), March); }
};

TSharedPtr<FPMScene> MakeOriginScene() { return MakeShared<FOriginScene>(); }
