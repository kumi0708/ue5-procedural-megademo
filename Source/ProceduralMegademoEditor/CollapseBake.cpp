#include "CollapseBake.h"
#include "Chaos/Defines.h"
#include "Chaos/PBDRigidsEvolutionGBF.h"
#include "Chaos/PBDRigidsSOAs.h"
#include "Chaos/ParticleHandle.h"
#include "Chaos/Convex.h"
#include "Chaos/Box.h"
#include "Chaos/CollisionFilterData.h"
#include "Misc/Crc.h"
#include "Chaos/Framework/Parallel.h"

DEFINE_LOG_CATEGORY_STATIC(LogPMBake, Log, All);

namespace
{
struct FBody
{
	TArray<Chaos::FConvex::FVec3Type> Hull;
	FVector X = FVector::ZeroVector, V = FVector::ZeroVector, W = FVector::ZeroVector;
	FQuat R = FQuat::Identity;
	float Hit = 0.f, Density = 0.4e-3f;
	int32 Car = -1;
	bool bLive = false;
	Chaos::FPBDRigidParticleHandle* P = nullptr;
};
void AddBox(FBody& B, const FVector& Half) { for (int32 I = 0; I < 8; ++I) { B.Hull.Add(Chaos::FConvex::FVec3Type(FVector3f(I & 1 ? Half.X : -Half.X, I & 2 ? Half.Y : -Half.Y, I & 4 ? Half.Z : -Half.Z))); } }
}

void PMBakeCollapse(TConstArrayView<FPMCollapse::FFracture> Kinds, FPMBake& Out, float Seconds)
{
	using namespace Chaos;
	FRandomStream R(20264);
	TArray<FBody> Bodies;
	const TArray<FPMCity::FCar> Cars = FPMCity::Traffic(1.f);
	auto Drive = [&Cars](int32 I, float S) { const FPMCity::FCar& C = Cars[I]; return C.Xform.TransformPosition(FVector(FMath::Frac(C.Start + (30.f + S) * C.Speed / C.Length) * C.Length, 0, 60)); };
	for (int32 I = 0; I < FPMCollapse::GroundCars; ++I)
	{
		FBody& B = Bodies.AddDefaulted_GetRef();
		B.Car = I; B.Density = 1.0e-3f; B.R = Cars[I].Xform.GetRotation(); AddBox(B, FVector(226, 90, 54));
		// The car and the front move towards each other or in the same direction: step to the meeting.
		for (B.Hit = 0.f; B.Hit < 40.f; B.Hit += 1.f / 60.f) { const FVector P = Drive(I, B.Hit); if (B.Hit >= FPMCollapse::Hit(FVector2f(P.X, P.Y))) { break; } }
		B.X = Drive(I, B.Hit);
		B.V = B.R.GetForwardVector() * Cars[I].Speed * 0.6 + FVector(-R.FRandRange(700, 3000), R.FRandRange(-600, 600), R.FRandRange(350, 1500));
		B.W = FVector(R.FRandRange(-3, 3), R.FRandRange(-5, 5), R.FRandRange(-3, 3));
	}
	const TArray<FPMCity::FLot>& Lots = FPMCity::Lots();
	const TArray<FPMCity::FSign> Signs = FPMCity::Signs();
	for (int32 I = 0; I < Signs.Num(); ++I)
	{
		const FPMCity::FLot& L = Lots[Signs[I].Lot]; if (!FPMCollapse::IsFractured(L)) { continue; }
		Out.Signs.Add(I);
		FBody& B = Bodies.AddDefaulted_GetRef(); const FVector Half = Signs[I].Xform.GetScale3D() * 50.0;
		TArray<FConvex::FVec3Type> Box; AddBox(B, Half);
		for (auto& H : B.Hull) { H = FConvex::FVec3Type(FVector3f(Signs[I].Xform.GetRotation().RotateVector(FVector(H)))); }
		B.X = Signs[I].Xform.GetLocation(); B.Density = 0.25e-3f; B.Hit = FPMCollapse::Hit(FVector2f(B.X.X, B.X.Y)) + 0.05f * R.FRand();
		B.V = FVector(-R.FRandRange(300, 1700), -FMath::Sign(B.X.Y) * R.FRandRange(100, 1100), R.FRandRange(0, 700));
		B.W = FVector(R.FRandRange(-2, 2), R.FRandRange(-2, 2), R.FRandRange(-2, 2));
	}
	for (int32 LotId = 0; LotId < Lots.Num(); ++LotId)
	{
		const FPMCity::FLot& L = Lots[LotId]; if (!FPMCollapse::IsFractured(L)) { continue; }
		Out.Lots.Add(LotId); Out.First.Add(Bodies.Num());
		const FTransform Place(FRotator(0, L.Yaw, 0), FVector(L.Centre.X, L.Centre.Y, 0), FVector(1, 1, L.Stretch));
		const float Height = FPMCity::KindHeight(L.Kind) * L.Stretch, Side = FMath::Sign(L.Centre.Y), Lean = R.FRandRange(-0.2f, 1.f), Delay = 0.35f * R.FRand();
		for (const FPMCollapse::FPiece& Piece : Kinds[L.Kind].Pieces)
		{
			FBody& B = Bodies.AddDefaulted_GetRef(); FBox Box(ForceInit); TArray<FVector> World;
			for (const FVector3f& P : Piece.Hull) { World.Add(Place.TransformPosition(FVector(P))); Box += World.Last(); }
			B.X = Box.GetCenter();
			for (const FVector& P : World) { B.Hull.Add(FConvex::FVec3Type(FVector3f((P - B.X) * 0.985))); }
			const float U = FMath::Clamp(float(B.X.Z) / Height, 0.f, 1.f), Low = FMath::Square(1.f - U);
			// The front breaks the lower floors first and pushes them out; the top leans over the street and follows.
			B.Hit = FPMCollapse::Hit(FVector2f(B.X.X, B.X.Y)) + Delay + 0.5f * U + 0.25f * R.FRand();
			const FVector OutDir = FVector(B.X.X - L.Centre.X, B.X.Y - L.Centre.Y, 0).GetSafeNormal();
			B.V = FVector(-900.f * Low - 260.f * U, -Side * (520.f * Lean * U + 500.f * Low * R.FRand()), 0) + OutDir * (700.f * Low * R.FRand() + 160.f * R.FRand());
			B.W = FVector(Side * 0.05f * Lean, -0.03f, 0) + FVector(R.FRandRange(-1, 1), R.FRandRange(-1, 1), R.FRandRange(-1, 1)) * (0.10f + 0.5f * Low);
		}
	}
	Out.Bodies = Bodies.Num();

	FParticleUniqueIndicesMultithreaded Indices;
	FPBDRigidsSOAs Particles(Indices);
	THandleArray<FChaosPhysicsMaterial> Materials;
	FPBDRigidsEvolutionGBF Evolution(Particles, Materials);
	// Evolution.SetIsDeterministic is not exported, so contacts are found on one thread: their order, and so the result, stays the same.
	TGuardValue<bool> OneThread(bDisableCollisionParallelFor, true); Evolution.GetIslandManager().SetIsDeterministic(true);
	TUniquePtr<FChaosPhysicsMaterial> Stone = MakeUnique<FChaosPhysicsMaterial>();
	Stone->Friction = 0.7; Stone->Restitution = 0.06; Stone->SleepingLinearThreshold = 0; Stone->SleepingAngularThreshold = 0; Stone->SleepCounterThreshold = 1000000;
	auto Seat = [&](auto* P)
	{
		P->SetHasBounds(true); P->SetLocalBounds(P->GetGeometry()->BoundingBox());
		P->UpdateWorldSpaceState(FRigidTransform3(P->GetX(), P->GetR()), FVec3(0));
		Evolution.SetPhysicsMaterial(P, MakeSerializable(Stone));
		// A shape without a filter collides with nothing.
		for (const auto& Shape : P->ShapesArray()) { Shape->SetCombinedShapeFilterData(Filter::FCombinedShapeFilterData(Filter::FShapeFilterBuilder::BuildBlockAll(EFilterFlags::SimpleCollision), Filter::FInstanceData())); }
	};
	auto* Ground = Evolution.CreateStaticParticles(1)[0];
	Ground->SetGeometry(MakeImplicitObjectPtr<TBox<FReal, 3>>(FVec3(-300000, -200000, -4000), FVec3(300000, 200000, 0)));
	Ground->SetX(FVec3(0)); Ground->SetR(FRotation3::FromIdentity()); Seat(Ground); Evolution.EnableParticle(Ground);

	auto Wake = [&](FBody& B)
	{
		auto* P = Evolution.CreateDynamicParticles(1)[0];
		FConvex* Shape = new FConvex(B.Hull, FReal(0)); const FImplicitObjectPtr Held(Shape);
		FVector Size = FVector(Shape->BoundingBox().Extents()); double Volume = FMath::Max(double(Shape->GetVolume()), Size.X * Size.Y * Size.Z * 0.1);
		if (Shape->NumVertices() < 4 || Size.GetMin() < 4.0) { Size = Size.ComponentMax(FVector(20)); P->SetGeometry(MakeImplicitObjectPtr<TBox<FReal, 3>>(FVec3(Size * -0.5), FVec3(Size * 0.5))); Volume = Size.X * Size.Y * Size.Z; }
		else { P->SetGeometry(Held); }
		const double M = Volume * B.Density; const FVector I = FVector(Size.Y * Size.Y + Size.Z * Size.Z, Size.X * Size.X + Size.Z * Size.Z, Size.X * Size.X + Size.Y * Size.Y) * M / 12.0;
		P->SetX(FVec3(B.X)); P->SetP(P->GetX()); P->SetR(FRotation3(B.R)); P->SetQ(P->GetR());
		P->SetV(FVec3(B.V)); P->SetW(FVec3(B.W)); P->SetPreV(P->GetV()); P->SetPreW(P->GetW());
		P->SetM(M); P->SetInvM(1.0 / M); P->SetI(TVec3<FRealSingle>(I.X, I.Y, I.Z)); P->SetInvI(TVec3<FRealSingle>(1.0 / I.X, 1.0 / I.Y, 1.0 / I.Z));
		P->SetGravityEnabled(true); P->SetGravityGroupIndex(R.RandHelper(8));
		Seat(P); Evolution.EnableParticle(P);
		B.P = P; B.bLive = true;
	};

	constexpr int32 Sub = 4; const float Dt = 1.f / (FPMCollapse::FrameRate * Sub); const double Began = FPlatformTime::Seconds();
	const int32 Rows = FPMCollapse::Frames;
	Out.Position.SetNumUninitialized(Rows * Out.Bodies); Out.Rotation.SetNumUninitialized(Rows * Out.Bodies * 4);
	for (int32 Row = 0; Row < Rows; ++Row)
	{
		const float Now = Row / FPMCollapse::FrameRate;
		for (int32 I = 0; I < Bodies.Num(); ++I)
		{
			const FBody& B = Bodies[I];
			const FVector X = B.bLive ? FVector(B.P->GetX()) : B.Car >= 0 ? Drive(B.Car, Now) : B.X; const FQuat Q = B.bLive ? FQuat(B.P->GetR()) : B.R;
			Out.Position[Row * Out.Bodies + I] = FVector4f(FVector3f(X), 1.f);
			FFloat16* H = &Out.Rotation[(Row * Out.Bodies + I) * 4]; H[0] = float(Q.X); H[1] = float(Q.Y); H[2] = float(Q.Z); H[3] = float(Q.W);
			if (Now > 10.f) { Out.Fallen += X.Z < -100.0; Out.Highest = FMath::Max(Out.Highest, Now > FPMCollapse::LiftAt + 4.f ? float(X.Z) : 0.f); }
		}
		if (Now > Seconds) { continue; }
		for (int32 K = 0; K < Sub; ++K)
		{
			const float S = Now + K * Dt;
			for (FBody& B : Bodies) { if (!B.bLive && S >= B.Hit) { Wake(B); } }
			// At the end the weight goes out of the ruins: five groups of eight drift up, each at its own pace.
			const float Up = FMath::SmoothStep(0.f, 1.6f, S - FPMCollapse::LiftAt);
			for (int32 G = 0; G < 8; ++G) { Evolution.GetGravityForces().SetAcceleration(FVec3(0, 0, FMath::Lerp(-980.0, G < 5 ? 90.0 + 85.0 * G : -980.0, double(Up))), G); }
			Evolution.AdvanceOneTimeStep(Dt); Evolution.EndFrame(Dt);
		}
		if (Row % 60 == 0) { UE_LOG(LogPMBake, Display, TEXT("PMGenerate: collapse %.0f s of %.0f simulated in %.0f s"), Now, Seconds, FPlatformTime::Seconds() - Began); }
	}
	UE_LOG(LogPMBake, Display, TEXT("PMGenerate: %d bodies, %d rows, %.0f s, below ground %d, highest at the end %.0f, checksum %08x"), Out.Bodies, Rows, FPlatformTime::Seconds() - Began, Out.Fallen, Out.Highest, FCrc::MemCrc32(Out.Position.GetData(), Out.Position.Num() * sizeof(Out.Position[0])));
}
