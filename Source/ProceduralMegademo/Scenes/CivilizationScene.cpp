#include "Scenes/CityStage.h"

/** A rainy night city: its lights spread out, the camera drops into the avenue and rises again past a hologram of the whale. */
class FCivilizationScene final : public FCityStage
{
	UStaticMeshComponent* Whale = nullptr;
	float Lit = -1.f;

public:
	virtual void Build(APMDirector& D) override
	{
		BuildCity(D, false);
		Whale = PMPlace(D, TEXT("SM_WhaleLite"), false);
		Whale->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Materials/M_Hologram.M_Hologram")));
		Whale->SetWorldScale3D(FVector(8.5));
	}

	virtual void Update(APMDirector& D, double T, double) override
	{
		// It crosses the avenue in front of the falling camera, seen from a three-quarter angle.
		const double Heading = 235.0 + 4.0 * FMath::Sin(T * 0.25), Along = (T - 8.0) * 900.0;
		const FVector P = FVector(-25000.0, 0.0, 15000.0 + 500.0 * FMath::Sin(T * 0.3)) + FRotator(0, 235, 0).Vector() * Along;
		Whale->SetWorldLocationAndRotation(P, FRotator(3.0 * FMath::Cos(T * 0.3), Heading, 7.0 * FMath::Sin(T * 0.25)));
		const float Now = float(FMath::SmoothStep(1.0, 3.5, T));
		if (Now != Lit) { Lit = Now; for (int32 I = 0; I < Lights.Num(); ++I) { Lights[I]->SetIntensity(Power[I] * Now); } }
		D.SetMaterialState(float(T), P, 0.f);
	}
	virtual void Release(APMDirector&) override { Whale = nullptr; Forget(); }

	virtual FPMCameraPose Camera(double T) const override { return FPMCity::Camera(T); }
	virtual bool View(const FString& Name, double, FPMCameraPose& Out) const override
	{
		if (Name == TEXT("street")) { Out = { FVector(-20000, -1480, 175), FVector(-17000, -900, 420), 74.f, 0.f }; return true; }
		if (Name == TEXT("facade")) { Out = { FVector(-24000, 600, 2600), FVector(-20500, -2400, 2900), 60.f, 0.f }; return true; }
		if (Name == TEXT("skyline")) { Out = { FVector(-70000, -52000, 26000), FVector(0, 0, 7000), 60.f, 0.f }; return true; }
		if (Name == TEXT("road")) { Out = { FVector(-20000, 0, 160), FVector(-19000, -250, 20), 70.f, 0.f }; return true; }
		return false;
	}
	virtual FVector ClampFree(const FVector& P) const override
	{
		return FPMCity::PushOut(FVector(FMath::Clamp(P.X, -110000.0, 110000.0), FMath::Clamp(P.Y, -90000.0, 90000.0), FMath::Clamp(P.Z, 120.0, 90000.0)));
	}
	virtual float FlyScale() const override { return 2.5f; }

	virtual void Grade(FPostProcessSettings& S, double T) const override
	{
		PMManualExposure(S, 0.9f);
		S.bOverride_BloomIntensity = true; S.BloomIntensity = 0.95f;
		S.bOverride_VignetteIntensity = true; S.VignetteIntensity = 0.5f;
		S.bOverride_FilmGrainIntensity = true; S.FilmGrainIntensity = 0.16f;
		S.bOverride_SceneFringeIntensity = true; S.SceneFringeIntensity = 0.45f;
		S.bOverride_MotionBlurAmount = true; S.MotionBlurAmount = 0.22f;
		S.bOverride_ColorContrast = true; S.ColorContrast = FVector4(1.08, 1.08, 1.08, 1.0);
		PMFlash(S, FLinearColor(0.f, 0.05f, 0.10f), FMath::Exp(-T * 2.2));
	}
	virtual FString Stats() const override { return FString::Printf(TEXT("ビル %s / 車両 %s / 看板 %d / 雨 24,000"), *FString::FormatAsNumber(Buildings), *FString::FormatAsNumber(Cars), Neon); }
};

TSharedPtr<FPMScene> MakeCivilizationScene() { return MakeShared<FCivilizationScene>(); }
