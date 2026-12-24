#include "Misc/AutomationTest.h"
#include "Core/DemoClock.h"
#include "Scenes/Return.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPMReturnTest, "Megademo.Return.Circle", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FPMReturnTest::RunTest(const FString&)
{
	// The last picture is the first one: same place, same view as the Origin chapter.
	const TSharedPtr<FPMScene> First = MakeOriginScene();
	const FPMCameraPose A = FPMReturn::Camera(10.0), B = First->Camera(0.0);
	TestTrue(FString::Printf(TEXT("ends where the show begins: %.1f cm"), (A.Position - B.Position).Size()), (A.Position - B.Position).Size() < 1.0);
	TestEqual(TEXT("same lens"), A.Fov, B.Fov, 0.01f); TestEqual(TEXT("same roll"), A.Roll, B.Roll, 0.01f);
	TSet<int32> Kinds; for (const auto& P : FPMReturn::Parts()) { Kinds.Add(P.Kind); }
	TestEqual(TEXT("six memories"), Kinds.Num(), 6);
	// Neighbours on the orbit never touch, and the camera never flies through one of them while they are solid.
	double Gap = 1e9, Near = 1e9;
	for (double T = 0.0; T < 5.4; T += 0.1) { for (int32 I = 0; I < 6; ++I) { const FVector P = FPMReturn::Orbit(I, T).GetLocation(); Gap = FMath::Min(Gap, (P - FPMReturn::Orbit((I + 1) % 6, T).GetLocation()).Size()); Near = FMath::Min(Near, (P - FPMReturn::Camera(T).Position).Size()); } }
	TestTrue(FString::Printf(TEXT("shapes keep apart: %.0f cm"), Gap), Gap > 2500.0);
	TestTrue(FString::Printf(TEXT("camera keeps its distance: %.0f cm"), Near), Near > 2500.0);
	// All seven chapters follow each other without a gap.
	double End = 0.0; for (const FPMChapterInfo& C : FDemoClock::Chapters()) { TestEqual(TEXT("no gap"), C.Start, End); End = C.End; } TestEqual(TEXT("180 seconds"), End, FDemoClock::Duration);
	return true;
}
#endif
