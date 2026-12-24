#pragma once
#include "Scenes/PMScene.h"
#include "Scenes/SceneKit.h"
#include "Scenes/Collapse.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Materials/MaterialInterface.h"

/** Everything that stands in the city. The collapse starts from exactly the same street, with the parts it breaks kept at hand. */
class FCityStage : public FPMScene
{
protected:
	struct FMoving { UInstancedStaticMeshComponent* Mesh = nullptr; TArray<int32> Items; bool bSettled = false; };
	TArray<UPointLightComponent*> Lights; TArray<float> Power;
	TArray<FMoving> Towers; FMoving SignMesh, LampMesh; UInstancedStaticMeshComponent* Landmark = nullptr;
	UDirectionalLightComponent* Moon = nullptr; USkyLightComponent* Ambient = nullptr; UExponentialHeightFogComponent* Fog = nullptr;
	int32 Buildings = 0, Cars = 0, Neon = 0;

	template <typename TItems, typename TXform, typename TData>
	static void Fill(UInstancedStaticMeshComponent* C, int32 Floats, const TItems& Items, TXform Xform, TData Data)
	{
		C->SetNumCustomDataFloats(Floats);
		TArray<FTransform> Xf; for (const auto& I : Items) { Xf.Add(Xform(I)); }
		C->AddInstances(Xf, false);
		for (int32 N = 0; N < Items.Num(); ++N) { for (int32 K = 0; K < Floats; ++K) { C->SetCustomDataValue(N, K, Data(Items[N], K), false); } }
		C->MarkRenderStateDirty();
	}
	static const TArray<FPMCity::FSign>& AllSigns() { static const TArray<FPMCity::FSign> S = FPMCity::Signs(); return S; }
	void Light(APMDirector& D, const FVector& At, const FLinearColor& Colour, float Strength, float Radius)
	{
		auto* L = D.Spawn<UPointLightComponent>(TEXT("Lamp"));
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetIntensity(0.f); L->SetLightColor(Colour); L->SetAttenuationRadius(Radius);
		L->SetCastShadows(false); L->SetVolumetricScatteringIntensity(3.0f); L->SetSourceRadius(12.f);
		L->SetWorldLocation(At);
		L->RegisterComponent();
		Lights.Add(L); Power.Add(Strength);
	}

	void BuildCity(APMDirector& D, bool bFalling)
	{
		const int32 Q = int32(D.GetQuality());
		PMPlace(D, TEXT("SM_CitySky"), false)->SetWorldScale3D(FVector(6000));
		PMPlace(D, TEXT("SM_Street"), false);
		TArray<FVector> Blocks;
		for (int32 S : { -1, 1 }) { for (int32 J = 0; J < FPMCity::Rows; ++J) { for (int32 I = 0; I < FPMCity::Columns; ++I) { Blocks.Add(FVector(-FPMCity::HalfX + (I + 0.5f) * FPMCity::PitchX, S * (FPMCity::Avenue + J * FPMCity::PitchY + 3000.f), 0)); } } }
		Fill(PMPlace<UInstancedStaticMeshComponent>(D, TEXT("SM_Block"), false), 1, Blocks, [](const FVector& P) { return FTransform(P); }, [](const FVector&, int32) { return 0.f; });

		for (int32 K = 0; K < FPMCity::Kinds; ++K)
		{
			TArray<FPMCity::FLot> Mine; FMoving& Tower = Towers.AddDefaulted_GetRef();
			for (int32 N = 0; N < FPMCity::Lots().Num(); ++N) { const FPMCity::FLot& L = FPMCity::Lots()[N]; if (L.Kind == K && !(bFalling && FPMCollapse::IsFractured(L))) { Mine.Add(L); Tower.Items.Add(N); } }
			Fill(Tower.Mesh = PMPlace<UInstancedStaticMeshComponent>(D, *FString::Printf(TEXT("SM_Tower%d"), K), false), 1, Mine,
				[](const FPMCity::FLot& L) { return FTransform(FRotator(0, L.Yaw, 0), FVector(L.Centre.X, L.Centre.Y, 0), FVector(1, 1, L.Stretch)); }, [](const FPMCity::FLot& L, int32) { return L.Id; });
			Buildings += Mine.Num();
		}
		const TArray<float> One = { 0.31f };
		Fill(Landmark = PMPlace<UInstancedStaticMeshComponent>(D, TEXT("SM_Hero"), false), 1, One, [](float) { return FTransform(FVector(FPMCity::HeroX, 0, 0)); }, [](float V, int32) { return V; });
		++Buildings;

		static const float Density[] = { 0.4f, 0.7f, 1.f, 1.35f };
		TArray<FPMCity::FCar> Traffic = FPMCity::Traffic(Density[Q]);
		if (bFalling) { Traffic.RemoveAt(0, FPMCollapse::GroundCars); }
		Fill(PMPlace<UInstancedStaticMeshComponent>(D, TEXT("SM_Car"), false), 4, Traffic, [](const FPMCity::FCar& C) { return C.Xform; },
			[](const FPMCity::FCar& C, int32 K) { return K == 0 ? C.Start : K == 1 ? C.Speed : K == 2 ? C.Length : C.Id; });
		Cars = Traffic.Num();
		TArray<FPMCity::FSign> Signs;
		for (int32 N = 0; N < AllSigns().Num(); ++N) { const FPMCity::FSign& S = AllSigns()[N]; if (!(bFalling && FPMCollapse::IsFractured(FPMCity::Lots()[S.Lot]))) { Signs.Add(S); SignMesh.Items.Add(N); } }
		Fill(SignMesh.Mesh = PMPlace<UInstancedStaticMeshComponent>(D, TEXT("SM_Sign"), false), 3, Signs, [](const FPMCity::FSign& S) { return S.Xform; },
			[](const FPMCity::FSign& S, int32 K) { return K == 0 ? S.Id : K == 1 ? S.Size.X : S.Size.Y; });
		Neon = Signs.Num();
		Fill(LampMesh.Mesh = PMPlace<UInstancedStaticMeshComponent>(D, TEXT("SM_Lamp"), false), 1, FPMCity::Lamps(), [](const FTransform& X) { return X; }, [](const FTransform&, int32) { return 0.f; });

		PMPlace(D, TEXT("SM_Rain"), false)->SetTranslucentSortPriority(2);

		// Real lights only where the camera walks: street lamps, and a wash of colour under the signs.
		const int32 Step = Q == 0 ? 2 : 1;
		for (int32 I = 2; I < FPMCity::Columns - 2; ++I) { for (int32 K = 0; K < 3; K += Step)
		{
			const float X = -FPMCity::HalfX + I * FPMCity::PitchX + 2500.f + K * 3400.f, S = (I + K) & 1 ? 1.f : -1.f;
			Light(D, FVector(X, S * 1130.f, 900.f), FLinearColor(1.f, 0.72f, 0.46f), 260.f, 2600.f);
			const float H = FMath::Frac(X * 0.000137f + 0.3f);
			Light(D, FVector(X + 900.f, -S * 1500.f, 620.f), H < 0.35f ? FLinearColor(1.f, 0.12f, 0.42f) : H < 0.7f ? FLinearColor(0.10f, 0.55f, 1.f) : FLinearColor(0.12f, 1.f, 0.72f), 170.f, 2400.f);
		} }
		Moon = D.Spawn<UDirectionalLightComponent>(TEXT("Moon"));
		Moon->SetIntensity(0.35f); Moon->SetLightColor(FLinearColor(0.45f, 0.60f, 1.f)); Moon->SetWorldRotation(FRotator(-48, 35, 0)); Moon->SetCastShadows(false); Moon->SetVolumetricScatteringIntensity(0.f);
		Moon->RegisterComponent();
		Ambient = D.Spawn<USkyLightComponent>(TEXT("Ambient"));
		Ambient->SetIntensity(2.6f); Ambient->SetRealTimeCapture(true); Ambient->RegisterComponent();
		Fog = D.Spawn<UExponentialHeightFogComponent>(TEXT("Haze"));
		Fog->SetFogDensity(0.020f); Fog->SetFogHeightFalloff(0.045f); Fog->SetFogMaxOpacity(0.92f);
		Fog->SetFogInscatteringColor(FLinearColor(0.085f, 0.060f, 0.105f));
		Fog->SetVolumetricFog(Q >= 2); Fog->SetVolumetricFogDistance(14000.f); Fog->SetVolumetricFogExtinctionScale(2.5f); Fog->SetVolumetricFogAlbedo(FColor(225, 230, 240));
		Fog->RegisterComponent();
	}
	void Forget() { Lights.Reset(); Power.Reset(); Towers.Reset(); SignMesh = LampMesh = FMoving(); }
};
