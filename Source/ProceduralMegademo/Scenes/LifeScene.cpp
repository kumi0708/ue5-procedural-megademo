#include "Scenes/PMScene.h"
#include "Core/PMDirector.h"
#include "ProceduralMegademo.h"
#include "Scenes/Reef.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

class FLifeScene final : public FPMScene
{
	UStaticMeshComponent* Whale = nullptr;
	UStaticMeshComponent* Dust = nullptr;
	UStaticMeshComponent* Surface = nullptr;
	int32 FishCount = 0, ReefCount = 0;

	// The whale swims along +X with a slow weave; heading and pitch follow the path.
	static FVector WhalePos(double T) { return FVector(T * 95.0 - 1425.0, 240.0 * FMath::Sin(T * 0.16), 70.0 * FMath::Sin(T * 0.24)); }
	static FRotator WhaleRot(double T)
	{
		FRotator R = (WhalePos(T + 0.2) - WhalePos(T - 0.2)).Rotation();
		R.Pitch *= 0.8;
		R.Roll = 9.0 * FMath::Sin(T * 0.16 + 0.9);
		return R;
	}
	static float Dissolve(double T) { return float(FMath::SmoothStep(21.5, 30.5, T)); }

	static UStaticMeshComponent* Place(APMDirector& D, const TCHAR* Asset, bool bShadow, UClass* Class = UStaticMeshComponent::StaticClass())
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Generated/Meshes/%s.%s"), Asset, Asset));
		if (!Mesh) { UE_LOG(LogMegademo, Error, TEXT("Missing %s: run Scripts/generate.ps1"), Asset); }
		UStaticMeshComponent* C = Class == UInstancedStaticMeshComponent::StaticClass() ? D.Spawn<UInstancedStaticMeshComponent>(Asset) : D.Spawn<UStaticMeshComponent>(Asset);
		C->SetStaticMesh(Mesh);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(bShadow);
		C->SetAffectDistanceFieldLighting(false);
		C->RegisterComponent();
		return C;
	}

	void BuildReef(APMDirector& D)
	{
		static const float Density[] = { 0.35f, 0.65f, 1.f, 1.6f };
		const float K = Density[int32(D.GetQuality())];
		ReefCount = 0;
		auto Scatter = [&](const TCHAR* Asset, FPMReef::EKind Kind, int32 Count, int32 Step, int32 First, bool bShadow)
		{
			const TArray<FPMReef::FItem> Items = FPMReef::Place(Kind, int32(Count * K));
			auto* C = CastChecked<UInstancedStaticMeshComponent>(Place(D, Asset, bShadow, UInstancedStaticMeshComponent::StaticClass()));
			C->SetNumCustomDataFloats(2);
			TArray<FTransform> Xf;
			for (int32 I = First; I < Items.Num(); I += Step) { Xf.Add(Items[I].Xform); }
			C->AddInstances(Xf, false);
			for (int32 I = First, N = 0; I < Items.Num(); I += Step, ++N) { C->SetCustomDataValue(N, 0, Items[I].Tint, false); C->SetCustomDataValue(N, 1, Items[I].Phase, false); }
			C->MarkRenderStateDirty();
			ReefCount += Xf.Num();
		};
		for (int32 I = 0; I < FPMReef::RockShapes; ++I) { Scatter(*FString::Printf(TEXT("SM_Rock%d"), I), FPMReef::Rock, 900, FPMReef::RockShapes, I, true); }
		Scatter(TEXT("SM_CoralStag"), FPMReef::Stag, 900, 1, 0, true);
		Scatter(TEXT("SM_CoralFan"), FPMReef::Fan, 480, 1, 0, true);
		Scatter(TEXT("SM_Sponge"), FPMReef::Sponge, 420, 1, 0, true);
		Scatter(TEXT("SM_Kelp"), FPMReef::Kelp, 1050, 1, 0, false);
	}

public:
	virtual void Build(APMDirector& D) override
	{
		const bool bFull = D.GetQuality() == EPMQuality::Ultra;
		Whale = Place(D, bFull ? TEXT("SM_Whale") : TEXT("SM_WhaleLite"), true);
		Dust = Place(D, TEXT("SM_WhaleParticles"), false);
		Place(D, TEXT("SM_Seabed"), true);
		BuildReef(D);
		Place(D, TEXT("SM_Motes"), false);
		Place(D, TEXT("SM_Shafts"), false);
		Surface = Place(D, TEXT("SM_Surface"), false);
		Surface->SetWorldLocation(FVector(0, 0, 2300));

		static const int32 Counts[] = { 1500, 3500, 7000, 12000 };
		FishCount = Counts[int32(D.GetQuality())];
		auto* Fish = CastChecked<UInstancedStaticMeshComponent>(Place(D, TEXT("SM_Fish"), false, UInstancedStaticMeshComponent::StaticClass()));
		Fish->SetNumCustomDataFloats(4);
		TArray<FTransform> Xf; Xf.Init(FTransform::Identity, FishCount);
		Fish->AddInstances(Xf, false);
		FRandomStream R(99);
		for (int32 I = 0; I < FishCount; ++I) { for (int32 K = 0; K < 4; ++K) { Fish->SetCustomDataValue(I, K, R.FRand(), false); } }
		Fish->MarkRenderStateDirty();

		auto* Sun = D.Spawn<UDirectionalLightComponent>(TEXT("Sun"));
		Sun->SetIntensity(5.5f);
		Sun->SetLightColor(FLinearColor(0.60f, 0.90f, 1.f));
		Sun->SetWorldRotation(FRotator(-68, 34, 0));
		Sun->SetVolumetricScatteringIntensity(4.5f);
		Sun->SetLightFunctionMaterial(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Materials/M_CausticLight.M_CausticLight")));
		Sun->RegisterComponent();
		// Weak cool bounce from below keeps the belly readable.
		auto* Fill = D.Spawn<UDirectionalLightComponent>(TEXT("Fill"));
		Fill->SetIntensity(2.1f);
		Fill->SetLightColor(FLinearColor(0.13f, 0.38f, 0.52f));
		Fill->SetWorldRotation(FRotator(28, -115, 0));
		Fill->SetCastShadows(false);
		Fill->SetVolumetricScatteringIntensity(0.f);
		Fill->ForwardShadingPriority = -1;
		Fill->RegisterComponent();

		// Light arriving from the opposite side separates the dark flank from the water.
		auto* Rim = D.Spawn<UDirectionalLightComponent>(TEXT("Rim"));
		Rim->SetIntensity(1.7f);
		Rim->SetLightColor(FLinearColor(0.20f, 0.62f, 0.85f));
		Rim->SetWorldRotation(FRotator(-12, 70, 0));
		Rim->SetCastShadows(false);
		Rim->SetVolumetricScatteringIntensity(0.f);
		Rim->ForwardShadingPriority = -2;
		Rim->RegisterComponent();

		auto* Water = D.Spawn<UExponentialHeightFogComponent>(TEXT("Water"));
		Water->SetFogDensity(0.085f);
		Water->SetFogHeightFalloff(0.0005f);
		Water->SetFogInscatteringColor(FLinearColor(0.002f, 0.030f, 0.056f));
		Water->SetVolumetricFog(true);
		Water->SetVolumetricFogScatteringDistribution(0.55f);
		Water->SetVolumetricFogAlbedo(FColor(70, 165, 205));
		Water->SetVolumetricFogExtinctionScale(0.8f);
		Water->SetVolumetricFogDistance(7000.f);
		Water->RegisterComponent();
	}

	virtual void Update(APMDirector& D, double T, double) override
	{
		const FVector P = WhalePos(T);
		Whale->SetWorldLocationAndRotation(P, WhaleRot(T));
		Dust->SetWorldLocationAndRotation(P, WhaleRot(T));
		D.SetMaterialState(float(T), P, Dissolve(T));
	}

	virtual void Release(APMDirector&) override { Whale = Dust = Surface = nullptr; }

	virtual FPMCameraPose Camera(double T) const override
	{
		// Three shots joined by smooth weights: from below against the light, close along the eye, then wide for the dissolve.
		const FVector W = WhalePos(T);
		const FQuat Q = WhaleRot(T).Quaternion();
		const double A = FMath::SmoothStep(7.0, 12.0, T), B = FMath::SmoothStep(18.0, 23.0, T);
		const FVector P1 = W + FVector(1350 - 60 * T, 780, -470 + 18 * T), G1 = W + FVector(120, 0, 30);
		const FVector P2 = W + Q.RotateVector(FVector(900 - 55 * (T - 9), 640, 30)), G2 = W + Q.RotateVector(FVector(330 - 26 * (T - 9), 40, -10));
		const FVector P3 = W + FVector(700 - 70 * (T - 20), 1750, 260), G3 = W + FVector(-60, 0, 110);
		FPMCameraPose C;
		C.Position = FMath::Lerp(FMath::Lerp(P1, P2, A), P3, B);
		C.Target = FMath::Lerp(FMath::Lerp(G1, G2, A), G3, B);
		C.Fov = float(FMath::Lerp(FMath::Lerp(62.0, 48.0, A), 60.0, B));
		C.Roll = float(5.0 * (1.0 - A) * FMath::Cos(T * 0.2));
		return C;
	}

	virtual bool View(const FString& Name, double T, FPMCameraPose& Out) const override
	{
		static const TMap<FString, FVector> Offsets = {
			{ TEXT("front"), { 1600, 60, 0 } }, { TEXT("side"), { 0, 1600, 0 } }, { TEXT("back"), { -1700, 350, 300 } },
			{ TEXT("top"), { 1, 0, 1700 } }, { TEXT("belly"), { 200, 250, -900 } }, { TEXT("three"), { 1100, 1000, 240 } } };
		const FVector W = WhalePos(T);
		const FQuat Q = WhaleRot(T).Quaternion();
		if (const FVector* O = Offsets.Find(Name)) { Out = { W + Q.RotateVector(*O), W, 58.f, 0.f }; return true; }
		if (Name == TEXT("head")) { Out = { W + Q.RotateVector(FVector(800, 430, 20)), W + Q.RotateVector(FVector(470, 60, -10)), 45.f, 0.f }; return true; }
		if (Name == TEXT("up")) { Out = { W + FVector(300, 300, -700), W + FVector(-100, -100, 500), 85.f, 0.f }; return true; }
		return false;
	}

	virtual void Grade(FPostProcessSettings& S, double) const override
	{
		S.bOverride_AutoExposureMethod = true; S.AutoExposureMethod = AEM_Manual;
		S.bOverride_AutoExposureApplyPhysicalCameraExposure = true; S.AutoExposureApplyPhysicalCameraExposure = false;
		S.bOverride_AutoExposureBias = true; S.AutoExposureBias = 0.35f;
		S.bOverride_BloomIntensity = true; S.BloomIntensity = 0.8f;
		S.bOverride_VignetteIntensity = true; S.VignetteIntensity = 0.5f;
		// Lens and film: restrained enough to be felt rather than seen.
		S.bOverride_SceneFringeIntensity = true; S.SceneFringeIntensity = 0.35f;
		S.bOverride_FilmGrainIntensity = true; S.FilmGrainIntensity = 0.12f;
		S.bOverride_ColorSaturationHighlights = true; S.ColorSaturationHighlights = FVector4(0.92, 0.92, 0.92, 1.0);
		S.bOverride_ColorGainHighlights = true; S.ColorGainHighlights = FVector4(1.05, 1.0, 0.95, 1.0);
		S.bOverride_ColorContrast = true; S.ColorContrast = FVector4(1.06, 1.06, 1.06, 1.0);
	}

	virtual FString Stats() const override
	{
		return FString::Printf(TEXT("クジラ %s 三角形 / 粒子 90,000 / 魚 %d / 岩・サンゴ・海藻 %d"),
			Whale && Whale->GetStaticMesh() ? *FString::FormatAsNumber(Whale->GetStaticMesh()->GetNumTriangles(0)) : TEXT("-"), FishCount, ReefCount);
	}
};

TSharedPtr<FPMScene> MakeLifeScene() { return MakeShared<FLifeScene>(); }
