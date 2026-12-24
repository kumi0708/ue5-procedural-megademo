#include "Misc/AutomationTest.h"
#include "Scenes/Land.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPMLandTest, "Megademo.Genesis.Land", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FPMLandTest::RunTest(const FString&)
{
	auto Check = [this](const TCHAR* Name, const FPMMesh& M)
	{
		const FPMMeshReport R = PMGeo::Validate(M);
		TestTrue(FString::Printf(TEXT("%s %d tris: %s"), Name, M.NumTriangles(), *R.ToString()), R.IsValid() && M.NumTriangles() > 1000);
	};
	Check(TEXT("ground"), FPMLand::Ground(128));
	Check(TEXT("broadleaf"), FPMLand::Tree(FPMLand::Broadleaf));
	Check(TEXT("conifer"), FPMLand::Tree(FPMLand::Conifer));
	float Top = 0.f;
	for (int32 I = 0; I < 40000; ++I) { Top = FMath::Max(Top, FPMLand::Height((I % 200 - 100) * 1900.f, (I / 200 - 100) * 1900.f)); }
	TestTrue(FString::Printf(TEXT("peaks are mountains: %.0f m"), Top / 100), Top > 35000.f && Top < 90000.f);

	double Low = 1e9, Jump = 0.0, When = 0.0; FVector Last = FPMLand::Camera(FPMLand::Arrive).Position, LastStep(0);
	for (double T = FPMLand::Arrive + 0.05; T < 30.0; T += 0.05)
	{
		const FVector P = FPMLand::Camera(T).Position, Step = P - Last;
		const double Clear = P.Z - FPMLand::Height(P.X, P.Y) * FPMLand::Rise(T);
		if (Clear < Low) { Low = Clear; When = T; }
		if (T > FPMLand::Arrive + 0.2) { Jump = FMath::Max(Jump, (Step - LastStep).Size()); }
		Last = P; LastStep = Step;
	}
	TestTrue(FString::Printf(TEXT("camera clears the ground by %.1f m (t = %.1f)"), Low / 100, When), Low > 500.0);
	TestTrue(FString::Printf(TEXT("camera motion is smooth: %.0f cm change per step"), Jump), Jump < 150.0);
	TestTrue(TEXT("ends under water"), Last.Z < -500.0);
	for (int32 K = 0; K < FPMLand::TreeKinds; ++K)
	{
		const TArray<FPMLand::FItem> Items = FPMLand::Place(FPMLand::ETree(K), 2000);
		int32 Bad = 0;
		for (const FPMLand::FItem& I : Items) { const FVector P = I.Xform.GetLocation(); Bad += FMath::Abs(P.Z - FPMLand::Height(P.X, P.Y)) > 1.0 || P.Z < 150.0 || FMath::Abs(P.Y * 0.01 - FPMLand::ValleyY(float(P.X * 0.01))) < 18.9; }
		TestTrue(FString::Printf(TEXT("kind %d: %d trees, %d misplaced"), K, Items.Num(), Bad), Items.Num() == 2000 && !Bad);
	}
	return true;
}
#endif
