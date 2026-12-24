#pragma once
#include "Geometry/PMMesh.h"
#include "Scenes/PMScene.h"

/** Night city on a road graph. Centimetres; the avenue runs along X at y = 0. Shaders/City.ush repeats the street constants. */
struct FPMCity
{
	static constexpr int32 Columns = 14, Rows = 8, Kinds = 12;
	static constexpr float LotW = 3400.f, LotD = 3000.f, PitchX = 11800.f, PitchY = 7400.f, Avenue = 1700.f, HalfX = Columns * PitchX * 0.5f, HalfY = Avenue + Rows * PitchY;
	static constexpr float HeroX = HalfX + 5200.f, HeroHeight = 42000.f;

	struct FRoad { FVector2f A, B; float HalfWidth; bool bAvenue; };
	struct FLot { FVector2f Centre; int32 Kind; float Yaw, Id, Stretch; bool bFront; };
	struct FCar { FTransform Xform; float Start, Speed, Length, Id; };
	struct FSign { FTransform Xform; FVector2f Size; float Id; int32 Lot; };

	/** Edges of the street graph: one avenue, the cross streets and the lanes between rows of blocks. */
	static TArray<FRoad> Roads()
	{
		TArray<FRoad> R;
		R.Add({ FVector2f(-HalfX, 0), FVector2f(HalfX, 0), 1350.f, true });
		for (int32 I = 0; I <= Columns; ++I) { const float X = -HalfX + I * PitchX; R.Add({ FVector2f(X, -HalfY), FVector2f(X, HalfY), 550.f, false }); }
		for (int32 S : { -1, 1 }) { for (int32 J = 1; J <= Rows; ++J) { const float Y = S * (Avenue + J * PitchY - 700.f); R.Add({ FVector2f(-HalfX, Y), FVector2f(HalfX, Y), 450.f, false }); } }
		return R;
	}

	static float KindHeight(int32 K) { static const float H[Kinds] = { 26, 34, 44, 56, 70, 86, 104, 124, 148, 176, 208, 246 }; return H[K] * 100.f; }

	static const TArray<FLot>& Lots()
	{
		static const TArray<FLot> All = []()
		{
			TArray<FLot> L; FRandomStream R(4100);
			for (int32 S : { -1, 1 }) { for (int32 J = 0; J < Rows; ++J) { for (int32 I = 0; I < Columns; ++I) { for (int32 A = 0; A < 3; ++A) { for (int32 B = 0; B < 2; ++B)
			{
				const FVector2f C(-HalfX + I * PitchX + 800.f + (A + 0.5f) * LotW, S * (Avenue + J * PitchY + (B + 0.5f) * LotD));
				// Two centres of height along the avenue; the front row stays lower so that the street can breathe.
				auto Hill = [&C](float X, float RX, float RY) { return FMath::Exp(-(FMath::Square((C.X - X) / RX) + FMath::Square(C.Y / RY))); };
				const float Core = Hill(-30000.f, 26000.f, 22000.f) + 0.9f * Hill(42000.f, 22000.f, 26000.f);
				const bool bFront = J == 0 && B == 0;
				const float Want = 24.f + (bFront ? 95.f : 235.f) * FMath::Min(Core, 1.f) * FMath::Pow(R.FRand(), 0.75f) + 34.f * R.FRand();
				int32 K = 0; while (K + 1 < Kinds && KindHeight(K + 1) < Want * 100.f) { ++K; }
				L.Add({ C, K, R.FRand() < 0.5f ? 0.f : 180.f, R.FRand(), 0.94f + 0.14f * R.FRand(), bFront });
			} } } } }
			return L;
		}();
		return All;
	}

	// ---- Buildings ----
	static TArray<FVector2f> Outline(float W, float D, float Cut, int32 Arc)
	{
		TArray<FVector2f> P;
		const FVector2f C[] = { { 1, 1 }, { -1, 1 }, { -1, -1 }, { 1, -1 } };
		for (int32 I = 0; I < 4; ++I)
		{
			for (int32 K = 0; K <= Arc; ++K)
			{
				const float A = (I + float(K) / Arc) * PI * 0.5f;
				P.Add(FVector2f(C[I].X * (W * 0.5f - Cut), C[I].Y * (D * 0.5f - Cut)) + FVector2f(FMath::Cos(A), FMath::Sin(A)) * Cut);
			}
		}
		return P;
	}
	/** While a tower is built for fracture, the index count after each convex part is noted here. */
	static TArray<int32>*& Seams() { static thread_local TArray<int32>* P = nullptr; return P; }
	static void Seam(const FPMMesh& M) { if (Seams()) { Seams()->Add(M.Indices.Num()); } }
	static void Paint(FPMMesh& M, const FLinearColor& C) { for (FLinearColor& K : M.Colors) { K = C; } }
	static void Solid(FPMMesh& M, TConstArrayView<FVector2f> Shape, float Z0, float Z1, const FLinearColor& C)
	{
		FPMMesh S = PMGeo::Extrude(Shape, Z1 - Z0); Paint(S, C); M.Append(S, FTransform3f(FVector3f(0, 0, Z0))); Seam(M);
	}
	static void Box(FPMMesh& M, const FVector3f& C, const FVector3f& Size, const FLinearColor& Col, float Yaw = 0.f)
	{
		const FVector2f S[] = { { -Size.X * 0.5f, -Size.Y * 0.5f }, { Size.X * 0.5f, -Size.Y * 0.5f }, { Size.X * 0.5f, Size.Y * 0.5f }, { -Size.X * 0.5f, Size.Y * 0.5f } };
		FPMMesh B = PMGeo::Extrude(S, Size.Z); Paint(B, Col);
		M.Append(B, FTransform3f(FQuat4f(FVector3f::UpVector, Yaw), C - FVector3f(0, 0, Size.Z * 0.5f))); Seam(M);
	}

	/** Podium with shops, set-back tiers with ledges and fins, a crown and machinery on the roof. */
	static FPMMesh Building(int32 Kind, TArray<int32>* Parts = nullptr)
	{
		TGuardValue<TArray<int32>*> Noting(Seams(), Parts);
		const FLinearColor Glass(0, 0, 0, 1), Shop(0, 1, 0, 1), Trim(1, 0, 0, 1), Line(1, 0, 1, 1), Beacon(1, 1, 0, 1);
		FPMMesh M; FRandomStream R(6200 + Kind * 17);
		const float Top = KindHeight(Kind), Podium = 940.f + 470.f * (Kind % 2);
		Solid(M, Outline(3300, 2900, 60, 1), 0, Podium, Shop);
		for (float Z = 470.f; Z <= Podium + 1.f; Z += 470.f) { Solid(M, Outline(3380, 2980, 60, 1), Z - 45.f, Z + 25.f, Trim); }
		const int32 Tiers = Kind < 3 ? 1 : Kind < 7 ? 2 : 3;
		float W = R.FRandRange(2550.f, 3000.f), D = R.FRandRange(2200.f, 2600.f), Z = Podium + 25.f;
		const int32 Arc = Kind % 3 == 2 ? 6 : 1; const float Cut = Kind % 3 == 0 ? 70.f : Kind % 3 == 1 ? 480.f : 760.f;
		const bool bFins = Kind % 4 != 1, bLedges = Kind % 4 != 2;
		for (int32 T = 0; T < Tiers; ++T)
		{
			const float End = T + 1 == Tiers ? Top : Podium + (Top - Podium) * (Tiers == 2 ? 0.62f : T == 0 ? 0.48f : 0.80f);
			const TArray<FVector2f> P = Outline(W, D, FMath::Min(Cut, D * 0.35f), Arc);
			Solid(M, P, Z, End, Glass);
			if (bLedges) { for (float L = Z + 1440.f; L < End - 400.f; L += 1440.f) { Solid(M, Outline(W + 60, D + 60, FMath::Min(Cut, D * 0.35f) + 20, Arc), L - 26.f, L + 26.f, Trim); } }
			Solid(M, Outline(W + 90, D + 90, FMath::Min(Cut, D * 0.35f) + 20, Arc), End - 130.f, End + 70.f, Trim);
			Solid(M, Outline(W + 110, D + 110, FMath::Min(Cut, D * 0.35f) + 30, Arc), End - 34.f, End - 8.f, Line);
			if (bFins)
			{
				for (int32 I = 0; I < P.Num(); ++I)
				{
					const FVector2f A = P[I], B = P[(I + 1) % P.Num()], E = B - A; const float Len = E.Size();
					if (Len < 400.f) { continue; }
					const int32 N = FMath::Max(1, FMath::RoundToInt(Len / 480.f)); const FVector2f Out = FVector2f(E.Y, -E.X) / Len;
					for (int32 K = 0; K <= N; ++K) { const FVector2f Q = A + E * (float(K) / N) + Out * 12.f; Box(M, FVector3f(Q.X, Q.Y, (Z + End) * 0.5f), FVector3f(26, 58, End - Z - 140.f), Trim, FMath::Atan2(E.Y, E.X)); }
				}
			}
			Z = End + 60.f;
			if (T + 1 < Tiers) { W *= R.FRandRange(0.74f, 0.86f); D *= R.FRandRange(0.76f, 0.88f); }
		}
		for (int32 I = 0; I < 9; ++I) { const FVector3f S(R.FRandRange(150, 420), R.FRandRange(150, 380), R.FRandRange(110, 330)); Box(M, FVector3f(R.FRandRange(-0.32f, 0.32f) * W, R.FRandRange(-0.32f, 0.32f) * D, Z + S.Z * 0.5f), S, Trim); }
		if (Kind % 2 == 0 && Kind < 6)
		{
			const FVector2f Tank[] = { { 0, 0 }, { 170, 0 }, { 170, 260 }, { 150, 300 }, { 0, 370 } };
			FPMMesh S = PMGeo::Revolve(Tank, 18); Paint(S, Trim); M.Append(S, FTransform3f(FVector3f(W * 0.22f, -D * 0.2f, Z + 130))); Seam(M);
			for (int32 I = 0; I < 4; ++I) { Box(M, FVector3f(W * 0.22f + (I & 1 ? 110 : -110), -D * 0.2f + (I & 2 ? 110 : -110), Z + 65), FVector3f(22, 22, 130), Trim); }
		}
		if (Kind >= 5)
		{
			const float Mast = 900.f + 160.f * Kind;
			Box(M, FVector3f(0, 0, Z + 130), FVector3f(W * 0.45f, D * 0.45f, 260), Trim);
			Box(M, FVector3f(0, 0, Z + 260 + Mast * 0.3f), FVector3f(70, 70, Mast * 0.6f), Trim);
			Box(M, FVector3f(0, 0, Z + 260 + Mast * 0.75f), FVector3f(26, 26, Mast * 0.5f), Trim);
			Box(M, FVector3f(0, 0, Z + 280 + Mast), FVector3f(60, 60, 60), Beacon);
		}
		if (!Parts) { M.RemoveDegenerates(); }
		return M;
	}

	/** The landmark that closes the avenue: a rounded square turned by 130 degrees, with ribs that follow the twist. */
	static FPMMesh Hero()
	{
		auto At = [](float U, float A, float Grow)
		{
			const float S = 2500.f * (1.f - 0.62f * FMath::Pow(U, 1.35f)) + Grow, C = FMath::Cos(A), N = FMath::Sin(A);
			const float R = S / FMath::Pow(FMath::Pow(FMath::Abs(C), 5.f) + FMath::Pow(FMath::Abs(N), 5.f), 0.2f), B = A + U * 2.27f;
			return FVector3f(R * FMath::Cos(B), R * FMath::Sin(B), U * HeroHeight);
		};
		FPMMesh M = PMGeo::Parametric(150, 120, [&](float U, float V) { return At(U, FMath::Fmod(V, 1.f) * 2.f * PI, 0.f); });
		if (FVector3f::DotProduct(M.Normals[60 * 121 + 7], M.Positions[60 * 121 + 7] * FVector3f(1, 1, 0)) < 0) { M.FlipWinding(); M.ComputeNormals(); M.ComputeTangents(); }
		for (FVector2f& Uv : M.UVs) { Uv = FVector2f(Uv.Y * 14400.f, Uv.X * HeroHeight); }
		Paint(M, FLinearColor(0, 0, 0, 1));
		for (int32 I = 0; I < 16; ++I)
		{
			TArray<FVector3f> Path; TArray<float> Rad;
			for (int32 K = 0; K <= 90; ++K) { Path.Add(At(K / 90.f, (I + 0.5f) / 16.f * 2.f * PI, 20.f)); Rad.Add(I % 4 == 0 ? 60.f : 34.f); }
			FPMMesh Rib = PMGeo::Sweep(Path, Rad, 6); Paint(Rib, FLinearColor(1, 0, I % 4 == 0 ? 1.f : 0.f, 1)); M.Append(Rib);
		}
		Solid(M, Outline(2300, 2300, 700, 6), HeroHeight - 60, HeroHeight + 500, FLinearColor(1, 0, 1, 1));
		Box(M, FVector3f(0, 0, HeroHeight + 3000), FVector3f(110, 110, 5000), FLinearColor(1, 0, 0, 1));
		Box(M, FVector3f(0, 0, HeroHeight + 5550), FVector3f(160, 160, 160), FLinearColor(1, 1, 0, 1));
		return M;
	}

	// ---- Vehicles ----
	/** Red: 0 paint, 0.5 glass, 1 lamp. Green: 1 head lamp, 0 tail lamp. Blue: 1 rubber. Nose along +X, wheels on z = 0. */
	static FPMMesh Car()
	{
		FPMMesh M;
		auto Loft = [&M](float X0, float X1, float Lo, TConstArrayView<FVector2f> Width, TConstArrayView<FVector2f> High, int32 NU, const FLinearColor& C)
		{
			FPMMesh S = PMGeo::Parametric(NU, 18, [&](float U, float V)
			{
				const float T = 0.5f - 0.5f * FMath::Cos(U * PI), A = FMath::Fmod(V, 1.f) * 2.f * PI, End = FMath::Pow(FMath::Max(0.f, 1.f - FMath::Pow(FMath::Abs(2.f * T - 1.f), 10.f)), 0.5f);
				auto Round = [](float X) { return FMath::Sign(X) * FMath::Pow(FMath::Abs(X), 0.5f); };
				const float W = PMGeo::Spline(Width, T) * End, H = PMGeo::Spline(High, T), Mid = (Lo + H) * 0.5f;
				return FVector3f(FMath::Lerp(X0, X1, T), Round(FMath::Cos(A)) * W, Mid + Round(FMath::Sin(A)) * (H - Lo) * 0.5f * End);
			});
			if (S.SignedVolume() < 0) { S.FlipWinding(); S.ComputeNormals(); S.ComputeTangents(); }
			Paint(S, C); M.Append(S);
		};
		const FVector2f BodyW[] = { { 0, 80 }, { 0.15f, 90 }, { 0.6f, 92 }, { 1, 78 } }, BodyH[] = { { 0, 88 }, { 0.25f, 92 }, { 0.6f, 86 }, { 0.85f, 74 }, { 1, 60 } };
		const FVector2f CabW[] = { { 0, 66 }, { 0.5f, 74 }, { 1, 66 } }, CabH[] = { { 0, 96 }, { 0.3f, 138 }, { 0.6f, 140 }, { 1, 88 } };
		Loft(-228, 228, 24, BodyW, BodyH, 18, FLinearColor(0, 0, 0, 1));
		Loft(-170, 112, 70, CabW, CabH, 14, FLinearColor(0.5f, 0, 0, 1));
		for (int32 S : { -1, 1 })
		{
			Box(M, FVector3f(221, S * 56.f, 58), FVector3f(14, 34, 9), FLinearColor(1, 1, 0, 1));
			Box(M, FVector3f(-224, S * 54.f, 76), FVector3f(12, 44, 8), FLinearColor(1, 0, 0, 1));
			for (float X : { -138.f, 142.f })
			{
				TArray<FVector2f> Disc; for (int32 I = 0; I < 16; ++I) { Disc.Add(FVector2f(FMath::Cos(I * PI / 8), FMath::Sin(I * PI / 8)) * 33.f); }
				FPMMesh Wheel = PMGeo::Extrude(Disc, 22.f); Paint(Wheel, FLinearColor(0, 0, 1, 1));
				M.Append(Wheel, FTransform3f(FQuat4f(FVector3f(1, 0, 0), PI * 0.5f), FVector3f(X, S * 82.f + 11.f, 33.f)));
			}
		}
		M.RemoveDegenerates();
		return M;
	}
	/** Cars in one lane share a speed, so they never meet. Flying lanes cross at different heights. Traffic keeps left. */
	static TArray<FCar> Traffic(float Density)
	{
		TArray<FCar> Out; FRandomStream R(5300);
		auto Lane = [&](const FVector& From, float Yaw, float Length, int32 Count, float Speed)
		{
			const int32 N = FMath::Max(1, FMath::RoundToInt(Count * (From.Z == 0.0 ? 1.f : Density)));   // the avenue is the same at every quality: the collapse simulates these cars
			for (int32 I = 0; I < N; ++I) { Out.Add({ FTransform(FRotator(0, Yaw, 0), From), (I + 0.55f * R.FRand()) / N, Speed, Length, R.FRand() }); }
		};
		const float L = HalfX * 2.f;
		static const float Y[] = { 430.f, 800.f, 1150.f }, V[] = { 1900.f, 1600.f, 1300.f };
		for (int32 K = 0; K < 3; ++K) { Lane(FVector(-HalfX, -Y[K], 0), 0, L, 42, V[K]); Lane(FVector(HalfX, Y[K], 0), 180, L, 42, V[K]); }
		for (int32 K = 0; K < 2; ++K) { Lane(FVector(-HalfX, -760, 6400 + K * 2900), 0, L, 46, 3600 + K * 500); Lane(FVector(HalfX, 760, 6900 + K * 2900), 180, L, 46, 3300 + K * 500); }
		for (int32 I = 1; I < Columns; I += 2)
		{
			const float X = -HalfX + I * PitchX;
			Lane(FVector(X + 260, -HalfY, 8100 + (I % 4) * 260), 90, HalfY * 2, 22, 3000); Lane(FVector(X - 260, HalfY, 11200 + (I % 4) * 260), -90, HalfY * 2, 22, 3200);
		}
		// Side streets wait at a red light: Speed 0, Start 0.
		for (int32 I = 1; I < Columns; ++I) { for (int32 S : { -1, 1 }) { const int32 N = 1 + R.RandHelper(4); for (int32 K = 0; K < N; ++K)
		{
			Out.Add({ FTransform(FRotator(0, -90.f * S, 0), FVector(-HalfX + I * PitchX - S * 270.f, S * (2480.f + K * 640.f), 0)), 0.f, 0.f, 1.f, R.FRand() });
		} } }
		return Out;
	}

	/** Red 1 marks the lamp. The arm points along +X. */
	static FPMMesh Lamp()
	{
		FPMMesh M;
		const FVector3f Path[] = { { 0, 0, 0 }, { 0, 0, 400 }, { 0, 0, 780 }, { 40, 0, 880 }, { 130, 0, 925 }, { 260, 0, 935 } }; const float Rad[] = { 12, 9, 7, 6, 5, 5 };
		M = PMGeo::Sweep(Path, Rad, 10); Paint(M, FLinearColor(0, 0, 0, 1));
		Box(M, FVector3f(300, 0, 936), FVector3f(120, 34, 12), FLinearColor(0, 0, 0, 1));
		Box(M, FVector3f(300, 0, 927), FVector3f(104, 26, 7), FLinearColor(1, 0, 0, 1));
		return M;
	}
	static TArray<FTransform> Lamps()
	{
		TArray<FTransform> Out;
		for (int32 I = 0; I < Columns; ++I) { for (int32 K = 0; K < 3; ++K) { for (int32 S : { -1, 1 }) { Out.Add(FTransform(FRotator(0, -90.f * S, 0), FVector(-HalfX + I * PitchX + 2500.f + K * 3400.f, S * 1440.f, 15))); } } }
		for (const FRoad& Rd : Roads())
		{
			if (Rd.bAvenue || Rd.A.X != Rd.B.X) { continue; }
			for (int32 J = 0; J < Rows; ++J) { for (int32 S : { -1, 1 }) { Out.Add(FTransform(FRotator(0, S > 0 ? 180 : 0, 0), FVector(Rd.A.X + S * 700.f, S * (Avenue + J * PitchY + 3000.f), 15))); } }
		}
		return Out;
	}

	/** Blade signs stand out over the pavement, boards sit on the podium. The lit faces look along local X. */
	static TArray<FSign> Signs()
	{
		TArray<FSign> Out; FRandomStream R(9700);
		for (int32 LotId = 0; LotId < Lots().Num(); ++LotId)
		{
			const FLot& L = Lots()[LotId];
			if (!L.bFront) { continue; }
			const float S = FMath::Sign(L.Centre.Y), Podium = 940.f + 470.f * (L.Kind % 2);
			const int32 N = 2 + R.RandHelper(3);
			for (int32 K = 0; K < N; ++K)
			{
				const float W = R.FRandRange(1.1f, 2.1f), H = R.FRandRange(3.f, 9.f), Z = 420.f + R.FRand() * 300.f + H * 50.f;
				Out.Add({ FTransform(FRotator::ZeroRotator, FVector(L.Centre.X + (K + 0.5f - N * 0.5f) * 3000.f / N, S * (Avenue - W * 50.f + 30.f), Z), FVector(0.22f, W, H)), FVector2f(W, H), R.FRand(), LotId });
			}
			if (R.FRand() < 0.62f)
			{
				const float W = R.FRandRange(9.f, 24.f), H = R.FRandRange(6.f, 12.f);
				Out.Add({ FTransform(FRotator(0, -90.f * S, 0), FVector(L.Centre.X, S * (Avenue + 100.f), Podium + 140.f + H * 50.f), FVector(0.4f, W, H)), FVector2f(W, H), R.FRand(), LotId });
			}
		}
		return Out;
	}

	// ---- Camera ----
	static FPMCameraPose Camera(double T)
	{
		static const FVector2f X[] = { { -1, -90000 }, { 0, -86000 }, { 6, -56000 }, { 11, -38000 }, { 15, -27500 }, { 17.5f, -21500 }, { 24, -7200 }, { 27, 500 }, { 31, 17500 } };
		static const FVector2f Z[] = { { -1, 33000 }, { 0, 32000 }, { 6, 22000 }, { 11, 8600 }, { 15, 1500 }, { 17.5f, 270 }, { 24, 230 }, { 27, 1700 }, { 31, 12500 } };
		static const FVector2f Pitch[] = { { -1, -34 }, { 0, -33 }, { 6, -25 }, { 11, -12 }, { 15, -3 }, { 17.5f, 3 }, { 24, 6 }, { 27, 13 }, { 31, 4 } };
		FVector P(0); double A = 0;
		for (int32 I = -3; I <= 3; ++I) { const float S = float(FMath::Clamp(T + I * 0.18, -1.0, 31.0)); P += FVector(PMGeo::Spline(X, S), 0, PMGeo::Spline(Z, S)); A += PMGeo::Spline(Pitch, S); }
		P /= 7.0; A = FMath::DegreesToRadians(A / 7.0);
		P.Y = 130.0 * FMath::Sin(T * 0.5);
		const double Yaw = 0.05 * FMath::Sin(T * 0.37 + 1.0);
		FPMCameraPose C;
		C.Position = P;
		C.Target = P + FVector(FMath::Cos(A) * FMath::Cos(Yaw), FMath::Cos(A) * FMath::Sin(Yaw), FMath::Sin(A)) * 1000.0;
		C.Fov = float(62.0 + 12.0 * FMath::SmoothStep(10.0, 17.0, T));
		C.Roll = float(3.0 * FMath::Sin(T * 0.5 + 0.6) * (1.0 - FMath::SmoothStep(13.0, 17.0, T)));
		return C;
	}
	/** Keeps a visitor out of the buildings. */
	static FVector PushOut(FVector P)
	{
		for (const FLot& L : Lots())
		{
			const double DX = P.X - L.Centre.X, DY = P.Y - L.Centre.Y, RX = 1800.0 - FMath::Abs(DX), RY = 1600.0 - FMath::Abs(DY), RZ = KindHeight(L.Kind) * L.Stretch + 500.0 - P.Z;
			if (RX <= 0 || RY <= 0 || RZ <= 0) { continue; }
			if (RZ < RX && RZ < RY) { P.Z += RZ; } else if (RX < RY) { P.X += FMath::Sign(DX) * RX; } else { P.Y += FMath::Sign(DY) * RY; }
		}
		return P;
	}
};
