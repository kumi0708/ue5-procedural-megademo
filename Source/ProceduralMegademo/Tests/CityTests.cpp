#include "Misc/AutomationTest.h"
#include "Scenes/City.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPMCityTest, "Megademo.Civilization.City", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FPMCityTest::RunTest(const FString&)
{
	auto Check = [this](const FString& Name, const FPMMesh& M)
	{
		const FPMMeshReport R = PMGeo::Validate(M);
		TestTrue(FString::Printf(TEXT("%s %d tris: %s"), *Name, M.NumTriangles(), *R.ToString()), R.IsValid() && M.NumTriangles() > 40);
	};
	for (int32 K = 0; K < FPMCity::Kinds; ++K)
	{
		const FPMMesh M = FPMCity::Building(K); const FBox3f B = M.Bounds();
		Check(FString::Printf(TEXT("tower %d"), K), M);
		TestTrue(FString::Printf(TEXT("tower %d fits its lot: %s"), K, *B.ToString()), B.Max.X <= 1700.f && B.Min.X >= -1700.f && B.Max.Y <= 1500.f && B.Min.Y >= -1500.f);
	}
	Check(TEXT("hero"), FPMCity::Hero()); Check(TEXT("car"), FPMCity::Car()); Check(TEXT("lamp"), FPMCity::Lamp());

	int32 OnRoad = 0;
	for (const FPMCity::FLot& L : FPMCity::Lots()) { for (const FPMCity::FRoad& R : FPMCity::Roads())
	{
		const bool bAlongX = R.A.Y == R.B.Y;
		OnRoad += bAlongX ? FMath::Abs(L.Centre.Y - R.A.Y) < R.HalfWidth + 1500.f : FMath::Abs(L.Centre.X - R.A.X) < R.HalfWidth + 1700.f;
	} }
	TestEqual(TEXT("no building stands on a road"), OnRoad, 0);

	const TArray<FPMCity::FCar> Cars = FPMCity::Traffic(1.35f);
	double Nearest = 1e9;
	for (int32 I = 0; I < Cars.Num(); ++I) { for (int32 J = I + 1; J < Cars.Num(); ++J)
	{
		const FPMCity::FCar &A = Cars[I], &B = Cars[J];
		const FVector PA = A.Xform.TransformPosition(FVector(A.Start * A.Length, 0, 0)), PB = B.Xform.TransformPosition(FVector(B.Start * B.Length, 0, 0));
		if (A.Xform.Equals(B.Xform)) { TestTrue(TEXT("one speed per lane"), A.Speed == B.Speed); const double D = FMath::Abs(A.Start - B.Start) * A.Length; Nearest = FMath::Min(Nearest, FMath::Min(D, A.Length - D)); }
		else if (!A.Speed && !B.Speed) { Nearest = FMath::Min(Nearest, (PA - PB).Size()); }
	} }
	TestTrue(FString::Printf(TEXT("cars keep %.0f cm apart"), Nearest), Nearest > 520.0);

	double Jump = 0; FVector Last = FPMCity::Camera(0).Position, Step(0); bool bClear = true;
	for (double T = 0.05; T < 30.0; T += 0.05)
	{
		const FVector P = FPMCity::Camera(T).Position, S = P - Last;
		if (T > 0.08) { Jump = FMath::Max(Jump, (S - Step).Size()); }
		bClear &= FPMCity::PushOut(P).Equals(P) && P.Z > 150.0 && FMath::Abs(P.Y) < 250.0;
		Last = P; Step = S;
	}
	TestTrue(TEXT("camera stays over the median, clear of buildings and lanes"), bClear);
	TestTrue(FString::Printf(TEXT("camera motion is smooth: %.0f cm change per step"), Jump), Jump < 60.0);
	int32 InTheWay = 0; for (const FPMCity::FSign& S : FPMCity::Signs()) { InTheWay += FMath::Abs(S.Xform.GetLocation().Y) - S.Size.X * 50.f < 1350.f && S.Xform.Rotator().Yaw == 0.0; }
	TestEqual(TEXT("signs hang over the pavement only"), InTheWay, 0);
	return true;
}
#endif
