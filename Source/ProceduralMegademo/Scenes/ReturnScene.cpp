#include "Scenes/Return.h"
#include "Scenes/SceneKit.h"

/** Every chapter comes back as a small shape around one light, dissolves, and falls in. What remains is the first light of the show. */
class FReturnScene final : public FPMScene
{
	TArray<TPair<UStaticMeshComponent*, int32>> Relics; UStaticMeshComponent* Sky = nullptr; int32 Sparks = 0;

public:
	virtual void Build(APMDirector& D) override
	{
		const int32 Q = int32(D.GetQuality());
		auto Paint = [](UStaticMeshComponent* C, const TCHAR* Name) { C->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Generated/Materials/%s.%s"), Name, Name))); };
		Sky = PMPlace(D, TEXT("SM_BeyondSky"), false); Sky->SetWorldScale3D(FVector(4000)); Paint(Sky, TEXT("M_LastSky"));
		const auto Parts = FPMReturn::Parts();
		for (int32 I = 0; I < Parts.Num(); ++I)
		{
			auto* C = PMPlace(D, Parts[I].Mesh, false); Paint(C, TEXT("M_Relic"));
			C->SetCustomPrimitiveDataFloat(0, float(Parts[I].Kind)); C->SetCustomPrimitiveDataFloat(1, Parts[I].Size);
			C->SetCustomPrimitiveDataFloat(2, Parts[I].Offset.X); C->SetCustomPrimitiveDataFloat(3, Parts[I].Offset.Y); C->SetCustomPrimitiveDataFloat(4, Parts[I].Offset.Z);
			Relics.Emplace(C, I);
		}
		PMPlace(D, TEXT("SM_Disc"), false)->SetTranslucentSortPriority(1);
		for (int32 I = 0; I < (Q ? 2 : 1); ++I) { PMPlace(D, I ? TEXT("SM_Sparks1") : TEXT("SM_Sparks0"), false)->SetTranslucentSortPriority(2); Sparks += 120000; }
		PMPlace(D, TEXT("SM_OneLight"), false)->SetTranslucentSortPriority(3);
	}
	virtual void Update(APMDirector& D, double T, double) override
	{
		for (const auto& R : Relics) { R.Key->SetWorldTransform(FPMReturn::Place(FPMReturn::Parts()[R.Value], T)); R.Key->SetVisibility(T < 5.4); }
		Sky->SetWorldLocation(D.GetCameraLocation());
		D.SetMaterialState(float(T), FVector::ZeroVector, 0.f);
	}
	virtual void Release(APMDirector&) override { Relics.Reset(); }
	virtual FPMCameraPose Camera(double T) const override { return FPMReturn::Camera(T); }
	virtual bool View(const FString& Name, double T, FPMCameraPose& Out) const override
	{
		static const TCHAR* Names[] = { TEXT("planet"), TEXT("whale"), TEXT("city"), TEXT("broken"), TEXT("ship"), TEXT("gate") };
		for (int32 I = 0; I < 6; ++I) { if (Name == Names[I]) { const FTransform X = FPMReturn::Orbit(I, T); Out = { X.TransformPosition(FVector(1300, -1700, 700)), X.GetLocation(), 55.f, 0.f }; return true; } }
		if (Name == TEXT("top")) { Out = { FVector(1, 0, 13000), FVector::ZeroVector, 60.f, 0.f }; return true; }
		return false;
	}
	virtual FVector ClampFree(const FVector& P) const override { return P.GetClampedToMaxSize(16000.0); }
	virtual float FlyScale() const override { return 3.f; }
	virtual void Grade(FPostProcessSettings& S, double T) const override
	{
		PMManualExposure(S, 0.5f);
		S.bOverride_DynamicGlobalIlluminationMethod = true; S.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::None;
		S.bOverride_ReflectionMethod = true; S.ReflectionMethod = EReflectionMethod::None;
		S.bOverride_BloomIntensity = true; S.BloomIntensity = 1.1f;
		S.bOverride_VignetteIntensity = true; S.VignetteIntensity = 0.55f;
		S.bOverride_FilmGrainIntensity = true; S.FilmGrainIntensity = 0.15f;
		S.bOverride_SceneFringeIntensity = true; S.SceneFringeIntensity = 0.4f;
		S.bOverride_MotionBlurAmount = true; S.MotionBlurAmount = 0.3f;
		PMFlash(S, FLinearColor(1.f, 0.80f, 0.55f), FMath::Exp(-T * 1.9));
	}
	virtual FString Stats() const override { return FString::Printf(TEXT("光の粒 %s / 各章の形 %d"), *FString::FormatAsNumber(Sparks), Relics.Num()); }
};

TSharedPtr<FPMScene> MakeReturnScene() { return MakeShared<FReturnScene>(); }
