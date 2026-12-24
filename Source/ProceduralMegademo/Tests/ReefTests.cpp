#include "Misc/AutomationTest.h"
#include "Scenes/Reef.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPMReefTest, "Megademo.Life.Reef", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FPMReefTest::RunTest(const FString&)
{
	auto Check = [this](const TCHAR* Name, const FPMMesh& M, bool bClosed)
	{
		const FPMMeshReport R = PMGeo::Validate(M);
		TestTrue(FString::Printf(TEXT("%s %d tris: %s"), Name, M.NumTriangles(), *R.ToString()), R.IsValid() && M.NumTriangles() > 100 && (!bClosed || R.OpenEdges == 0));
	};
	for (int32 I = 0; I < FPMReef::RockShapes; ++I) { Check(TEXT("rock"), FPMReef::RockMesh(I), true); }
	Check(TEXT("staghorn"), FPMReef::CoralMesh(FPMReef::Stag), true);
	Check(TEXT("fan"), FPMReef::CoralMesh(FPMReef::Fan), true);
	Check(TEXT("sponge"), FPMReef::CoralMesh(FPMReef::Sponge), true);
	Check(TEXT("kelp"), FPMReef::KelpMesh(), false);
	for (int32 K = 0; K < FPMReef::KindCount; ++K)
	{
		float Worst = 0.f;
		for (const FPMReef::FItem& I : FPMReef::Place(FPMReef::EKind(K), 300)) { const FVector P = I.Xform.GetLocation(); Worst = FMath::Max(Worst, float(P.Z) - FPMReef::Height(P.X, P.Y)); }
		TestTrue(FString::Printf(TEXT("kind %d stands on the ground, not above it (%.1f)"), K, Worst), Worst <= 0.f);
	}
	return true;
}
#endif
