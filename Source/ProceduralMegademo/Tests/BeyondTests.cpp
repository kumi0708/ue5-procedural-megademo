#include "Misc/AutomationTest.h"
#include "Scenes/Beyond.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPMBeyondTest, "Megademo.Beyond.Fleet", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FPMBeyondTest::RunTest(const FString&)
{
	TArray<FVector2f> Ids;
	const TPair<const TCHAR*, FPMMesh> All[] = { { TEXT("ship"), FPMBeyond::Ship() }, { TEXT("gate"), FPMBeyond::Gate(false) }, { TEXT("inner gate"), FPMBeyond::Gate(true) }, { TEXT("fighter"), FPMBeyond::Fighter() }, { TEXT("plumes"), FPMBeyond::Plumes(Ids) } };
	for (const auto& M : All) { const FPMMeshReport R = PMGeo::Validate(M.Value); TestTrue(FString::Printf(TEXT("%s: %d tris, %s"), M.Key, M.Value.NumTriangles(), *R.ToString()), R.IsValid() && M.Value.SignedVolume() > 0); }
	TestEqual(TEXT("one id per plume vertex"), Ids.Num(), All[4].Value.NumVertices());
	double Seam = 0; for (int32 J = 0; J <= 128; ++J) { Seam = FMath::Max(Seam, double((All[1].Value.Positions[J] - All[1].Value.Positions[1536 * 129 + J]).Size())); }
	TestTrue(FString::Printf(TEXT("ring seam is shut: %.1f cm"), Seam), Seam < 3.0);
	// Behind the gate the camera must stay in the corridor, and it never flies through the big ship.
	double Widest = 0, Jump = 0, Closest = 1e9, Escort = 1e9; FVector P0 = FPMBeyond::Camera(0).Position, S0(0);
	for (double T = 0.05; T < 30.0; T += 0.05)
	{
		const FVector P = FPMBeyond::Camera(T).Position, S = P - P0; const FVector2D L = FPMBeyond::Lane(P.X);
		if (P.X > 24000) { Widest = FMath::Max(Widest, FVector2D(P.Y - L.X, P.Z - L.Y).Size()); }
		if (T > 0.08) { Jump = FMath::Max(Jump, (S - S0).Size()); }
		const FVector O = FPMBeyond::Ship(0, T).InverseTransformPosition(P); if (FMath::Abs(O.X) < 15000) { Closest = FMath::Min(Closest, FMath::Max(FMath::Abs(O.Y) / 4800.0, FMath::Abs(O.Z) / 2600.0)); }
		for (int32 I = 1; I < FPMBeyond::Ships; ++I)
		{
			const FTransform X = FPMBeyond::Ship(I, T); const FVector Q = X.InverseTransformPosition(P); const double Out = FMath::Max3(FMath::Abs(Q.X) - 15000.0, FMath::Abs(Q.Y) - 4800.0, FMath::Abs(Q.Z) - 3600.0) * X.GetScale3D().X;
			Escort = FMath::Min(Escort, Out);
		}
		P0 = P; S0 = S;
	}
	TestTrue(FString::Printf(TEXT("camera keeps to the corridor: %.0f"), Widest), Widest < 6800.0);
	TestTrue(FString::Printf(TEXT("camera motion is smooth: %.0f cm change per step"), Jump), Jump < 60.0);
	TestTrue(FString::Printf(TEXT("camera stays outside the hull: %.2f"), Closest), Closest > 1.0);
	TestTrue(FString::Printf(TEXT("camera keeps clear of the escorts: %.0f cm"), Escort), Escort > 800.0);
	return true;
}
#endif
