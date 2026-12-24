#include "Scenes/Generation.h"
#include "Scenes/SceneKit.h"
#include "Components/DirectionalLightComponent.h"

/** The workshop: one shape of the show is built up again in front of the viewer, step by step. */
class FGenerationScene final : public FPMScene
{
	const int32 K;
	TArray<UStaticMeshComponent*> Shape, Lines; UStaticMeshComponent *Inner = nullptr, *Floor = nullptr, *Points = nullptr, *Sky = nullptr;
	double Now = 0.0;

	static int32 Count(const UStaticMeshComponent* C) { return C && C->GetStaticMesh() ? C->GetStaticMesh()->GetNumTriangles(0) : 0; }

public:
	explicit FGenerationScene(int32 Kind) : K(FMath::Clamp(Kind, 0, FPMGeneration::Kinds - 1)) {}
	virtual void Build(APMDirector& D) override
	{
		const FPMGeneration::FKind& G = FPMGeneration::Kind(K); const FTransform At(FQuat::Identity, FVector(0, 0, G.Lift), FVector(G.Size));
		auto Paint = [](UStaticMeshComponent* C, const TCHAR* Name) { C->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Generated/Materials/%s.%s"), Name, Name))); };
		Sky = PMPlace(D, TEXT("SM_BeyondSky"), false); Sky->SetWorldScale3D(FVector(300)); Paint(Sky, TEXT("M_ForgeSky"));
		Floor = PMPlace(D, TEXT("SM_ForgeFloor"), false); Floor->SetWorldLocation(FVector(0, 0, G.Floor));
		Shape.Add(PMPlace(D, G.Mesh, true));
		if (K == 3) { Inner = PMPlace(D, TEXT("SM_GateInner"), true); Shape.Add(Inner); }
		float Span = 1400.f;
		if (const UStaticMesh* M = Shape[0]->GetStaticMesh()) { Span = FPMGeneration::Span(K, FBox3f(M->GetBoundingBox())); }
		for (UStaticMeshComponent* C : Shape) { Paint(C, K == 0 ? TEXT("M_ForgeWhale") : TEXT("M_Forge")); }
		Lines.Add(PMPlace(D, *FString::Printf(TEXT("SM_GenCurves%d"), K), false)); Lines.Add(PMPlace(D, *FString::Printf(TEXT("SM_GenWire%d"), K), false));
		Points = PMPlace(D, *FString::Printf(TEXT("SM_GenPoints%d"), K), false);
		TArray<UStaticMeshComponent*> All = Shape; All.Append(Lines); All.Add(Points);
		for (UStaticMeshComponent* C : All) { C->SetWorldTransform(At); C->SetCustomPrimitiveDataFloat(1, float(K)); C->SetCustomPrimitiveDataFloat(2, Span); }

		auto Light = [&D](const TCHAR* Name, const FRotator& R, const FLinearColor& C, float Power, bool bShadow)
		{
			auto* L = D.Spawn<UDirectionalLightComponent>(Name); L->SetIntensity(Power); L->SetLightColor(C); L->SetWorldRotation(R); L->SetCastShadows(bShadow); L->ForwardShadingPriority = bShadow ? 1 : 0; L->RegisterComponent();
		};
		Light(TEXT("Key"), FRotator(-48, -140, 0), FLinearColor(1.f, 0.93f, 0.84f), 4.2f, true);
		Light(TEXT("Fill"), FRotator(-14, 20, 0), FLinearColor(0.30f, 0.52f, 0.85f), 1.5f, false);
		Light(TEXT("Rim"), FRotator(12, 95, 0), FLinearColor(0.45f, 0.70f, 1.f), 1.6f, false);
	}
	virtual void Update(APMDirector& D, double T, double) override
	{
		Now = T;
		const FPMGeneration::FKind& G = FPMGeneration::Kind(K); const float Q = FPMGeneration::Progress(T); const double Move = FMath::Max(0.0, T - FPMGeneration::Starts()[4]), Ease = FMath::SmoothStep(0.0, 2.0, Move);
		// The ship rolls gently, the inner ring turns, the whale swims in its own shader.
		const FRotator Turn = K == 2 ? FRotator(1.8 * FMath::Sin(Move * 0.9) * Ease, 0, 5.0 * FMath::Sin(Move * 0.7) * Ease) : FRotator::ZeroRotator;
		TArray<UStaticMeshComponent*, TInlineAllocator<8>> All; All.Append(Shape); All.Append(Lines); All.Add(Points);
		for (UStaticMeshComponent* C : All) { C->SetWorldTransform(FTransform(C == Inner ? FRotator(0, 0, 22.0 * Move * Ease) : Turn, FVector(0, 0, G.Lift), FVector(G.Size))); C->SetCustomPrimitiveDataFloat(0, Q); }
		Floor->SetCustomPrimitiveDataFloat(0, Q);
		for (UStaticMeshComponent* C : Shape) { C->SetVisibility(Q > 2.f && Q < 4.96f); }
		Lines[0]->SetVisibility(Q < 2.95f); Lines[1]->SetVisibility(Q > 1.f && Q < 4.05f); Points->SetVisibility(Q > 4.f);
		Sky->SetWorldLocation(D.GetCameraLocation());
		D.SetMaterialState(float(Move), FVector::ZeroVector, 0.f);
	}
	virtual void Release(APMDirector&) override { Shape.Reset(); Lines.Reset(); Inner = Floor = Points = Sky = nullptr; }
	virtual FPMCameraPose Camera(double T) const override
	{
		// One calm turn in thirty seconds, a little closer while the details appear.
		const FPMGeneration::FKind& G = FPMGeneration::Kind(K); const double A = 0.62 + (K == 3 ? 0.55 * FMath::Sin(T * 2.0 * PI / FPMGeneration::Length) - 0.3 : T * 2.0 * PI / FPMGeneration::Length);
		const double R = G.Distance * (1.0 - 0.05 * FMath::Exp(-FMath::Square((T - 15.0) / 5.0)));
		const FVector Dir(FMath::Cos(A) * 0.97, FMath::Sin(A) * 0.97, K == 1 ? 0.10 : 0.24);
		FPMCameraPose C; C.Position = Dir * R; C.Target = FVector(-FMath::Sin(A), FMath::Cos(A), 0) * 0.095 * R + FVector(0, 0, K == 0 ? -0.03 * R : 0.0); C.Fov = 50.f;
		return C;
	}
	virtual FVector ClampFree(const FVector& P) const override { FVector Q = P.GetClampedToMaxSize(6000.0); Q.Z = FMath::Max(Q.Z, double(FPMGeneration::Kind(K).Floor) + 40.0); return Q; }
	virtual void Grade(FPostProcessSettings& S, double) const override
	{
		PMManualExposure(S, 0.5f);
		S.bOverride_DynamicGlobalIlluminationMethod = true; S.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::None;
		S.bOverride_ReflectionMethod = true; S.ReflectionMethod = EReflectionMethod::None;
		S.bOverride_BloomIntensity = true; S.BloomIntensity = 0.7f;
		S.bOverride_VignetteIntensity = true; S.VignetteIntensity = 0.45f;
		S.bOverride_MotionBlurAmount = true; S.MotionBlurAmount = 0.f;
	}
	virtual FString Stats() const override { return FString::Printf(TEXT("線 %s 本 / 三角形 %s / 点 %s"), *FString::FormatAsNumber((Count(Lines[0]) + Count(Lines[1])) / 2), *FString::FormatAsNumber(Count(Shape[0])), *FString::FormatAsNumber(Count(Points) / 2)); }
	virtual FString Caption() const override
	{
		auto N = [](int32 V) { return FString::FormatAsNumber(V); };
		static const TCHAR* Skins[] = { TEXT("腹の濃淡、傷、フジツボを\nノイズの重ね合わせだけで描きます。"), TEXT("窓、ブラインド、外壁の汚れを\n座標から計算して描きます。"), TEXT("装甲の色、汚れ、溝の発光を\n座標から計算して描きます。"), TEXT("装甲の色、汚れ、溝の発光を\n座標から計算して描きます。") };
		static const TCHAR* Moves[] = { TEXT("泳ぐ動きは時刻だけで決まる変形です。"), TEXT("階ごとに違う割合で、窓に灯がともります。"), TEXT("航行灯が船首から船尾へ流れます。"), TEXT("内側の輪が回り、溝を光が走ります。") };
		int32 Solid = 0; for (const UStaticMeshComponent* C : Shape) { Solid += Count(C); }
		switch (FPMGeneration::StageAt(Now))
		{
		case 0: return FString::Printf(TEXT("断面曲線\n形を %d か所で切った輪郭です。\n%s 本の線分でできています。"), FPMGeneration::Kind(K).Sections, *N(Count(Lines[0]) / 2));
		case 1: return FString::Printf(TEXT("ワイヤーフレーム\n輪郭の間を %s 本の辺でつなぎます。%s"), *N(Count(Lines[1]) / 2), K >= 2 ? TEXT("\n(見やすいよう粗くしています)") : TEXT(""));
		case 2: return FString::Printf(TEXT("メッシュ\n%s 枚の三角形で面を張ります。"), *N(Solid));
		case 3: return FString(TEXT("マテリアル\n")) + Skins[K];
		default: return FString::Printf(TEXT("アニメーション\n%s\n最後は %s 個の点に戻ります。"), Moves[K], *N(Count(Points) / 2));
		}
	}
};

TSharedPtr<FPMScene> MakeGenerationScene(int32 Kind) { return MakeShared<FGenerationScene>(Kind); }
