#include "Misc/AutomationTest.h"
#include "Scenes/Collapse.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPMCollapseTest, "Megademo.Collapse.Fracture", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FPMCollapseTest::RunTest(const FString&)
{
	for (int32 K : { 0, 3, 6, 11 })
	{
		TArray<int32> Ends; const FPMMesh Whole = FPMCity::Building(K, &Ends); const FPMCollapse::FFracture F = FPMCollapse::Fracture(K);
		const FPMMeshReport R = PMGeo::Validate(F.Mesh);
		TestTrue(FString::Printf(TEXT("tower %d: %d pieces, %d tris, %s"), K, F.Pieces.Num(), F.Mesh.NumTriangles(), *R.ToString()), R.IsValid() && F.Pieces.Num() > 12);
		// Cutting must neither lose nor invent volume, otherwise faces are missing or turned.
		const double A = Whole.SignedVolume(), B = F.Mesh.SignedVolume();
		TestTrue(FString::Printf(TEXT("tower %d keeps its volume: %.4g and %.4g"), K, A, B), FMath::Abs(A - B) < A * 0.004);
		TestTrue(TEXT("one id per vertex"), F.Ids.Num() == F.Mesh.NumVertices());
	}
	TestTrue(TEXT("time starts at zero"), FPMCollapse::SimTime(0) == 0.f);
	float Last = 0.f, Slowest = 1.f; for (double T = 0.02; T < 30.0; T += 0.02) { const float S = FPMCollapse::SimTime(T); Slowest = FMath::Min(Slowest, (S - Last) / 0.02f); TestTrue(TEXT("time never jumps"), S > Last && S - Last < 0.021f); Last = S; }
	TestTrue(FString::Printf(TEXT("slow motion reaches %.2f, ends at %.1f s"), Slowest, Last), Slowest < 0.3f && Last < FPMCollapse::Seconds);
	// The chapter begins where the last one ends.
	const FPMCameraPose A = FPMCity::Camera(30), B = FPMCollapse::Camera(0); const FVector Va = (FPMCity::Camera(30).Position - FPMCity::Camera(29.9).Position) * 10, Vb = (FPMCollapse::Camera(0.1).Position - B.Position) * 10;
	TestTrue(FString::Printf(TEXT("camera joins: %s to %s, speed %s to %s"), *A.Position.ToCompactString(), *B.Position.ToCompactString(), *Va.ToCompactString(), *Vb.ToCompactString()), (A.Position - B.Position).Size() < 250.0 && (Va - Vb).Size() < 1500.0);
	double Jump = 0; FVector P0 = B.Position, S0(0); for (double T = 0.05; T < 30.0; T += 0.05) { const FVector P = FPMCollapse::Camera(T).Position, S = P - P0; if (T > 0.08) { Jump = FMath::Max(Jump, (S - S0).Size()); } P0 = P; S0 = S; }
	TestTrue(FString::Printf(TEXT("camera motion is smooth: %.0f cm change per step"), Jump), Jump < 60.0);
	return true;
}
#endif
