#pragma once
#include "Algo/Reverse.h"
#include "Geometry/PMMesh.h"
#include "Scenes/PMScene.h"

/** Ships, gate and flight path of the sixth chapter. Shaders/Beyond.ush repeats ShipX and Lane. */
struct FPMBeyond
{
	static constexpr float GateR = 16000.f, Speed = 15500.f, HalfLength = 15000.f, Corridor = 7500.f;
	static double ShipX(double T) { return (T - 16.0) * Speed; }
	static FVector2D Lane(double X) { const double S = FMath::SmoothStep(8000.0, 50000.0, X); return FVector2D(3000.0 * FMath::Sin(X / 38000.0), 2200.0 * FMath::Sin(X / 47000.0 + 1.0)) * S; }
	static FVector OnLane(double X) { const FVector2D L = Lane(X); return FVector(X, L.X, L.Y); }

	/** The big ship, six escorts around it. */
	static constexpr int32 Ships = 7;
	static FTransform Ship(int32 I, double T)
	{
		static const FVector Off[Ships] = { FVector(0), FVector(19000, -11500, -3500), FVector(16000, 11800, -2600), FVector(-13000, -12500, -4200), FVector(-21500, -9000, 5200), FVector(36000, 5200, 6400), FVector(33000, -4800, -5600) };
		// Outside they spread; the corridor behind the gate has only room for a file.
		const double Lead = ShipX(T) + Off[I].X, In = FMath::SmoothStep(-90000.0, -14000.0, Lead);
		auto At = [&](double X) { FVector P = OnLane(X); const double Wave = FMath::Sin(X / 21000.0 + I * 1.9); P += FVector(0, Off[I].Y, Off[I].Z) * FMath::Lerp(1.0, I ? 0.42 : 0.0, In) + (I ? FVector(0, 160.0 * Wave, 220.0 * Wave) : FVector::ZeroVector); return P; };
		const FVector P = At(Lead), F = (At(Lead + 600.0) - At(Lead - 600.0)).GetSafeNormal();
		FRotator R = F.Rotation(); R.Roll = FMath::Clamp(-(At(Lead + 4000.0).Y - 2.0 * P.Y + At(Lead - 4000.0).Y) * 0.05, -14.0, 14.0) + 1.2 * FMath::Sin(T * 0.5 + I);
		return FTransform(R, P, FVector(I == 0 ? 1.0 : I < 5 ? 0.24 : 0.17));
	}

	// ---- Meshes ----
	static float Cell(int32 A, int32 B, int32 S) { uint32 H = uint32(A) * 374761393u + uint32(B) * 668265263u + uint32(S) * 3266489917u; H = (H ^ (H >> 13)) * 1274126177u; H ^= H >> 16; return float(H & 0xFFFFFF) / float(0x1000000); }
	static void Paint(FPMMesh& M, const FLinearColor& C) { for (FLinearColor& K : M.Colors) { K = C; } }
	/** Raises a smooth grid surface into plates of two sizes with grooves between them. Amount(u, v) is 0 where it must stay smooth. */
	template <typename F> static void Plate(FPMMesh& M, int32 NU, int32 NV, int32 CU, int32 CV, int32 Seed, float Depth, F Amount)
	{
		const int32 SU = NU / CU, SV = NV / CV;
		for (int32 I = 0; I <= NU; ++I) { for (int32 J = 0; J <= NV; ++J)
		{
			const int32 At = I * (NV + 1) + J, Iw = I % NU, Jw = J % NV; int32 A = Iw / SU, B = Jw / SV;
			const float Amt = Amount(float(I) / NU, float(J) / NV);
			const bool bLong = Cell(A / 2, B, Seed + 1) > 0.45f, bWide = Cell(A / 2, B / 2, Seed + 5) > 0.6f;
			const bool bGroove = (Iw % SU == 0 && !(bLong && A % 2)) || (Jw % SV == 0 && !(bWide && B % 2));
			if (bLong) { A -= A % 2; } if (bWide) { B -= B % 2; }
			const int32 Fu = Iw / SU * 3 + FMath::Max(Iw % SU - 1, 0) / 2 % 3, Fv = Jw / SV * 3 + FMath::Max(Jw % SV - 1, 0) / 2 % 3; const float Fine = Cell(Fu, Fv, Seed + 3), H = bGroove ? -0.45f : 0.55f * Cell(A, B, Seed) + (Fine < 0.16f ? 0.35f * Cell(Fu, Fv, Seed + 4) : 0.f);
			M.Positions[At] += M.Normals[At] * (H * Depth * Amt);
			M.Colors[At] = FLinearColor(Cell(A, B, Seed + 2), 0, 0, 0);
		} }
		M.RemoveDegenerates(1e-3f); M.ComputeNormals(); M.ComputeTangents();
	}
	/** Eight steps per plate, bunched at the joints: wide flat faces with narrow, steep edges between them. */
	static float Snap(int32 I, int32 N) { static const float K[] = { 0.f, 0.035f, 0.32f, 0.35f, 0.64f, 0.67f, 0.90f, 0.965f }; return float(I / 8 * 8 + K[I % 8] * 8.f) / N; }
	template <typename F> static FPMMesh Grid(int32 NU, int32 NV, F Point)
	{
		FPMMesh M = PMGeo::Parametric(NU, NV, [&](float U, float V) { return Point(Snap(FMath::RoundToInt32(U * NU), NU), Snap(FMath::RoundToInt32(V * NV), NV)); });
		for (int32 I = 0; I <= NU; ++I) { for (int32 J = 0; J <= NV; ++J) { M.UVs[I * (NV + 1) + J] = FVector2f(Snap(I, NU), Snap(J, NV)); } }
		return Closed(MoveTemp(M));
	}
	/** Splits vertices where faces meet at a sharp angle, so that plates shade flat and their edges stay hard. */
	static void Crease(FPMMesh& M, float MinDot)
	{
		const int32 NV = M.NumVertices(), NC = M.Indices.Num(); TArray<FVector3f> Face; Face.SetNumUninitialized(NC / 3); TArray<int32> First, Corner; First.SetNumZeroed(NV + 1); Corner.SetNumUninitialized(NC);
		for (int32 T = 0; T < NC / 3; ++T) { const FVector3f A = M.Positions[M.Indices[T * 3]]; Face[T] = FVector3f::CrossProduct(M.Positions[M.Indices[T * 3 + 2]] - A, M.Positions[M.Indices[T * 3 + 1]] - A); }
		for (const auto V : M.Indices) { ++First[V + 1]; } for (int32 V = 0; V < NV; ++V) { First[V + 1] += First[V]; }
		{ TArray<int32> Fill = First; for (int32 C = 0; C < NC; ++C) { Corner[Fill[M.Indices[C]]++] = C; } }
		for (int32 V = 0; V < NV; ++V)
		{
			TArray<FVector3f, TInlineAllocator<8>> Seen; TArray<int32, TInlineAllocator<8>> Ids;
			for (int32 K = First[V]; K < First[V + 1]; ++K)
			{
				const FVector3f Own = Face[Corner[K] / 3].GetSafeNormal(); FVector3f Sum(0);
				for (int32 L = First[V]; L < First[V + 1]; ++L) { const FVector3f& N = Face[Corner[L] / 3]; if (FVector3f::DotProduct(N.GetSafeNormal(), Own) > MinDot) { Sum += N; } }
				Sum = Sum.GetSafeNormal(UE_SMALL_NUMBER, Own); int32 At = Seen.IndexOfByPredicate([&](const FVector3f& N) { return FVector3f::DotProduct(N, Sum) > 0.999f; });
				if (At == INDEX_NONE)
				{
					At = Seen.Add(Sum);
					if (At == 0) { Ids.Add(V); M.Normals[V] = Sum; }
					else { const FVector3f P = M.Positions[V]; const FVector2f Uv = M.UVs[V]; const FLinearColor C = M.Colors[V]; const FVector3f Tan = M.Tangents[V]; Ids.Add(M.Positions.Add(P)); M.Normals.Add(Sum); M.UVs.Add(Uv); M.Colors.Add(C); M.Tangents.Add(Tan); }
				}
				M.Indices[Corner[K]] = Ids[At];
			}
		}
		M.ComputeTangents();
	}
	/** The bridge: terraces drawn in at every deck, wings near the top. */
	static FPMMesh Tower(int32 Seed)
	{
		// height, half length, half width, shift
		static const float L[][4] = { { 0, 3300, 900, 0 }, { 470, 3050, 830, 0 }, { 520, 2350, 700, -200 }, { 1060, 2050, 600, -260 }, { 1110, 1500, 520, -500 }, { 1640, 1200, 420, -640 }, { 1700, 860, 1180, -560 }, { 1960, 720, 1260, -520 }, { 2020, 520, 340, -640 }, { 2700, 240, 170, -820 } };
		FPMMesh M = Grid(160, 160, [](float U, float V)
		{
			const float K = FMath::Clamp(U, 0.f, 1.f) * 9.f, A = FMath::Fmod(V, 1.f) * 2.f * PI, End = U <= 0.f || U >= 1.f ? 0.f : 1.f; const int32 I = FMath::Min(int32(K), 8); const float F = K - I;
			auto At = [&](int32 C) { return FMath::Lerp(L[I][C], L[I + 1][C], F); };
			return FVector3f(At(3) + At(1) * Power(FMath::Cos(A), 0.55f) * End, At(2) * Power(FMath::Sin(A), 0.40f) * End, At(0));
		});
		Plate(M, 160, 160, 20, 20, Seed, 34.f, [](float U, float) { return U > 0.02f && U < 0.97f ? 1.f : 0.f; });
		for (int32 I = 0; I < M.NumVertices(); ++I) { M.UVs[I] = FVector2f(0.1f + 0.3f * M.UVs[I].Y, 0.2f * M.UVs[I].X); M.Colors[I].A = 1.f; }
		return M;
	}
	static FPMMesh Closed(FPMMesh M) { if (M.SignedVolume() < 0) { M.FlipWinding(); M.ComputeNormals(); M.ComputeTangents(); } return M; }
	static float Power(float X, float E) { return FMath::Sign(X) * FMath::Pow(FMath::Abs(X), E); }
	static FPMMesh Box(const FVector3f& Size, float Shade)
	{
		const FVector2f O[] = { { -Size.X / 2, -Size.Y / 2 }, { Size.X / 2, -Size.Y / 2 }, { Size.X / 2, Size.Y / 2 }, { -Size.X / 2, Size.Y / 2 } };
		FPMMesh M = PMGeo::Extrude(O, Size.Z); Paint(M, FLinearColor(Shade, 0, 0, 0)); return M;
	}
	static float HalfWidth(float S) { static const FVector2f K[] = { { 0, 1500 }, { .06f, 1900 }, { .22f, 2450 }, { .45f, 2300 }, { .68f, 1650 }, { .86f, 900 }, { .96f, 380 }, { 1, 40 } }; return PMGeo::Spline(K, S); }
	static float HalfHeight(float S) { static const FVector2f K[] = { { 0, 1150 }, { .06f, 1420 }, { .25f, 1600 }, { .48f, 1250 }, { .70f, 760 }, { .88f, 380 }, { .97f, 170 }, { 1, 20 } }; return PMGeo::Spline(K, S); }
	/** Nose at +x, thirty thousand units long: a cross-section swept along a slightly arched keel. */
	static FPMMesh Ship()
	{
		constexpr int32 NU = 960, NV = 384;
		auto Mask = [](float V) { const float D = FMath::Min(FMath::Abs(FMath::Frac(V + 0.25f) - 0.25f), FMath::Abs(FMath::Frac(V + 0.25f) - 0.75f)); return FMath::SmoothStep(0.f, 1.f, FMath::Clamp((0.034f - D) / 0.012f, 0.f, 1.f)); };
		auto Keel = [](float S) { return 420.f * FMath::Sin(S * PI * 0.9f) - 500.f * S * S; };
		FPMMesh M = Grid(NU, NV, [&](float U, float V)
		{
			const float S = FMath::Clamp((U - 0.004f) / 0.992f, 0.f, 1.f), A = FMath::Fmod(V, 1.f) * 2.f * PI, End = (U <= 0.f || U >= 1.f) ? 0.f : 1.f, In = 1.f - 0.17f * Mask(FMath::Fmod(V, 1.f)) * FMath::SmoothStep(0.02f, 0.06f, S) * (1.f - FMath::SmoothStep(0.80f, 0.90f, S));
			return FVector3f((S - 0.5f) * 30000.f, Power(FMath::Cos(A), 0.72f) * HalfWidth(S) * In * End, Power(FMath::Sin(A), 0.80f) * HalfHeight(S) * End + Keel(S));
		});
		Plate(M, NU, NV, 120, 48, 5100, 62.f, [&](float U, float V) { return FMath::SmoothStep(0.01f, 0.03f, U) * (1.f - FMath::SmoothStep(0.90f, 0.99f, U)); });
		for (int32 I = 0; I <= NU; ++I) { for (int32 J = 0; J <= NV; ++J) { FLinearColor& C = M.Colors[I * (NV + 1) + J]; const float S = Snap(I, NU); C.G = Mask(FMath::Fmod(Snap(J, NV), 1.f)) * FMath::SmoothStep(0.02f, 0.06f, S) * (1.f - FMath::SmoothStep(0.80f, 0.90f, S)); C.A = 1.f; } }

		// Two pairs of swept fins, like the flippers of the whale.
		for (int32 Pair = 0; Pair < 2; ++Pair) { for (int32 Side = -1; Side <= 1; Side += 2)
		{
			const float Root = Pair ? -11200.f : -1500.f, Span = Pair ? 2700.f : 3300.f, Chord = Pair ? 3600.f : 5200.f, Lift = Pair ? 1500.f : -700.f;
			FPMMesh Fin = Grid(192, 96, [&](float U, float V)
			{
				const float A = FMath::Fmod(V, 1.f) * 2.f * PI, K = FMath::Clamp((U - 0.01f) / 0.98f, 0.f, 1.f), End = (U <= 0.f || U >= 1.f) ? 0.f : 1.f, Cw = Chord * (1.f - 0.78f * FMath::Pow(K, 0.8f)) * 0.5f * End;
				return FVector3f(Root - 4300.f * K * K + Cw * FMath::Cos(A), Side * (1500.f + Span * K), Lift * K * K + (Pair ? 300.f : 0.f) + Cw * 0.085f * FMath::Sin(A) * (1.f + 0.4f * FMath::Cos(A)));
			});
			Plate(Fin, 192, 96, 24, 12, 5200 + Pair * 10 + Side, 26.f, [](float U, float) { return FMath::SmoothStep(0.f, 0.04f, U) * (1.f - FMath::SmoothStep(0.9f, 1.f, U)); });
			M.Append(Fin);
		} }
		// Superstructure, machinery in the trenches and along the spine, masts.
		FRandomStream R(5300);
		auto Put = [&](const FPMMesh& Part, const FVector3f& P, float Yaw = 0.f) { M.Append(Part, FTransform3f(FRotator3f(0, Yaw, 0), P)); };
		for (int32 K = 0; K < 2; ++K) { const float X = K ? 2600.f : -6300.f, S = X / 30000.f + 0.5f; M.Append(Tower(5600 + K), FTransform3f(FQuat4f::Identity, FVector3f(X, 0, HalfHeight(S) + Keel(S) - (K ? 130.f : 260.f)), FVector3f(K ? 0.36f : 1.f))); }
		for (int32 I = 0; I < 90; ++I)
		{
			const float A = R.FRand() * 2.f * PI, Rr = R.FRandRange(0.80f, 0.93f); const float Dx = R.FRandRange(60.f, 230.f);
			Put(Box(FVector3f(Dx, R.FRandRange(60.f, 260.f), R.FRandRange(50.f, 180.f)), R.FRand() * 0.6f), FVector3f(-15000.f - Dx * 0.3f, 1500.f * Rr * Power(FMath::Cos(A), 0.72f), Keel(0) + 1150.f * Rr * Power(FMath::Sin(A), 0.8f) - 60.f));
		}
		for (int32 I = 0; I < 520; ++I)
		{
			const bool bSpine = I % 3 == 0; const float S = R.FRandRange(0.07f, bSpine ? 0.72f : 0.80f); const int32 Side = I % 2 ? 1 : -1;
			const FVector3f Size(R.FRandRange(80.f, 520.f), bSpine ? R.FRandRange(80.f, 380.f) : 260.f, bSpine ? R.FRandRange(60.f, 260.f) : R.FRandRange(40.f, 170.f));
			const float X = (S - 0.5f) * 30000.f;
			if (bSpine) { Put(Box(Size, R.FRand()), FVector3f(X, R.FRandRange(-0.30f, 0.30f) * HalfWidth(S), Keel(S) + HalfHeight(S) * (I % 6 ? 0.955f : -1.0f) - (I % 6 ? 20.f : Size.Z * 0.6f))); }
			else { Put(Box(Size, R.FRand() * 0.8f), FVector3f(X, Side * (HalfWidth(S) * 0.83f - 60.f), Keel(S) + R.FRandRange(-0.10f, 0.08f) * HalfHeight(S))); }
		}
		for (int32 K = 0; K < 10; ++K)
		{
			TArray<FVector3f> Path; TArray<float> Rad; const int32 Side = K % 2 ? 1 : -1; const float Z = 40.f * (K / 2) - 90.f;
			for (int32 I = 0; I <= 60; ++I) { const float S = 0.08f + 0.70f * I / 60.f; Path.Add(FVector3f((S - 0.5f) * 30000.f, Side * (HalfWidth(S) * 0.83f + 22.f + 10.f * FMath::Sin(I * 0.9f + K)), Keel(S) + Z)); Rad.Add(15.f); }
			FPMMesh Pipe = PMGeo::Sweep(Path, Rad, 8); Paint(Pipe, FLinearColor(0.75f, 0, 0, 0)); M.Append(Pipe);
		}
		for (int32 I = 0; I < 9; ++I)
		{
			const FVector3f Foot(-9200.f + I * 620.f, R.FRandRange(-420.f, 420.f), HalfHeight(0.25f) + 500.f); const FVector3f Path[] = { Foot, Foot + FVector3f(-60, 0, R.FRandRange(900.f, 2100.f)), Foot + FVector3f(-140, 0, R.FRandRange(2200.f, 3000.f)) }; const float Rad[] = { 34.f, 20.f, 5.f };
			FPMMesh Mast = PMGeo::Sweep(Path, Rad, 10); Paint(Mast, FLinearColor(0.1f, 0, 0, 0)); M.Append(Mast);
		}
		// Engines: turned bells with a glowing disc deep inside.
		for (const FVector4f& E : Engines())
		{
			const FVector2f Bell[] = { { 0, 0 }, { 0.62f, 0 }, { 0.86f, 0.5f }, { 1.0f, 1.3f }, { 1.02f, 1.9f }, { 0.94f, 1.92f }, { 0.80f, 1.3f }, { 0.60f, 0.72f }, { 0, 0.70f } };
			TArray<FVector2f> Prof; for (const FVector2f& P : Bell) { Prof.Add(P * E.W); }
			FPMMesh B = PMGeo::Revolve(Prof, 64); const FTransform3f X(FRotator3f(90, 0, 0), FVector3f(E.X + E.W * 0.3f, E.Y, E.Z));
			for (int32 I = 0; I < B.NumVertices(); ++I) { const FVector3f P = B.Positions[I]; const float Rr = FVector2f(P.X, P.Y).Size() / E.W; B.Colors[I] = FLinearColor(0.12f, 0, Rr < 0.61f && P.Z > E.W * 0.6f ? 1.f : 0.f, 0); }
			M.Append(B, X);
		}
		Crease(M, 0.80f);
		return M;
	}
	/** Centre and radius of the bells; the plumes use the same list. */
	static TConstArrayView<FVector4f> Engines() { static const FVector4f E[] = { FVector4f(-15000, 0, 60, 760), FVector4f(-15000, -1130, 60, 400), FVector4f(-15000, 1130, 60, 400), FVector4f(-15000, -640, 800, 240), FVector4f(-15000, 640, 800, 240) }; return E; }
	static FPMMesh Plumes(TArray<FVector2f>& Ids)
	{
		FPMMesh M;
		for (const FVector4f& E : Engines())
		{
			TArray<FVector2f> Prof; for (int32 I = 0; I <= 24; ++I) { const float U = I / 24.f; Prof.Add(FVector2f(E.W * 0.80f * (I == 24 ? 0.f : FMath::Pow(1.f - U, 0.55f)), U * E.W * 13.f)); }
			FPMMesh P = PMGeo::Revolve(Prof, 32); const int32 Was = M.NumVertices(); M.Append(P, FTransform3f(FRotator3f(90, 0, 0), FVector3f(E.X - E.W * 0.45f, E.Y, E.Z)));
			for (int32 I = Was; I < M.NumVertices(); ++I) { Ids.Add(FVector2f(E.W, 0)); }
		}
		return M;
	}
	/** A ring with a squared section, axis along x. bInner: the slimmer ring that turns inside the other. */
	static FPMMesh Gate(bool bInner)
	{
		const int32 NU = 1536, NV = 128; const float R = bInner ? GateR + 900.f : GateR + 3600.f, Wr = bInner ? 620.f : 1700.f, Wx = bInner ? 900.f : 2300.f;
		FPMMesh M = Grid(NU, NV, [&](float U, float V)
		{
			const float A = FMath::Fmod(U, 1.f) * 2.f * PI, B = FMath::Fmod(V, 1.f) * 2.f * PI, Block = Cell(FMath::FloorToInt(FMath::Fmod(U, 1.f) * 48.f), 0, bInner ? 9 : 8), Grow = 1.f + (bInner ? 0.10f : 0.22f) * (Block > 0.66f ? 1.f : 0.f);
			const float In = Power(FMath::Cos(B), 0.42f) * Wr * Grow, X = Power(FMath::Sin(B), 0.42f) * Wx * Grow, Slot = FMath::Cos(B) < -0.93f ? 230.f : 0.f;
			return FVector3f(X, (R + In + Slot) * FMath::Cos(A), (R + In + Slot) * FMath::Sin(A));
		});
		Plate(M, NU, NV, 192, 16, bInner ? 5400 : 5500, 120.f, [](float, float) { return 1.f; });
		for (int32 I = 0; I <= NU; ++I) { for (int32 J = 0; J <= NV; ++J) { const float C = FMath::Cos(2.f * PI * Snap(J, NV)); M.Colors[I * (NV + 1) + J].G = FMath::Clamp((-C - 0.90f) / 0.06f, 0.f, 1.f); } }
		Crease(M, 0.80f);
		return M;
	}
	/** A dart of nine metres, nose at +x. */
	static FPMMesh Fighter()
	{
		FPMMesh M = Closed(PMGeo::Parametric(14, 12, [](float U, float V)
		{
			static const FVector2f K[] = { { 0, 0 }, { .04f, 62 }, { .3f, 84 }, { .62f, 58 }, { 1, 0 } }; const float A = FMath::Fmod(V, 1.f) * 2.f * PI, R = PMGeo::Spline(K, U);
			return FVector3f((U - 0.45f) * 900.f, R * FMath::Cos(A), R * 0.62f * FMath::Sin(A));
		}));
		Paint(M, FLinearColor(0.7f, 0, 0, 0));
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			TArray<FVector2f> O = { { -330, 40 }, { 190, 40 }, { -190, 430 }, { -400, 470 } }; if (Side < 0) { Algo::Reverse(O); for (FVector2f& P : O) { P.Y = -P.Y; } }
			FPMMesh W = PMGeo::Extrude(O, 22.f); Paint(W, FLinearColor(0.25f, 0, 0, 0)); M.Append(W, FTransform3f(FRotator3f(0, 0, Side * -9.f), FVector3f(0, 0, -8)));
			const FVector2f T[] = { { -390, -9 }, { -170, -9 }, { -170, 9 }, { -390, 9 } }; FPMMesh Tail = PMGeo::Extrude(T, 190.f); Paint(Tail, FLinearColor(0.97f, 0, 0, 0)); M.Append(Tail, FTransform3f(FRotator3f(0, 0, Side * -24.f), FVector3f(0, Side * 62.f, 24)));
		}
		FPMMesh Jet = Box(FVector3f(24, 84, 52), 0.f); Paint(Jet, FLinearColor(0, 0, 1, 0)); M.Append(Jet, FTransform3f(FVector3f(-398, 0, -26)));
		return M;
	}
	/** A ribbon: uv.x is how long ago, uv.y across. The shader bends it along the path. */
	static FPMMesh Trail()
	{
		FPMMesh M; constexpr int32 N = 36;
		for (int32 I = 0; I <= N; ++I) { for (int32 J = 0; J < 2; ++J) { M.AddVertex(FVector3f(-I * 10.f, J * 10.f, 0), FVector2f(FMath::Pow(float(I) / N, 1.35f), J)); M.Normals.Add(FVector3f::UpVector); M.Tangents.Add(FVector3f::ForwardVector); } }
		for (int32 I = 0; I < N; ++I) { M.AddQuad(I * 2, I * 2 + 1, I * 2 + 3, I * 2 + 2); }
		return M;
	}

	// ---- Camera, relative to the big ship ----
	static FPMCameraPose Camera(double T)
	{
		static const FVector2f X[] = { { 0, 47000 }, { 3, 27000 }, { 5.5f, 13500 }, { 8, 1500 }, { 10.5f, -10500 }, { 13, -24000 }, { 16, -29500 }, { 19, -27000 }, { 22, -20500 }, { 25, -8000 }, { 27, 12000 }, { 30, 26000 } };
		static const FVector2f Y[] = { { 0, -21000 }, { 3, -11500 }, { 5.5f, -6600 }, { 8, -5600 }, { 10.5f, -5600 }, { 13, -3600 }, { 16, 600 }, { 19, 3600 }, { 22, 4300 }, { 25, 4100 }, { 27, 2200 }, { 30, 0 } };
		static const FVector2f Z[] = { { 0, 9500 }, { 3, 5200 }, { 5.5f, 1500 }, { 8, 1700 }, { 10.5f, 2900 }, { 13, 4600 }, { 16, 3400 }, { 19, 2700 }, { 22, 3000 }, { 25, 3300 }, { 27, 2900 }, { 30, 0 } };
		static const FVector2f Look[] = { { 0, -4000 }, { 3, 1500 }, { 5.5f, 4500 }, { 8, 5500 }, { 10.5f, 14000 }, { 13, 30000 }, { 16, 34000 }, { 19, 22000 }, { 22, 14000 }, { 25, 17000 }, { 27, 45000 }, { 30, 90000 } };
		static const FVector2f Aim[] = { { 0, 0 }, { 5.5f, -900 }, { 8, -1800 }, { 10.5f, -1200 }, { 14, 0 }, { 31, 0 } };
		static const FVector2f Roll[] = { { 0, 14 }, { 4, 6 }, { 7, -9 }, { 11, -4 }, { 15, 5 }, { 19, -10 }, { 23, 12 }, { 27, -4 }, { 30, 0 } };
		FVector O(0); double L = 0, A = 0, Rr = 0;
		for (int32 I = -3; I <= 3; ++I) { const float S = float(FMath::Clamp(T + I * 0.22, 0.0, 30.0)); O += FVector(PMGeo::Spline(X, S), PMGeo::Spline(Y, S), PMGeo::Spline(Z, S)); L += PMGeo::Spline(Look, S); A += PMGeo::Spline(Aim, S); Rr += PMGeo::Spline(Roll, S); }
		O /= 7.0; L /= 7.0; A /= 7.0; Rr /= 7.0;
		const double Sx = ShipX(T); FPMCameraPose C;
		C.Position = OnLane(Sx + O.X) + FVector(0, O.Y, O.Z);
		C.Target = OnLane(Sx + L) + FVector(0, A, 0);
		C.Fov = float(62.0 + 14.0 * FMath::SmoothStep(14.0, 19.0, T) + 14.0 * FMath::SmoothStep(25.0, 30.0, T)); C.Roll = float(Rr);
		return C;
	}
};
