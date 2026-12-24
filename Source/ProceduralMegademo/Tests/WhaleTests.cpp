#include "Misc/AutomationTest.h"
#include "Geometry/Whale.h"

#if WITH_DEV_AUTOMATION_TESTS
#define PM_TEST(Class, Name) IMPLEMENT_SIMPLE_AUTOMATION_TEST(Class, "Megademo." Name, EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

PM_TEST(FPMWhaleMeshTest, "Whale.Mesh")
bool FPMWhaleMeshTest::RunTest(const FString&)
{
	const FPMWhale Whale{ FPMWhaleParams() };
	auto Check = [this](const TCHAR* Name, const FPMMesh& M)
	{
		const FPMMeshReport R = PMGeo::Validate(M);
		TestTrue(FString::Printf(TEXT("%s valid: %s"), Name, *R.ToString()), R.IsValid());
		TestEqual(FString::Printf(TEXT("%s watertight"), Name), R.OpenEdges, 0);
		TestTrue(FString::Printf(TEXT("%s outward"), Name), M.SignedVolume() > 0);
		AddInfo(FString::Printf(TEXT("%s: %d vertices, %d triangles, %.2f m3"), Name, M.NumVertices(), M.NumTriangles(), M.SignedVolume() / 1e6));
	};
	Check(TEXT("body"), Whale.BuildBody());
	Check(TEXT("left pectoral"), Whale.BuildPectoral(false));
	Check(TEXT("right pectoral"), Whale.BuildPectoral(true));
	Check(TEXT("flukes"), Whale.BuildFlukes());
	Check(TEXT("dorsal"), Whale.BuildDorsal());
	Check(TEXT("eye"), Whale.BuildEye(true));
	TestEqual(TEXT("deterministic"), Whale.BuildAll().Hash(), Whale.BuildAll().Hash());
	const FVector3f L = Whale.BuildPectoral(false).Bounds().GetCenter(), R = Whale.BuildPectoral(true).Bounds().GetCenter();
	TestTrue(TEXT("flippers mirror"), FMath::IsNearlyEqual(L.Y, -R.Y, 0.5f) && FMath::IsNearlyEqual(L.X, R.X, 0.5f));
	return true;
}

PM_TEST(FPMWhaleSwimTest, "Whale.Swim")
bool FPMWhaleSwimTest::RunTest(const FString&)
{
	const FPMWhaleParams Params;
	const FPMMesh M = FPMWhale(Params).BuildAll();
	const auto Samples = PMGeo::SampleSurface(M, 5000, 3);
	float MaxMove = 0.f, MaxStep = 0.f, TailRange[2] = { 1e9f, -1e9f };
	bool bFinite = true;
	for (float T = 0.f; T < 30.f; T += 0.5f)
	{
		for (const FPMSurfaceSample& S : Samples)
		{
			const FVector3f A = FPMWhale::Deform(S.Position, S.Color, T, Params.Length);
			const FVector3f B = FPMWhale::Deform(S.Position, S.Color, T + 1.f / 60.f, Params.Length);
			bFinite &= !A.ContainsNaN();
			MaxMove = FMath::Max(MaxMove, (A - S.Position).Size());
			MaxStep = FMath::Max(MaxStep, (A - B).Size());
			if (S.Color.R > 0.9f) { TailRange[0] = FMath::Min(TailRange[0], A.Z); TailRange[1] = FMath::Max(TailRange[1], A.Z); }
		}
	}
	TestTrue(TEXT("finite"), bFinite);
	TestTrue(FString::Printf(TEXT("bounded deformation %.1f cm"), MaxMove), MaxMove > 50.f && MaxMove < Params.Length * 0.2f);
	TestTrue(FString::Printf(TEXT("continuous motion %.2f cm per frame"), MaxStep), MaxStep < 12.f);
	TestTrue(FString::Printf(TEXT("tail stroke %.0f cm"), TailRange[1] - TailRange[0]), TailRange[1] - TailRange[0] > 150.f);
	return true;
}
#endif

#if WITH_DEV_AUTOMATION_TESTS
#include "Scenes/Fish.h"
PM_TEST(FPMFishTest, "Life.Fish")
bool FPMFishTest::RunTest(const FString&)
{
	FRandomStream R(99);
	int32 Inside = 0, Total = 0; bool bFinite = true; float MaxStep = 0.f;
	for (int32 I = 0; I < 7000; ++I)
	{
		const FVector4f S(R.FRand(), R.FRand(), R.FRand(), R.FRand());
		for (float T = 0.f; T < 30.f; T += 3.f, ++Total)
		{
			const FVector3f P = FPMFish::Position(S, T, FVector3f::ZeroVector);
			bFinite &= !P.ContainsNaN();
			MaxStep = FMath::Max(MaxStep, (FPMFish::Position(S, T + 1.f / 60.f, FVector3f::ZeroVector) - P).Size());
			Inside += FMath::Square(P.X / 700.f) + FMath::Square(P.Y / 180.f) + FMath::Square(P.Z / 170.f) < 1.f;
		}
	}
	TestTrue(TEXT("finite"), bFinite);
	TestEqual(TEXT("fish inside the whale"), Inside, 0);
	TestTrue(FString::Printf(TEXT("smooth motion %.1f cm per frame"), MaxStep), MaxStep < 25.f);
	return true;
}
#endif
