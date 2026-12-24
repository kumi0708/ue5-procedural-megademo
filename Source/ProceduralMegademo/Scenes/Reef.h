#pragma once
#include "Geometry/PMMesh.h"

/** Seabed height, reef meshes and where they stand. Everything follows from fixed seeds. */
struct FPMReef
{
	enum EKind { Rock, Stag, Fan, Sponge, Kelp, KindCount };
	static constexpr int32 RockShapes = 3;

	struct FItem { FTransform Xform; float Tint; float Phase; };

	static float Height(float X, float Y)
	{
		// Open basin under the whale's path, broad canyon walls beyond it.
		const FVector3f Q(X * 0.00011f, Y * 0.00011f, 3.1f);
		const FVector3f Warp(PMGeo::Fbm(Q * 2.f, 3, 9), PMGeo::Fbm(Q * 2.f + FVector3f(7.f), 3, 9), 0.f);
		const float Ridge = PMGeo::RidgedFbm(Q + Warp * 0.35f, 3, 40), Dunes = PMGeo::Fbm(Q * 9.f, 4, 71);
		const float Rim = FMath::SmoothStep(2200.f, 9000.f, FMath::Sqrt(X * X * 0.45f + Y * Y));
		return -1250.f + 170.f * Dunes + Rim * (2600.f * FMath::Pow(Ridge, 1.6f) + 130.f * PMGeo::Fbm(Q * 22.f, 3, 5) - 250.f);
	}

	/** Weathered boulder about 2 m across: a cut sphere, layered and pitted by noise. */
	static FPMMesh RockMesh(int32 Shape)
	{
		FRandomStream R(700 + Shape);
		TArray<FVector4f> Cuts;
		for (int32 I = 0; I < 11; ++I) { const FVector3f N(R.GetUnitVector()); Cuts.Add(FVector4f(N.X, N.Y, N.Z, float(R.FRandRange(62.f, 92.f)))); }
		const FVector3f Stretch(1.f, 0.72f + 0.12f * Shape, 0.66f + 0.10f * ((Shape * 2) % 3));
		return PMGeo::FromSDF(FBox3f(FVector3f(-125), FVector3f(125)), 56, [&](const FVector3f& P)
		{
			const FVector3f Q = P / Stretch;
			float D = Q.Size() - 96.f;
			for (const FVector4f& C : Cuts) { D = SmoothMax(D, Q.X * C.X + Q.Y * C.Y + Q.Z * C.Z - C.W, 9.f); }
			D += 15.f * (PMGeo::Fbm(Q * 0.024f, 4, 31 + Shape) - 0.5f) + 9.f * (PMGeo::RidgedFbm(Q * FVector3f(0.03f, 0.03f, 0.075f), 3, 77 + Shape) - 0.5f);
			return D * 0.62f;
		});
	}

	static FPMMesh CoralMesh(EKind Kind)
	{
		struct FLimb { FVector3f A, B; float RA, RB; };
		TArray<FLimb> Limbs;
		FRandomStream R(900 + Kind);
		if (Kind == Sponge)
		{
			for (int32 I = 0; I < 8; ++I)
			{
				const float A = I * 2.4f, D = 7.f + 4.2f * I;
				const FVector3f Base(FMath::Cos(A) * D * 0.55f, FMath::Sin(A) * D * 0.55f, -6.f);
				Limbs.Add({ Base, Base + FVector3f(FMath::Cos(A) * D * 0.35f, FMath::Sin(A) * D * 0.35f, float(R.FRandRange(34.f, 84.f))), 6.f, float(R.FRandRange(8.f, 12.f)) });
			}
		}
		else { Grow(Limbs, R, FVector3f(0, 0, -8), FVector3f(0, 0, 1), Kind == Fan ? 21.f : 25.f, Kind == Fan ? 3.6f : 5.4f, 0, Kind == Fan); }
		const FBox3f Box = Kind == Fan ? FBox3f(FVector3f(-80, -14, -14), FVector3f(80, 14, 118)) : FBox3f(FVector3f(-96, -96, -16), FVector3f(96, 96, 136));
		return PMGeo::FromSDF(Box, Kind == Fan ? 84 : 88, [&](const FVector3f& P)
		{
			float D = 1e6f;
			for (const FLimb& L : Limbs)
			{
				const FVector3f AB = L.B - L.A;
				const float H = FMath::Clamp(FVector3f::DotProduct(P - L.A, AB) / AB.SizeSquared(), 0.f, 1.f);
				float E = (P - L.A - AB * H).Size() - FMath::Lerp(L.RA, L.RB, H);
				if (Kind == Sponge)
				{
					// Hollow the tube from its mouth down.
					const FVector3f Up = AB.GetSafeNormal();
					const float Along = FVector3f::DotProduct(P - L.B, Up), Across = (P - L.B - Up * Along).Size();
					E = FMath::Max(FMath::Max(E, Along - 2.f), -FMath::Max(Across - L.RB * 0.62f, -Along - 26.f));
				}
				const float K = 3.f, M = FMath::Max(K - FMath::Abs(D - E), 0.f) / K;
				D = D > 1e5f ? E : FMath::Min(D, E) - M * M * K * 0.25f;
			}
			return D + 0.9f * (PMGeo::Noise(P * 0.42f, 5) - 0.5f);
		});
	}

	/** One frond: a stalk with alternating drooping blades, 6 m tall. UV.x runs across a blade, UV.y up the plant. */
	static FPMMesh KelpMesh()
	{
		FPMMesh M; FRandomStream R(411);
		auto Ribbon = [&M](const FVector3f& Start, const FVector3f& Dir, const FVector3f& Side, float Length, float Width, float Droop, int32 N)
		{
			for (int32 I = 0; I <= N; ++I)
			{
				const float U = float(I) / N, W = Width * (Droop > 0.f ? FMath::Max(FMath::Pow(FMath::Sin(PI * FMath::Min(U * 0.94f + 0.05f, 1.f)), 0.7f), 0.05f) : 1.f - 0.6f * U);
				const FVector3f P = Start + Dir * Length * U - FVector3f(0, 0, Droop * U * U);
				const FVector3f Curl = FVector3f(0, 0, 1) * FMath::Sin(U * 11.f) * Width * (Droop > 0.f ? 0.10f : 0.f);
				M.AddVertex(P - Side * W + Curl, FVector2f(0, P.Z / 600.f)); M.AddVertex(P + Side * W - Curl, FVector2f(1, P.Z / 600.f));
				if (I) { const int32 B = M.NumVertices() - 4; M.AddQuad(B, B + 1, B + 3, B + 2); }
			}
		};
		Ribbon(FVector3f(0, 0, -20), FVector3f(0, 0, 1), FVector3f(1, 0, 0), 620, 1.7f, 0, 14);
		Ribbon(FVector3f(0, 0.1f, -20), FVector3f(0, 0, 1), FVector3f(0, 1, 0), 620, 1.7f, 0, 14);
		for (int32 I = 0; I < 54; ++I)
		{
			const float A = I * 2.399f, Z = 45.f + I * 10.2f;
			const FVector3f D(FMath::Cos(A) * 0.85f, FMath::Sin(A) * 0.85f, 0.52f);
			Ribbon(FVector3f(0, 0, Z), D, FVector3f(-FMath::Sin(A), FMath::Cos(A), 0), R.FRandRange(62.f, 98.f) * (1.12f - 0.5f * Z / 600.f), R.FRandRange(9.f, 13.5f), R.FRandRange(26.f, 52.f), 6);
		}
		M.ComputeNormals(0.f); M.ComputeTangents();
		return M;
	}

	/** Colonies: rocks scatter around seeds and growth gathers on and beside them, leaving open sand between. */
	static TArray<FItem> Place(EKind Kind, int32 Count)
	{
		static const float Spread[] = { 330.f, 300.f, 330.f, 260.f, 330.f };
		TArray<FVector2f> Colony; FRandomStream C(5150);
		for (int32 I = 0; I < 64; ++I) { const float A = C.FRand() * 2.f * PI, D = 7200.f * FMath::Sqrt(C.FRandRange(0.01f, 1.f)); Colony.Add(FVector2f(FMath::Cos(A), FMath::Sin(A)) * D); }
		TArray<FItem> Out; FRandomStream R(6000 + Kind);
		for (int32 I = 0; I < Count; ++I)
		{
			// Later colonies are richer in kelp, earlier ones in coral.
			const int32 K = Kind == Kelp ? 24 + R.RandHelper(20) : R.RandHelper(64);
			const float A = R.FRand() * 2.f * PI, D = Spread[Kind] * FMath::Sqrt(-2.f * FMath::Loge(FMath::Max(R.FRand(), 0.02f)));
			const float X = Colony[K].X + FMath::Cos(A) * D, Y = Colony[K].Y + FMath::Sin(A) * D, Z = Height(X, Y);
			const FVector N = FVector(Height(X - 60, Y) - Height(X + 60, Y), Height(X, Y - 60) - Height(X, Y + 60), 120).GetSafeNormal();
			const float U = R.FRand();
			float Scale = Kind == Rock ? 0.22f + 2.3f * U * U * U * U + 0.5f * U : Kind == Kelp ? 0.60f + 0.85f * U : 0.6f + 1.3f * U * U;
			if (Kind == Kelp) { Scale *= FMath::Lerp(1.15f, 0.35f, FMath::SmoothStep(120.f, 900.f, D)); }   // tall heart, low ragged edge
			if (N.Z < 0.75f && Kind != Rock) { Scale *= 0.6f; }
			const FVector Up = FMath::Lerp(FVector::UpVector, N, Kind == Kelp ? 0.1 : 0.7).GetSafeNormal();
			const FQuat Q = FQuat::FindBetweenNormals(FVector::UpVector, Up) * FQuat(FVector::UpVector, R.FRand() * 2.0 * PI);
			Out.Add({ FTransform(Q, FVector(X, Y, Z - (Kind == Rock ? 26.f * Scale : 3.f)), FVector(Scale)), R.FRand(), R.FRand() });
		}
		return Out;
	}

private:
	static float SmoothMax(float A, float B, float K) { const float H = FMath::Max(K - FMath::Abs(A - B), 0.f) / K; return FMath::Max(A, B) + H * H * K * 0.25f; }

	template <typename T> static void Grow(T& Limbs, FRandomStream& R, const FVector3f& P, const FVector3f& Dir, float Length, float Radius, int32 Depth, bool bFlat)
	{
		const FVector3f End = P + Dir * Length;
		Limbs.Add({ P, End, Radius, Radius * 0.78f });
		if (Depth >= (bFlat ? 5 : 4)) { return; }
		const int32 N = bFlat ? 2 : (Depth < 2 ? 3 : 2);
		const float Turn = R.FRand() * 2.f * PI;
		for (int32 I = 0; I < N; ++I)
		{
			FVector3f D;
			if (bFlat) { const float A = FMath::Atan2(Dir.X, Dir.Z) + (I ? 1.f : -1.f) * R.FRandRange(0.22f, 0.55f); D = FVector3f(FMath::Sin(A), 0.05f * R.FRandRange(-1.f, 1.f), FMath::Cos(A)); }
			else { const float A = Turn + I * 2.f * PI / N; D = Dir * 0.85f + FVector3f(FMath::Cos(A), FMath::Sin(A), 0.28f) * R.FRandRange(0.5f, 0.8f); }
			Grow(Limbs, R, End, D.GetSafeNormal(), Length * R.FRandRange(0.74f, 0.94f), Radius * 0.78f, Depth + 1, bFlat);
		}
	}
};
