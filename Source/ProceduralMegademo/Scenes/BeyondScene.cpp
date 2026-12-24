#include "Scenes/Beyond.h"
#include "Scenes/SceneKit.h"
#include "Components/DirectionalLightComponent.h"

/** A fleet leaves the broken world, passes a gate and follows its own light through a fractal. */
class FBeyondScene final : public FPMScene
{
	UStaticMeshComponent *Sky = nullptr, *Inner = nullptr, *Rings[2] = {}, *Hulls[FPMBeyond::Ships] = {}, *Plumes[FPMBeyond::Ships] = {};
	UDirectionalLightComponent *Sun = nullptr, *Globe = nullptr, *Ahead = nullptr;
	int32 Swarm = 0, March = 0;

	static UDirectionalLightComponent* Light(APMDirector& D, const TCHAR* Name, const FVector& From, const FLinearColor& C, bool bShadow)
	{
		auto* L = D.Spawn<UDirectionalLightComponent>(Name);
		L->SetWorldRotation((-From).Rotation()); L->SetLightColor(C); L->SetIntensity(0.f); L->SetCastShadows(bShadow); L->SetVolumetricScatteringIntensity(0.f);
		L->SetDynamicShadowDistanceMovableLight(90000.f); L->SetForwardShadingPriority(bShadow ? 2 : 0);
		L->RegisterComponent();
		return L;
	}

public:
	virtual void Build(APMDirector& D) override
	{
		const int32 Q = int32(D.GetQuality());
		Sky = PMPlace(D, TEXT("SM_BeyondSky"), false); Sky->SetWorldScale3D(FVector(30000));
		Inner = PMPlace(D, TEXT("SM_InnerSpace"), false); Inner->SetWorldScale3D(FVector(3)); Inner->SetTranslucentSortPriority(1);
		static const int32 Steps[] = { 40, 56, 88, 128 }; March = Steps[Q]; Inner->SetCustomPrimitiveDataFloat(0, float(March));
		for (int32 I = 0; I < 2; ++I) { Rings[I] = PMPlace(D, I ? TEXT("SM_GateInner") : TEXT("SM_Gate"), Q >= 2); }
		for (int32 I = 0; I < FPMBeyond::Ships; ++I)
		{
			Hulls[I] = PMPlace(D, TEXT("SM_Ship"), Q >= 2);
			Plumes[I] = PMPlace(D, TEXT("SM_Plumes"), false); Plumes[I]->SetTranslucentSortPriority(2);
		}
		static const int32 Wedge[] = { 5, 7, 7, 9 }, Groups[] = { 34, 42, 60, 72 }; const int32 Squads = Groups[Q];
		TArray<FTransform> Same; Same.Init(FTransform::Identity, Squads * Wedge[Q]); Swarm = Same.Num();
		for (const TCHAR* Name : { TEXT("SM_Fighter"), TEXT("SM_Trail") })
		{
			auto* C = PMPlace<UInstancedStaticMeshComponent>(D, Name, false);
			C->SetNumCustomDataFloats(3); C->AddInstances(Same, false); C->SetTranslucentSortPriority(3);
			for (int32 I = 0; I < Swarm; ++I) { C->SetCustomDataValue(I, 0, float(I / Wedge[Q]), false); C->SetCustomDataValue(I, 1, float(I % Wedge[Q] - Wedge[Q] / 2), false); C->SetCustomDataValue(I, 2, FMath::Frac(I * 0.6180339f), false); }
			C->MarkRenderStateDirty();
		}
		FRandomStream R(9090);
		for (int32 K = 0; K < 3; ++K)
		{
			TArray<FTransform> Xf;
			for (int32 I = 0; I < 130; ++I)
			{
				const double Size = 5.0 + 62.0 * FMath::Pow(R.FRand(), 4.f), A = R.FRand() * 2.0 * PI, Away = 27000.0 + Size * 130.0 + 75000.0 * FMath::Square(R.FRand());
				FVector2D At(Away * FMath::Cos(A), Away * FMath::Sin(A) * 0.55 - 6000.0);
				// No rock may stand between the sun and the big ship: its shadow would swallow half the hull.
				const FVector2D ToSun = FVector2D(-0.72, 0.55).GetSafeNormal();
				if (FVector2D::DotProduct(At, ToSun) > 0.0 && FMath::Abs(FVector2D::CrossProduct(At, ToSun)) < 5000.0 + Size * 130.0) { At = -At; }
				Xf.Add(FTransform(FRotator(R.FRandRange(-90, 90), R.FRandRange(0, 360), R.FRandRange(0, 360)), FVector(R.FRandRange(-235000, -14000), At.X, At.Y), FVector(Size, Size * R.FRandRange(0.7f, 1.f), Size * R.FRandRange(0.6f, 1.f))));
			}
			auto* C = PMPlace<UInstancedStaticMeshComponent>(D, *FString::Printf(TEXT("SM_Rock%d"), K), Q >= 2);
			C->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Materials/M_Asteroid.M_Asteroid")));
			C->AddInstances(Xf, false);
		}
		Sun = Light(D, TEXT("Sun"), FVector(0.42, -0.72, 0.55), FLinearColor(1.f, 0.93f, 0.82f), Q >= 1);
		Globe = Light(D, TEXT("Globe"), FVector(0.1, 0.45, -0.88), FLinearColor(0.35f, 0.58f, 1.f), false);
		Ahead = Light(D, TEXT("Ahead"), FVector(1.0, 0.1, 0.15), FLinearColor(1.f, 0.66f, 0.34f), false);
	}

	virtual void Update(APMDirector& D, double T, double) override
	{
		for (int32 I = 0; I < FPMBeyond::Ships; ++I) { const FTransform X = FPMBeyond::Ship(I, T); Hulls[I]->SetWorldTransform(X); Plumes[I]->SetWorldTransform(X); }
		Rings[0]->SetWorldRotation(FRotator(0, 0, T * 2.2)); Rings[1]->SetWorldRotation(FRotator(0, 0, -T * 7.0));
		Sky->SetWorldLocation(D.GetCameraLocation()); Inner->SetWorldLocation(D.GetCameraLocation());
		// The sun does not reach behind the gate; there the end of the road gives the light.
		const float In = float(FMath::SmoothStep(-9000.0, 7000.0, D.GetCameraLocation().X)), Warm = float(FMath::SmoothStep(19.0, 27.0, T));
		Sun->SetIntensity(FMath::Lerp(6.2f, 0.f, In)); Globe->SetIntensity(FMath::Lerp(1.5f, 0.5f, In));
		Ahead->SetIntensity(In * (1.6f + 5.f * float(FMath::SmoothStep(20.0, 30.0, T)))); Ahead->SetLightColor(FMath::Lerp(FLinearColor(0.35f, 0.5f, 1.f), FLinearColor(1.f, 0.66f, 0.34f), Warm));
		D.SetMaterialState(float(T), FPMBeyond::OnLane(FPMBeyond::ShipX(T)), 0.f);
	}
	virtual void Release(APMDirector&) override {}

	virtual FPMCameraPose Camera(double T) const override { return FPMBeyond::Camera(T); }
	virtual FVector Frame(double T) const override { return FPMBeyond::OnLane(FPMBeyond::ShipX(T)); }
	virtual bool View(const FString& Name, double T, FPMCameraPose& Out) const override
	{
		const FVector S = FPMBeyond::OnLane(FPMBeyond::ShipX(T));
		if (Name == TEXT("ship")) { Out = { S + FVector(12000, -17000, 6500), S, 60.f, 0.f }; return true; }
		if (Name == TEXT("stern")) { Out = { S + FVector(-25000, -6500, 5000), S + FVector(-9000, 0, 0), 60.f, 0.f }; return true; }
		if (Name == TEXT("hull")) { Out = { S + FVector(1500, -4300, 1700), S + FVector(-5200, -800, 700), 65.f, 0.f }; return true; }
		if (Name == TEXT("gate")) { Out = { FVector(-46000, -21000, 9000), FVector(0, 0, 0), 60.f, 0.f }; return true; }
		if (Name == TEXT("inner")) { Out = { FPMBeyond::OnLane(60000) + FVector(0, -4500, 1500), FPMBeyond::OnLane(80000), 80.f, 0.f }; return true; }
		return false;
	}
	virtual FVector ClampFree(const FVector& P) const override
	{
		FVector Q(FMath::Clamp(P.X, -300000.0, 255000.0), P.Y, P.Z);
		const FVector2D L = FPMBeyond::Lane(Q.X); FVector2D O(Q.Y - L.X, Q.Z - L.Y);
		if (Q.X < 0.0) { return Q.X > -4200.0 && O.Size() > 14800.0 ? FVector(-4200.0, Q.Y, Q.Z) : FVector(Q.X, FMath::Clamp(Q.Y, -160000.0, 160000.0), FMath::Clamp(Q.Z, -45000.0, 120000.0)); }
		O = O.GetClampedToMaxSize(FMath::Lerp(14800.0, 6700.0, FMath::SmoothStep(0.0, 24000.0, Q.X)));
		return FVector(Q.X, L.X + O.X, L.Y + O.Y);
	}
	virtual float FlyScale() const override { return 6.f; }

	virtual void Grade(FPostProcessSettings& S, double T) const override
	{
		PMManualExposure(S, 0.35f);
		// Nothing here needs bounced light, and the ray march needs the time.
		S.bOverride_DynamicGlobalIlluminationMethod = true; S.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::None;
		S.bOverride_ReflectionMethod = true; S.ReflectionMethod = EReflectionMethod::None;
		S.bOverride_BloomIntensity = true; S.BloomIntensity = 1.0f;
		S.bOverride_VignetteIntensity = true; S.VignetteIntensity = 0.5f;
		S.bOverride_FilmGrainIntensity = true; S.FilmGrainIntensity = 0.12f;
		S.bOverride_SceneFringeIntensity = true; S.SceneFringeIntensity = float(0.35 + 2.6 * FMath::Exp(-FMath::Square((T - 17.8) * 1.6)));
		S.bOverride_MotionBlurAmount = true; S.MotionBlurAmount = 0.35f;
		S.bOverride_ColorContrast = true; S.ColorContrast = FVector4(1.06, 1.06, 1.06, 1.0);
		PMFlash(S, FLinearColor(1.f, 0.72f, 0.45f), FMath::Exp(-T * 1.9));
		PMFlash(S, FLinearColor(1.f, 0.80f, 0.55f), FMath::Square(FMath::SmoothStep(28.0, 30.0, T)));
	}
	virtual FString Stats() const override { return FString::Printf(TEXT("艦 %d / 小型機と光の尾 各%s / フラクタル レイマーチング %d 歩"), FPMBeyond::Ships, *FString::FormatAsNumber(Swarm), March); }
};

TSharedPtr<FPMScene> MakeBeyondScene() { return MakeShared<FBeyondScene>(); }
