#include "Misc/AutomationTest.h"
#include "Core/DemoClock.h"
#include "Geometry/PMMesh.h"

#if WITH_DEV_AUTOMATION_TESTS
#define PM_TEST(Class, Name) IMPLEMENT_SIMPLE_AUTOMATION_TEST(Class, "Megademo." Name, EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

PM_TEST(FPMClockTest, "Core.Clock")
bool FPMClockTest::RunTest(const FString&)
{
	double Prev = 0.0;
	for (const FPMChapterInfo& C : FDemoClock::Chapters())
	{
		TestEqual(TEXT("chapters are contiguous"), C.Start, Prev);
		TestTrue(TEXT("start belongs to chapter"), FDemoClock::ChapterAt(C.Start) == C.Id);
		TestTrue(TEXT("end is exclusive"), FDemoClock::ChapterAt(C.End - 1e-6) == C.Id);
		Prev = C.End;
	}
	TestEqual(TEXT("chapters fill the demo"), Prev, FDemoClock::Duration);
	FDemoClock Clock;
	Clock.Tick(2.0);
	Clock.SetPaused(true);
	Clock.Tick(5.0);
	TestEqual(TEXT("paused"), Clock.GetTime(), 2.0);
	Clock.SetPaused(false);
	Clock.SetRate(0.25);
	Clock.Tick(4.0);
	TestEqual(TEXT("slow motion"), Clock.GetTime(), 3.0);
	Clock.Seek(-5.0);
	TestEqual(TEXT("seek clamps low"), Clock.GetTime(), 0.0);
	Clock.Seek(1e9);
	TestTrue(TEXT("seek clamps high"), Clock.IsFinished());
	TestEqual(TEXT("seek serial"), Clock.GetSeekSerial(), 2u);
	return true;
}

PM_TEST(FPMShapesTest, "Geometry.Shapes")
bool FPMShapesTest::RunTest(const FString&)
{
	auto Check = [this](const TCHAR* Name, const FPMMesh& M, bool bClosed)
	{
		const FPMMeshReport R = PMGeo::Validate(M);
		TestTrue(FString::Printf(TEXT("%s valid: %s"), Name, *R.ToString()), R.IsValid() && R.FlippedNormals == 0 && M.NumTriangles() > 0);
		if (bClosed)
		{
			TestEqual(FString::Printf(TEXT("%s open edges"), Name), R.OpenEdges, 0);
			TestTrue(FString::Printf(TEXT("%s faces outward"), Name), M.SignedVolume() > 0);
		}
	};
	const FVector2f Square[] = { {0,0}, {100,0}, {100,100}, {0,100} };
	const FPMMesh Box = PMGeo::Extrude(Square, 50);
	Check(TEXT("extrude"), Box, true);
	TestTrue(TEXT("extrude volume"), FMath::IsNearlyEqual(Box.SignedVolume(), 500000.0, 1.0));
	const FVector2f Profile[] = { {0,0}, {50,20}, {40,90}, {0,120} };
	Check(TEXT("revolve"), PMGeo::Revolve(Profile, 32), true);
	TArray<FVector3f> Path; TArray<float> Radii;
	for (int32 I = 0; I < 40; ++I) { const float A = I * 0.2f; Path.Add(FVector3f(FMath::Cos(A) * 200, FMath::Sin(A) * 200, I * 15.f)); Radii.Add(20.f); }
	Check(TEXT("sweep"), PMGeo::Sweep(Path, Radii, 12), true);
	Check(TEXT("terrain"), PMGeo::Terrain(64, 1000, [](float X, float Y) { return 100.f * PMGeo::Fbm(FVector3f(X, Y, 0) * 0.005f, 5, 7); }), false);
	const FPMMesh Ball = PMGeo::FromSDF(FBox3f(FVector3f(-120), FVector3f(120)), 32, [](const FVector3f& P) { return P.Size() - 100.f; });
	Check(TEXT("sdf"), Ball, true);
	TestTrue(TEXT("sdf volume"), FMath::IsNearlyEqual(Ball.SignedVolume(), 4.0 / 3.0 * PI * 1e6, 6e4));
	return true;
}

PM_TEST(FPMSamplingTest, "Geometry.Sampling")
bool FPMSamplingTest::RunTest(const FString&)
{
	const FVector2f Slab[] = { {0,0}, {300,0}, {300,100}, {0,100} };
	const FPMMesh M = PMGeo::Extrude(Slab, 100);
	const auto A = PMGeo::SampleSurface(M, 20000, 11), B = PMGeo::SampleSurface(M, 20000, 11);
	TestEqual(TEXT("count"), A.Num(), 20000);
	int32 End = 0; bool bSame = true;
	for (int32 I = 0; I < A.Num(); ++I) { bSame &= A[I].Position == B[I].Position; End += FMath::Abs(A[I].Normal.X) > 0.9f; }
	TestTrue(TEXT("same seed, same samples"), bSame);
	// Two 100x100 ends out of 140000 total area.
	TestTrue(FString::Printf(TEXT("area weighting: %d"), End), FMath::Abs(End / 20000.0 - 20000.0 / 140000.0) < 0.01);
	return true;
}
#endif
