#include "Scenes/PMScene.h"
#include "Scenes/SceneKit.h"
#include "Scenes/Land.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Materials/MaterialInterface.h"
#include "Tasks/Task.h"

namespace
{
	const int32 TreeCounts[] = { 9000, 9000, 12000 };
	const float TreeDensity[] = { 0.25f, 0.55f, 1.f, 1.8f };
	using FItems = TArray<FPMLand::FItem>;
	/** Placed once for the densest setting; lower settings use the first part of the same list. */
	const TArray<UE::Tasks::TTask<FItems>>& Forest()
	{
		static const TArray<UE::Tasks::TTask<FItems>> Tasks = []()
		{
			TArray<UE::Tasks::TTask<FItems>> T;
			for (int32 K = 0; K < FPMLand::TreeKinds; ++K) { T.Add(UE::Tasks::Launch(TEXT("PMForest"), [K]() { return FPMLand::Place(FPMLand::ETree(K), int32(TreeCounts[K] * TreeDensity[3])); })); }
			return T;
		}();
		return Tasks;
	}
}
void PreloadGenesis() { Forest(); }

/** A molten planet cools and turns blue; through its clouds an island rises, turns green, and the camera dives into its sea. */
class FGenesisScene final : public FPMScene
{
	static constexpr double Radius = 1000.0;
	TArray<USceneComponent*> Space, Island, Above, Parked;
	UStaticMeshComponent* Planet = nullptr; UStaticMeshComponent* Clouds = nullptr; UStaticMeshComponent* Ground = nullptr;
	UDirectionalLightComponent* Sun = nullptr;
	UExponentialHeightFogComponent* Fog = nullptr;
	int32 Trees = 0, bLanded = -1, bUnder = -1;

	static FVector SunDir() { return FVector(-0.978, 0.207, 0.25).GetSafeNormal(); }

public:
	virtual void Build(APMDirector& D) override
	{
		const int32 Q = int32(D.GetQuality());
		auto* Sky = PMPlace(D, TEXT("SM_Space"), false); Sky->SetWorldScale3D(FVector(4000)); Space.Add(Sky);
		Planet = PMPlace(D, TEXT("SM_Planet"), false); Planet->SetWorldScale3D(FVector(10)); Space.Add(Planet);
		Clouds = PMPlace(D, TEXT("SM_CloudShell"), false); Clouds->SetWorldScale3D(FVector(10.09)); Clouds->SetTranslucentSortPriority(1); Space.Add(Clouds);
		auto* Air = PMPlace(D, TEXT("SM_AirShell"), false); Air->SetWorldScale3D(FVector(11.4)); Air->SetTranslucentSortPriority(2); Space.Add(Air);

		Ground = PMPlace(D, TEXT("SM_Land"), true); Parked.Add(Ground);
		Parked.Add(PMPlace(D, TEXT("SM_Sea"), false));
		static const TCHAR* Names[] = { TEXT("SM_Broadleaf"), TEXT("SM_Conifer"), TEXT("SM_Broadleaf") };
		for (int32 K = 0; K < FPMLand::TreeKinds; ++K)
		{
			UE::Tasks::TTask<FItems> Task = Forest()[K];
			const FItems& All = Task.GetResult();
			const TConstArrayView<FPMLand::FItem> Items = MakeArrayView(All).Left(int32(TreeCounts[K] * TreeDensity[Q]));
			auto* C = PMPlace<UInstancedStaticMeshComponent>(D, Names[K], Q >= 1);
			C->SetNumCustomDataFloats(2);
			TArray<FTransform> Xf; Xf.Reserve(Items.Num());
			for (const FPMLand::FItem& I : Items) { Xf.Add(I.Xform); }
			C->AddInstances(Xf, false);
			for (int32 I = 0; I < Items.Num(); ++I) { C->SetCustomDataValue(I, 0, Items[I].Start, false); C->SetCustomDataValue(I, 1, Items[I].Tint, false); }
			C->MarkRenderStateDirty();
			Trees += Items.Num();
			Parked.Add(C);
		}

		Sun = D.Spawn<UDirectionalLightComponent>(TEXT("Sun"));
		Sun->SetAtmosphereSunLight(true);
		Sun->SetLightSourceAngle(1.f);
		Sun->DynamicShadowDistanceMovableLight = 200000.f;
		Sun->RegisterComponent();

		auto* Atmosphere = D.Spawn<USkyAtmosphereComponent>(TEXT("Air")); Atmosphere->RegisterComponent(); Island.Add(Atmosphere); Above.Add(Atmosphere);
		auto* Ambient = D.Spawn<USkyLightComponent>(TEXT("Ambient"));
		Ambient->SetIntensity(1.9f); Ambient->SetRealTimeCapture(true); Ambient->RegisterComponent(); Island.Add(Ambient);
		if (Q >= 1)
		{
			auto* Cumulus = D.Spawn<UVolumetricCloudComponent>(TEXT("Cumulus"));
			Cumulus->SetLayerBottomAltitude(0.9f); Cumulus->SetLayerHeight(0.8f); Cumulus->SetTracingMaxDistance(25.f);
			Cumulus->SetViewSampleCountScale(Q == 1 ? 0.5f : Q == 2 ? 0.7f : 1.2f);
			Cumulus->SetMaterial(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Materials/M_Cumulus.M_Cumulus")));
			Cumulus->RegisterComponent(); Island.Add(Cumulus); Above.Add(Cumulus);
		}
		Fog = D.Spawn<UExponentialHeightFogComponent>(TEXT("Haze"));
		Fog->RegisterComponent(); Island.Add(Fog);
	}

	virtual void Update(APMDirector& D, double T, double) override
	{
		const bool bLand = T >= FPMLand::Arrive;
		if (int32(bLand) != bLanded)
		{
			bLanded = bLand;
			for (USceneComponent* C : Space) { C->SetVisibility(!bLand); }
			for (USceneComponent* C : Island) { C->SetVisibility(bLand); }
			// Showing 30,000 trees at once would stall the picture. They wait far below, outside the sphere of the sky, and only move.
			for (USceneComponent* C : Parked) { C->SetWorldLocation(FVector(0, 0, bLand ? 0.0 : -5.0e6)); }
			Sun->SetWorldRotation(bLand ? FRotator(-31, 128, 0) : (-SunDir()).Rotation());
			Sun->SetLightColor(bLand ? FLinearColor(1.f, 0.90f, 0.76f) : FLinearColor(1.f, 0.95f, 0.88f));
			Sun->SetIntensity(bLand ? 12.f : 7.f);
			Sun->SetCastShadows(bLand);
			bUnder = -1;
		}
		const bool bDeep = bLand && D.GetCameraLocation().Z < -5.0;
		if (int32(bDeep) != bUnder)
		{
			bUnder = bDeep;
			if (bLand) { for (USceneComponent* C : Above) { C->SetVisibility(!bDeep); } }
			Fog->SetFogDensity(bDeep ? 0.6f : 0.004f);
			Fog->SetFogHeightFalloff(bDeep ? 0.001f : 0.04f);
			Fog->SetFogInscatteringColor(bDeep ? FLinearColor(0.006f, 0.11f, 0.17f) : FLinearColor(0.10f, 0.15f, 0.22f));
			Fog->SetFogMaxOpacity(1.f);
		}
		Planet->SetWorldRotation(FRotator(0, 20.0 + T * 1.6, 12));
		Clouds->SetWorldRotation(FRotator(0, 20.0 + T * 2.1, 12));
		Ground->SetWorldScale3D(FVector(1, 1, FPMLand::Rise(T)));
		D.SetMaterialState(float(T), SunDir(), float(FMath::Clamp((T - 0.4) / 7.0, 0.0, 1.0)));
		D.SetParam(TEXT("Rise"), FPMLand::Rise(T));
		D.SetParam(TEXT("Sky"), 1.f); D.SetParam(TEXT("SunDisc"), 1.f);
	}
	virtual void Release(APMDirector&) override { Space.Reset(); Island.Reset(); Above.Reset(); Parked.Reset(); }

	virtual FPMCameraPose Camera(double T) const override
	{
		if (T >= FPMLand::Arrive) { return FPMLand::Camera(T); }
		const double Fall = FMath::Pow(FMath::Clamp((T - 4.6) / 4.4, 0.0, 1.0), 2.4), A = -2.05 - 0.075 * T;
		const FVector Dir = FVector(FMath::Cos(A), FMath::Sin(A), 0.30).GetSafeNormal();
		FPMCameraPose C;
		C.Position = Dir * FMath::Lerp(3350.0 - 95.0 * T, 1085.0, Fall);
		// The planet sits off-centre until the fall begins.
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Dir).GetSafeNormal();
		C.Target = Side * 520.0 * (1.0 - FMath::SmoothStep(4.0, 7.6, T)) + Dir * 200.0;
		C.Fov = 50.f + 16.f * float(Fall);
		C.Roll = float(-8.0 + 8.0 * Fall);
		return C;
	}
	virtual bool View(const FString& Name, double T, FPMCameraPose& Out) const override
	{
		if (Name == TEXT("island")) { Out = { FVector(-150000, -190000, 82000), FVector(0, 0, 5000), 62.f, 0.f }; return true; }
		if (Name == TEXT("tree"))
		{
			const double X = -20000, Y = FPMLand::ValleyY(-200) * 100, Z = FPMLand::Height(X, Y);
			Out = { FVector(X, Y, Z + 400), FVector(X + 6000, Y + 3500, Z + 900), 62.f, 0.f }; return true;
		}
		return false;
	}
	virtual FVector ClampFree(const FVector& P) const override
	{
		if (bLanded != 1) { const double R = FMath::Clamp(P.Size(), 1160.0, 12000.0); return P.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector) * R; }
		FVector Q(FMath::Clamp(P.X, -240000.0, 240000.0), FMath::Clamp(P.Y, -240000.0, 240000.0), FMath::Min(P.Z, 260000.0));
		Q.Z = FMath::Max(Q.Z, FMath::Max(FPMLand::Height(Q.X, Q.Y), -6000.f) + 180.0);
		return Q;
	}
	virtual float FlyScale() const override { return bLanded == 1 ? 6.f : 1.f; }

	virtual void Grade(FPostProcessSettings& S, double T) const override
	{
		const bool bLand = T >= FPMLand::Arrive;
		PMManualExposure(S, bLand ? 0.25f : 0.3f);
		S.bOverride_BloomIntensity = true; S.BloomIntensity = bLand ? 0.55f : 0.9f;
		S.bOverride_MotionBlurAmount = true; S.MotionBlurAmount = bLand ? 0.25f : 0.12f;
		S.bOverride_VignetteIntensity = true; S.VignetteIntensity = 0.45f;
		S.bOverride_FilmGrainIntensity = true; S.FilmGrainIntensity = 0.12f;
		S.bOverride_ColorContrast = true; S.ColorContrast = FVector4(1.05, 1.05, 1.05, 1.0);
		// Out of the star, through the cloud deck, into the sea.
		PMFlash(S, FLinearColor(1.f, 0.90f, 0.74f), FMath::Exp(-T * 5.0));
		const double Deck = FMath::Exp(-FMath::Square((T - FPMLand::Arrive) / (bLand ? 0.75 : 0.42)));
		if (Deck > 0.004) { PMFlash(S, FLinearColor(0.80f, 0.87f, 0.95f), Deck); }
		const double Dive = FMath::SmoothStep(29.3, 30.0, T);
		if (Dive > 0.0) { PMFlash(S, FLinearColor(0.0f, 0.035f, 0.07f), Dive); }
	}
	virtual FString Stats() const override
	{
		return bLanded == 1 ? FString::Printf(TEXT("地形 %s 三角形 / 木 %s 本"), Ground && Ground->GetStaticMesh() ? *FString::FormatAsNumber(Ground->GetStaticMesh()->GetNumTriangles(0)) : TEXT("-"), *FString::FormatAsNumber(Trees))
			: FString(TEXT("惑星 ノイズ 6 層 / 雲 / 大気"));
	}
};

TSharedPtr<FPMScene> MakeGenesisScene() { return MakeShared<FGenesisScene>(); }
