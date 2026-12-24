#include "Misc/AutomationTest.h"
#include "Scenes/Generation.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPMGenerationTest, "Megademo.Generation.Lines", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FPMGenerationTest::RunTest(const FString&)
{
	TestEqual(TEXT("starts at zero"), FPMGeneration::Progress(0.0), 0.f); TestEqual(TEXT("ends at five"), FPMGeneration::Progress(FPMGeneration::Length), 5.f, 1e-4f);
	float Last = -1.f; bool bRises = true; for (double T = 0.0; T <= FPMGeneration::Length; T += 0.05) { const float Q = FPMGeneration::Progress(T); bRises &= Q > Last; Last = Q; }
	TestTrue(TEXT("progress only rises"), bRises);
	for (int32 K = 0; K < 2; ++K)
	{
		const FPMMesh M = FPMGeneration::Source(K); const FBox3f Box = M.Bounds().ExpandBy(1.f); const float S = FPMGeneration::Span(K, M.Bounds());
		const auto Curves = FPMGeneration::Sections(M, K), Wire = FPMGeneration::Edges(M, K, 60000);
		TestTrue(FString::Printf(TEXT("%d: %d curve segments"), K, Curves.Num()), Curves.Num() > 1000);
		TestTrue(FString::Printf(TEXT("%d: %d edges"), K, Wire.Num()), Wire.Num() > 1000 && Wire.Num() <= 60000);
		TSet<int32> Levels; int32 Off = 0;
		for (const auto& L : Curves) { Levels.Add(FMath::RoundToInt(L.Along * FPMGeneration::Kind(K).Sections - 0.37f)); Off += !Box.IsInside(L.A) || !Box.IsInside(L.B) || FMath::Abs(FPMGeneration::Along(L.A, K, S) - L.Along) > 1e-3f; }
		for (const auto& L : Wire) { Off += !Box.IsInside(L.A) || !Box.IsInside(L.B) || L.Phase < 0.f || L.Phase >= 1.f; }
		TestEqual(FString::Printf(TEXT("%d: every section exists"), K), Levels.Num(), int32(FPMGeneration::Kind(K).Sections));
		TestEqual(FString::Printf(TEXT("%d: lines lie on the shape"), K), Off, 0);
	}
	return true;
}
#endif
