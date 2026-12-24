#pragma once
#include "Geometry/PMMesh.h"
#include "Scenes/PMScene.h"

/** The Genesis island: 4 km across, sea level at z = 0, +X is the way out to sea. Units are centimetres. */
struct FPMLand
{
	static constexpr float Size = 400000.f;
	enum ETree { Broadleaf, Conifer, Shrub, TreeKinds };
	/** Chapter time at which the camera reaches the island and at which it starts to rise. */
	static constexpr double Arrive = 9.0, Shore = 27.4;

	struct FItem { FTransform Xform; float Start; float Tint; };

	/** PMGeo noise is signed; rules read better in 0..1. */
	static float Fbm01(const FVector3f& P, int32 Octaves, uint32 Seed) { return FMath::Clamp(0.5f + 0.75f * PMGeo::Fbm(P, Octaves, Seed), 0.f, 1.f); }
	/** Octaves are damped where the slope is already steep, which leaves sharp ridges and smooth valley floors, like erosion. */
	static float Eroded(FVector2f P)
	{
		float Sum = 0.f, Amp = 0.5f; FVector2f D(0, 0);
		for (int32 I = 0; I < 9; ++I)
		{
			const float N = PMGeo::Noise(FVector3f(P.X, P.Y, 0.5f), 300 + I);
			D += FVector2f(PMGeo::Noise(FVector3f(P.X + 0.03f, P.Y, 0.5f), 300 + I) - N, PMGeo::Noise(FVector3f(P.X, P.Y + 0.03f, 0.5f), 300 + I) - N) / 0.03f;
			Sum += Amp * (0.5f + 0.5f * N) / (1.f + 0.75f * D.SizeSquared());
			Amp *= 0.5f;
			P = FVector2f(1.6f * P.X - 1.2f * P.Y, 1.2f * P.X + 1.6f * P.Y) + FVector2f(7.3f, 2.9f);
		}
		return Sum;
	}
	static float ValleyY(float XMetres) { return 200.f * FMath::Sin(XMetres * 0.0021f) + 60.f * FMath::Sin(XMetres * 0.0057f + 1.f); }

	static float Height(float X, float Y)
	{
		const float Mx = X * 0.01f, My = Y * 0.01f;
		const float Off = FMath::Abs(My - ValleyY(Mx)), Side = FMath::SmoothStep(60.f, 760.f, Off);
		const float Edge = (1.f - FMath::SmoothStep(1450.f, 1960.f, FMath::Max(FMath::Abs(My), -Mx))) * (1.f - FMath::SmoothStep(850.f, 1500.f, Mx + 150.f * (Fbm01(FVector3f(Mx, My, 0) * 0.004f, 3, 12) - 0.5f) * 2.f));
		const float E = Eroded(FVector2f(Mx, My) * 0.00165f + FVector2f(3.7f, 8.1f));
		const float Hills = 30.f * Fbm01(FVector3f(Mx, My, 0) * 0.011f, 4, 44);
		// A river runs the whole valley, so the flight always has water below it.
		const float River = FMath::SmoothStep(13.f, 62.f, Off);
		const float Land = FMath::Lerp(-3.f, 5.f + Hills + Side * (30.f + 1200.f * E * E), River);
		return 100.f * FMath::Lerp(-70.f, Land, Edge);
	}

	static FPMMesh Ground(int32 N) { return PMGeo::Terrain(N, Size, &Height); }
	/** Cells widen towards the horizon. Vertex red is how shallow the water is. */
	static FPMMesh Sea()
	{
		FPMMesh M = PMGeo::Parametric(260, 260, [](float U, float V)
		{
			auto Far = [](float T) { const float S = T * 2.f - 1.f; return S * 220000.f + S * S * S * S * S * S * S * 3000000.f; };
			return FVector3f(Far(U), Far(V), 0.f);
		});
		if (M.Normals[M.NumVertices() / 2].Z < 0) { M.FlipWinding(); M.ComputeNormals(); M.ComputeTangents(); }
		for (int32 I = 0; I < M.NumVertices(); ++I)
		{
			const FVector3f& P = M.Positions[I];
			const float Depth = FMath::Max(FMath::Abs(P.X), FMath::Abs(P.Y)) < Size * 0.5f ? -Height(P.X, P.Y) : 7000.f;
			// Green allows surf: the open coast has it, the river does not.
			const float Lane = (1.f - FMath::SmoothStep(120.f, 260.f, FMath::Abs(P.Y * 0.01f - ValleyY(P.X * 0.01f)))) * (P.X > -170000.f ? 1.f : 0.f);
			const float Inland = Lane * (1.f - FMath::SmoothStep(700.f, 1000.f, P.X * 0.01f));
			M.Colors[I] = FLinearColor(FMath::Lerp(FMath::Exp(-FMath::Max(Depth, 0.f) / 900.f), 0.16f, Inland), 1.f - Lane, 0, 1);
		}
		return M;
	}

	/** Recursive branching. Vertex red marks leaves; green is a random value per leaf. About 14 m tall. */
	static FPMMesh Tree(ETree Kind)
	{
		FPMMesh M; FRandomStream R(8800 + Kind);
		if (Kind == Broadleaf) { Branch(M, R, FVector3f(0, 0, -30), FVector3f(0.04f, 0, 1).GetSafeNormal(), 430.f, 30.f, 0); }
		else
		{
			Limb(M, FVector3f(0, 0, -30), FVector3f(6, 3, 740), FVector3f(0, 0, 1500), 21.f, 3.f, 7);
			for (int32 I = 0; I < 74; ++I)
			{
				const float U = I / 73.f, Z = 190.f + 1290.f * FMath::Pow(U, 0.9f), L = 330.f * FMath::Pow(1.f - U, 0.8f) + 26.f, A = I * 2.399f;
				const FVector3f D(FMath::Cos(A), FMath::Sin(A), 0), S(-D.Y, D.X, 0), P0(0, 0, Z), P2 = P0 + D * L - FVector3f(0, 0, L * 0.34f);
				Limb(M, P0, P0 + D * L * 0.5f + FVector3f(0, 0, L * 0.02f), P2, 3.4f * (1.f - U) + 0.8f, 0.5f, 3);
				const int32 N = 7 + int32(L / 17.f);
				for (int32 K = 0; K < N; ++K)
				{
					const float V = 0.12f + 0.9f * K / N, W = (46.f + L * 0.22f) * (1.12f - V * 0.75f);
					const FVector3f C = P0 + D * L * V + FVector3f(0, 0, L * (0.04f * V - 0.38f * V * V));
					for (float Sg : { -1.f, 1.f }) { Leaf(M, C, (S * Sg + D * 0.55f - FVector3f(0, 0, 0.28f)).GetSafeNormal(), FVector3f(0, 0, 1), W, W * 0.30f, R.FRand()); }
				}
			}
		}
		M.RemoveDegenerates(); M.ComputeNormals(0.f); M.ComputeTangents();
		return M;
	}

	/** Trees grow where rules allow it (slope, altitude, distance from water, clearings) and sprout just ahead of the camera. */
	static TArray<FItem> Place(ETree Kind, int32 Count)
	{
		TArray<FItem> Out; FRandomStream R(7100 + Kind);
		for (int32 Try = 0; Try < Count * 14 && Out.Num() < Count; ++Try)
		{
			const float Mx = R.FRandRange(-1850.f, 1250.f), Off = R.FRandRange(-1.f, 1.f), My = ValleyY(Mx) + Off * FMath::Abs(Off) * (Kind == Shrub ? 420.f : 800.f);
			const float X = Mx * 100.f, Y = My * 100.f;
			// The flight line stays open.
			if (FMath::Abs(My - ValleyY(Mx)) < (Kind == Shrub ? 19.f : 27.f)) { continue; }
			const float Grove = Fbm01(FVector3f(Mx, My, 0) * 0.0085f, 3, 60 + Kind);
			if (Grove < 0.36f + 0.26f * R.FRand()) { continue; }
			const float Z = Height(X, Y);
			if (Z < (Kind == Shrub ? 160.f : 330.f) || Z > (Kind == Conifer ? 36000.f : 17000.f) || (Kind == Conifer && Z < 3000.f && R.FRand() > 0.45f)) { continue; }
			if (FVector2f(Height(X + 200, Y) - Z, Height(X, Y + 200) - Z).Size() > 200.f * 0.62f) { continue; }
			const float U = R.FRand();
			const FRotator Turn(R.FRandRange(-3.f, 3.f), R.FRand() * 360.f, R.FRandRange(-3.f, 3.f));
			Out.Add({ FTransform(Turn, FVector(X, Y, Z), FVector(Kind == Shrub ? 0.07f + 0.13f * U * U : 0.6f + 0.8f * U)), SproutTime(Mx) + 1.6f * R.FRand(), R.FRand() });
		}
		return Out;
	}
	/** The camera passes X at a known time; life starts a little earlier. */
	static float SproutTime(float XMetres) { return float(Arrive) + 3.6f + 11.f * FMath::Clamp((XMetres + 1900.f) / 3300.f, 0.f, 1.f); }

	/** Height scale of the island: it rises out of the sea while the camera comes down through the clouds. */
	static float Rise(double T) { return float(FMath::Lerp(0.04, 1.0, FMath::SmoothStep(Arrive + 0.6, Arrive + 5.2, T))); }

	static FPMCameraPose Camera(double T)
	{
		auto Path = [](double S)
		{
			const double U = FMath::Clamp((S - Arrive) / 21.0, 0.0, 1.05);
			const double X = -1900.0 + 3450.0 * (0.72 * U + 0.28 * U * U);
			const double Down = FMath::SmoothStep(0.0, 0.40, U), Sea = FMath::SmoothStep(0.66, 0.90, U);
			double Floor = 0.0;
			for (int32 I = -4; I <= 6; ++I) { const float Mx = float(X + I * 45.0); Floor = FMath::Max(Floor, double(Height(Mx * 100.f, ValleyY(Mx) * 100.f)) * 0.01); }
			double Z = FMath::Lerp(1150.0, FMath::Lerp(Floor + 30.0, 14.0, Sea), 1.0 - FMath::Pow(1.0 - Down, 1.6));
			Z -= 34.0 * FMath::Square(FMath::Clamp((S - Shore) / 2.6, 0.0, 1.0));
			return FVector(X, ValleyY(float(X)), Z) * 100.0;
		};
		// Averaging neighbouring samples removes the terrain's small bumps from the flight.
		FVector P(0), G(0);
		for (int32 I = -4; I <= 4; ++I) { P += Path(T + I * 0.16); G += Path(T + 1.5 + I * 0.16); }
		P /= 9.0; G /= 9.0;
		const double Look = FMath::SmoothStep(Arrive + 1.0, Arrive + 6.5, T);
		FPMCameraPose C;
		C.Position = P;
		C.Target = FMath::Lerp(P + FVector(30000, 2000, -21000), G + FVector(0, 0, FMath::Lerp(1500.0, 0.0, FMath::SmoothStep(Shore - 1.0, Shore + 1.0, T))), Look);
		C.Fov = 68.f;
		C.Roll = float(FMath::Clamp((ValleyY(float(P.X * 0.01 + 120.0)) - 2.0 * ValleyY(float(P.X * 0.01 + 60.0)) + ValleyY(float(P.X * 0.01))) * 4.0, -7.0, 7.0) * (1.0 - FMath::SmoothStep(Shore - 5.0, Shore, T)));
		return C;
	}

private:
	static void Limb(FPMMesh& M, const FVector3f& A, const FVector3f& B, const FVector3f& C, float RA, float RB, int32 Sides)
	{
		TArray<FVector3f> Path; TArray<float> Rad;
		for (int32 I = 0; I <= 5; ++I) { const float U = I / 5.f; Path.Add(FMath::Lerp(FMath::Lerp(A, B, U), FMath::Lerp(B, C, U), U)); Rad.Add(FMath::Lerp(RA, RB, U)); }
		FPMMesh S = PMGeo::Sweep(Path, Rad, FMath::Max(Sides, 3));
		for (FLinearColor& K : S.Colors) { K = FLinearColor(0, 0.5f, 0, 1); }
		M.Append(S);
	}
	static void Leaf(FPMMesh& M, const FVector3f& P, const FVector3f& Dir, const FVector3f& Up, float Length, float Width, float Rand)
	{
		const FVector3f S = FVector3f::CrossProduct(Up, Dir).GetSafeNormal() * Width, Sag(0, 0, -Length * 0.10f);
		const FLinearColor C(1, Rand, 0, 1);
		const int32 I = M.AddVertex(P, FVector2f(0.5f, 0), C);
		M.AddVertex(P + Dir * Length * 0.45f + S, FVector2f(1, 0.45f), C); M.AddVertex(P + Dir * Length + Sag, FVector2f(0.5f, 1), C); M.AddVertex(P + Dir * Length * 0.45f - S, FVector2f(0, 0.45f), C);
		M.AddQuad(I, I + 1, I + 2, I + 3);
	}
	static void Branch(FPMMesh& M, FRandomStream& R, const FVector3f& P, const FVector3f& Dir, float Length, float Radius, int32 Depth)
	{
		const FVector3f Bend(R.GetUnitVector() * 0.16f), End = P + (Dir + Bend).GetSafeNormal() * Length;
		Limb(M, P, P + Dir * Length * 0.5f, End, Radius, Radius * 0.66f, 8 - Depth);
		if (Depth >= 3)
		{
			for (int32 I = 0; I < 44; ++I)
			{
				const FVector3f O(R.GetUnitVector()), C = FMath::Lerp(P, End, R.FRandRange(0.35f, 1.1f)) + O * 78.f * FMath::Pow(R.FRand(), 0.4f);
				Leaf(M, C, (O + FVector3f(R.GetUnitVector()) * 0.6f).GetSafeNormal(), (O + FVector3f(0, 0, 0.8f)).GetSafeNormal(), R.FRandRange(26.f, 44.f), R.FRandRange(9.f, 14.f), R.FRand());
			}
		}
		if (Depth >= 4) { return; }
		const int32 N = Depth == 0 ? 5 : 3; const float Turn = R.FRand() * 2.f * PI;
		FVector3f S, U; Dir.FindBestAxisVectors(S, U);
		for (int32 I = 0; I < N; ++I)
		{
			const float A = Turn + 2.f * PI * I / N, Spread = R.FRandRange(0.55f, 0.95f);
			const FVector3f D = (Dir + (S * FMath::Cos(A) + U * FMath::Sin(A)) * Spread + FVector3f(0, 0, 0.22f)).GetSafeNormal();
			Branch(M, R, FMath::Lerp(P, End, Depth == 0 ? 0.72f + 0.28f * I / N : 0.97f), D, Length * R.FRandRange(0.60f, 0.78f), Radius * 0.58f, Depth + 1);
		}
	}
};
