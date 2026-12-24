#include "Scenes/CityStage.h"
#include "Scenes/PMBakeInfo.h"

/** A star strikes the landmark. The shock runs down the avenue, the towers break and fall into their own dust, and at last the ruins lose their weight. */
class FCollapseScene final : public FCityStage
{
	UStaticMeshComponent *Dust = nullptr, *Embers = nullptr;
	UDirectionalLightComponent* Fire = nullptr;
	int32 Pieces = 0; float Last = -1.f;

	static UMaterialInterface* Material(const TCHAR* Name) { return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Generated/Materials/%s.%s"), Name, Name)); }
	template <typename F> static void Move(FMoving& M, float S, float Until, F Pose)
	{
		if (!M.Mesh || !M.Items.Num() || (M.bSettled && S >= Until)) { return; }
		TArray<FTransform> X; X.Reserve(M.Items.Num()); for (int32 I : M.Items) { X.Add(Pose(I)); }
		M.Mesh->BatchUpdateInstancesTransforms(0, X, false, true, false);
		M.bSettled = S >= Until;
	}

public:
	virtual void Build(APMDirector& D) override
	{
		BuildCity(D, true);
		const int32 Q = int32(D.GetQuality());
		if (const auto* Info = LoadObject<UPMBakeInfo>(nullptr, TEXT("/Game/Generated/Meshes/DA_Collapse.DA_Collapse")))
		{
			Pieces = Info->Bodies;
			for (int32 K = 0; K < FPMCity::Kinds; ++K)
			{
				TArray<int32> Mine; for (int32 I = 0; I < Info->Lots.Num(); ++I) { if (FPMCity::Lots()[Info->Lots[I]].Kind == K) { Mine.Add(I); } }
				if (!Mine.Num()) { continue; }
				Fill(PMPlace<UInstancedStaticMeshComponent>(D, *FString::Printf(TEXT("SM_Broken%d"), K), Q >= 2), 2, Mine,
					[Info](int32 I) { const FPMCity::FLot& L = FPMCity::Lots()[Info->Lots[I]]; return FTransform(FRotator(0, L.Yaw, 0), FVector(L.Centre.X, L.Centre.Y, 0), FVector(1, 1, L.Stretch)); },
					[Info](int32 I, int32 Slot) { return Slot ? float(Info->First[I]) : FPMCity::Lots()[Info->Lots[I]].Id; });
				Buildings += Mine.Num();
			}
			TArray<int32> Column; for (int32 I = 0; I < Info->Signs.Num(); ++I) { Column.Add(I); }
			auto* Boards = PMPlace<UInstancedStaticMeshComponent>(D, TEXT("SM_Sign"), false);
			Boards->SetMaterial(0, Material(TEXT("M_SignFall"))); Boards->SetBoundsScale(400.f);
			Fill(Boards, 4, Column, [Info](int32 I) { return AllSigns()[Info->Signs[I]].Xform; },
				[Info](int32 I, int32 K) { const FPMCity::FSign& S = AllSigns()[Info->Signs[I]]; return K == 0 ? S.Id : K == 1 ? S.Size.X : K == 2 ? S.Size.Y : float(FPMCollapse::GroundCars + I); });
			const TArray<FPMCity::FCar> Traffic = FPMCity::Traffic(1.f);
			TArray<int32> Ground; for (int32 I = 0; I < FPMCollapse::GroundCars; ++I) { Ground.Add(I); }
			auto* Wrecks = PMPlace<UInstancedStaticMeshComponent>(D, TEXT("SM_Car"), Q >= 2);
			Wrecks->SetMaterial(0, Material(TEXT("M_CarFall")));
			Fill(Wrecks, 4, Ground, [](int32) { return FTransform::Identity; }, [&Traffic](int32 I, int32 K) { return K == 0 ? float(I) : K == 1 ? Traffic[I].Speed : K == 3 ? Traffic[I].Id : 0.f; });
			Cars += Ground.Num();
		}
		else { UE_LOG(LogMegademo, Error, TEXT("Missing DA_Collapse: run Scripts/generate.ps1 -Only Collapse")); }

		static const int32 Steps[] = { 14, 20, 30, 48 };
		Dust = PMPlace(D, TEXT("SM_Dust"), false); Dust->SetWorldScale3D(FVector(3)); Dust->SetCustomPrimitiveDataFloat(0, Steps[Q]); Dust->SetTranslucentSortPriority(1);
		PMPlace(D, TEXT("SM_Shards"), false);
		Embers = PMPlace(D, TEXT("SM_Embers"), false); Embers->SetTranslucentSortPriority(3);

		Fire = D.Spawn<UDirectionalLightComponent>(TEXT("Fire"));
		Fire->SetLightColor(FLinearColor(1.f, 0.56f, 0.27f)); Fire->SetWorldRotation(FRotator(-13, 180, 0)); Fire->SetIntensity(0.f);
		Fire->SetCastShadows(Q >= 2); Fire->SetVolumetricScatteringIntensity(0.f); Fire->SetDynamicShadowDistanceMovableLight(60000.f); Fire->SetForwardShadingPriority(1);
		Fire->RegisterComponent();
	}

	virtual void Update(APMDirector& D, double T, double) override
	{
		const float S = FPMCollapse::SimTime(T);
		if (S < Last) { for (FMoving& M : Towers) { M.bSettled = false; } SignMesh.bSettled = LampMesh.bSettled = false; }
		if (S != Last)
		{
			// Everything outside the simulated street follows a formula, so it needs no memory either.
			for (FMoving& M : Towers) { Move(M, S, 24.f, [S](int32 I) { return FPMCollapse::Sink(FPMCity::Lots()[I], S); }); }
			Move(SignMesh, S, 24.f, [S](int32 I)
			{
				const FPMCity::FSign& G = AllSigns()[I]; const FPMCity::FLot& L = FPMCity::Lots()[G.Lot];
				const FTransform Rest(FRotator(0, L.Yaw, 0), FVector(L.Centre.X, L.Centre.Y, 0)); FTransform Now = FPMCollapse::Sink(L, S); Now.SetScale3D(FVector::OneVector);
				return G.Xform * Rest.Inverse() * Now;
			});
			static const TArray<FTransform> Posts = FPMCity::Lamps();
			if (!LampMesh.Items.Num()) { for (int32 I = 0; I < Posts.Num(); ++I) { LampMesh.Items.Add(I); } }
			Move(LampMesh, S, 24.f, [S](int32 I)
			{
				const FVector P = Posts[I].GetLocation(); const float A = S - FPMCollapse::Hit(FVector2f(P.X, P.Y));
				const FVector Away = FVector(P.X - FPMCity::HeroX, P.Y, 0).GetSafeNormal(), Axis(-Away.Y, Away.X, 0);
				return FTransform(FQuat(Axis, FMath::DegreesToRadians(84.0 * FMath::Square(FMath::Clamp(A * 1.4, 0.0, 1.0)))) * Posts[I].GetRotation(), P);
			});
			if (Landmark) { Landmark->UpdateInstanceTransform(0, FPMCollapse::SinkHero(S), false, true, false); }
			Last = S;
		}
		for (int32 I = 0; I < Lights.Num(); ++I) { const FVector P = Lights[I]->GetComponentLocation(); Lights[I]->SetVisibility(S < FPMCollapse::Hit(FVector2f(P.X, P.Y))); Lights[I]->SetIntensity(Power[I]); }
		const float Heat = 14.f * FMath::Exp(-T * 1.3f) + 2.2f * FMath::SmoothStep(0.f, 3.f, float(T)) + 2.5f * FMath::SmoothStep(20.f, 29.f, float(T));
		Fire->SetIntensity(Heat);
		// The dust shader needs the camera inside its shell; the shell is only the canvas for the ray march.
		Dust->SetWorldLocation(D.GetCameraLocation());
		D.SetMaterialState(float(T + 30.0), D.GetCameraLocation(), S);
	}
	virtual void Release(APMDirector&) override { Dust = Embers = nullptr; Fire = nullptr; Last = -1.f; Forget(); }

	virtual FPMCameraPose Camera(double T) const override { return FPMCollapse::Camera(T); }
	virtual bool View(const FString& Name, double, FPMCameraPose& Out) const override
	{
		if (Name == TEXT("street")) { Out = { FVector(4000, -600, 300), FVector(12000, 900, 2600), 74.f, 0.f }; return true; }
		if (Name == TEXT("facade")) { Out = { FVector(9000, 900, 3000), FVector(15000, -2600, 4200), 60.f, 0.f }; return true; }
		if (Name == TEXT("above")) { Out = { FVector(-26000, -24000, 26000), FVector(22000, 0, 1000), 60.f, 0.f }; return true; }
		return false;
	}
	virtual FVector ClampFree(const FVector& P) const override { return FVector(FMath::Clamp(P.X, -110000.0, 110000.0), FMath::Clamp(P.Y, -90000.0, 90000.0), FMath::Clamp(P.Z, 120.0, 90000.0)); }
	virtual float FlyScale() const override { return 2.5f; }

	virtual void Grade(FPostProcessSettings& S, double T) const override
	{
		PMManualExposure(S, 0.9f);
		S.bOverride_BloomIntensity = true; S.BloomIntensity = 0.95f;
		S.bOverride_VignetteIntensity = true; S.VignetteIntensity = 0.5f;
		S.bOverride_FilmGrainIntensity = true; S.FilmGrainIntensity = 0.16f;
		S.bOverride_SceneFringeIntensity = true; S.SceneFringeIntensity = float(0.45 + 2.5 * FMath::Exp(-FMath::Abs(T - 5.2) * 3.0));
		S.bOverride_MotionBlurAmount = true; S.MotionBlurAmount = 0.3f;
		S.bOverride_ColorContrast = true; S.ColorContrast = FVector4(1.08, 1.08, 1.08, 1.0);
		PMFlash(S, FLinearColor(1.f, 0.72f, 0.45f), 0.9 * FMath::Exp(-T * 2.6) + FMath::Square(FMath::SmoothStep(28.2, 30.0, T)));
	}
	virtual FString Stats() const override { return FString::Printf(TEXT("剛体 %s(Chaosで計算済み) / ビル %s / 瓦礫 14,000"), *FString::FormatAsNumber(Pieces), *FString::FormatAsNumber(Buildings)); }
};

TSharedPtr<FPMScene> MakeCollapseScene() { return MakeShared<FCollapseScene>(); }
