#pragma once
#include "Algo/Reverse.h"
#include "Scenes/City.h"

/** The city breaks. Rigid bodies are solved once by the generator (Chaos, fixed step) and stored, so that any moment can be shown. Shaders/City.ush repeats Hit(). */
struct FPMCollapse
{
	static constexpr float Seconds = 28.f, FrameRate = 15.f, WaveSpeed = 15500.f, WaveStart = 0.3f, LiftAt = 18.4f;
	static constexpr int32 Frames = int32(Seconds * FrameRate) + 2, GroundCars = 252;

	/** When the shock front reaches a place, in chapter seconds. */
	static float Hit(const FVector2f& P) { return WaveStart + (P - FVector2f(FPMCity::HeroX, 0)).Size() / WaveSpeed; }

	/** Simulated time runs slow while the towers around the camera hang in the air, and catches the beat at 10 s. */
	static float SimTime(double T)
	{
		auto Rate = [](double X) { return 1.0 - 0.82 * (FMath::SmoothStep(7.0, 7.6, X) - FMath::SmoothStep(9.5, 10.1, X)); };
		if (T <= 7.0) { return float(FMath::Max(T, 0.0)); }
		static const double Slow = [&Rate]() { double S = 0; for (int32 I = 0; I < 310; ++I) { S += Rate(7.0 + (I + 0.5) * 0.01) * 0.01; } return S; }();
		if (T >= 10.1) { return float(7.0 + Slow + T - 10.1); }
		double S = 7.0; const int32 N = 60; const double H = (T - 7.0) / N;
		for (int32 I = 0; I < N; ++I) { S += Rate(7.0 + (I + 0.5) * H) * H; }
		return float(S);
	}

	/** Lots that break into rigid pieces: those the camera sees from the street. The rest of the city sinks into the dust. */
	static bool IsFractured(const FPMCity::FLot& L)
	{
		const float Y = FMath::Abs(L.Centre.Y);
		return L.bFront ? L.Centre.X > -2500.f && L.Centre.X < 44000.f : Y < FPMCity::Avenue + 2.f * FPMCity::LotD && L.Centre.X > 9000.f && L.Centre.X < 34000.f;
	}

	// ---- Fracture ----
	struct FPiece { TArray<FVector3f> Hull; };
	struct FFracture { FPMMesh Mesh; TArray<FVector2f> Ids; TArray<FPiece> Pieces; };
	struct FVert { FVector3f P, N; FVector2f Uv; FLinearColor C; };
	using FPoly = TArray<FVert, TInlineAllocator<12>>;

	/** Cuts a closed convex solid and closes the wound. Colour (0,0,1) marks the new faces. */
	static void Clip(TArray<FPoly>& Solid, const FVector3f& N, float D)
	{
		TArray<FPoly> Out; TArray<FVector3f> Rim; bool bCut = false;
		for (const FPoly& Poly : Solid)
		{
			FPoly R;
			for (int32 I = 0; I < Poly.Num(); ++I)
			{
				const FVert &A = Poly[I], &B = Poly[(I + 1) % Poly.Num()];
				const float Da = FVector3f::DotProduct(A.P, N) - D, Db = FVector3f::DotProduct(B.P, N) - D;
				if (Da <= 0) { R.Add(A); } else { bCut = true; }
				if ((Da < 0 && Db > 0) || (Da > 0 && Db < 0))
				{
					const float T = Da / (Da - Db);
					FVert V; V.P = FMath::Lerp(A.P, B.P, T); V.N = A.N; V.Uv = FMath::Lerp(A.Uv, B.Uv, T); V.C = A.C;
					R.Add(V); Rim.Add(V.P);
				}
			}
			if (R.Num() >= 3) { Out.Add(R); }
		}
		if (bCut && Rim.Num() >= 3)
		{
			FVector3f Mid(0), U, W; for (const FVector3f& P : Rim) { Mid += P; } Mid /= Rim.Num();
			N.FindBestAxisVectors(U, W);
			Rim.Sort([&](const FVector3f& A, const FVector3f& B) { return FMath::Atan2((A - Mid).Dot(W), (A - Mid).Dot(U)) < FMath::Atan2((B - Mid).Dot(W), (B - Mid).Dot(U)); });
			FPoly Cap;
			for (const FVector3f& P : Rim) { if (!Cap.Num() || ((P - Cap.Last().P).SizeSquared() > 0.25f && (P - Cap[0].P).SizeSquared() > 0.25f)) { FVert V; V.P = P; V.N = N; V.Uv = FVector2f(P.X + P.Y, P.Z); V.C = FLinearColor(0, 0, 1, 1); Cap.Add(V); } }
			if (Cap.Num() >= 3)
			{
				// The whole outline decides which way it turns: neighbouring points often lie on one line.
				FVector3f Turn(0); for (int32 I = 1; I + 1 < Cap.Num(); ++I) { Turn += FVector3f::CrossProduct(Cap[I + 1].P - Cap[0].P, Cap[I].P - Cap[0].P); }
				if (Turn.Dot(N) < 0) { Algo::Reverse(Cap); }
				Out.Add(Cap);
			}
		}
		Solid = MoveTemp(Out);
	}

	/** Voronoi cells cut through every convex part of a tower, so that the closed pieces look exactly like the intact building. */
	static FFracture Fracture(int32 Kind)
	{
		FFracture Out; TArray<int32> Ends; const FPMMesh Whole = FPMCity::Building(Kind, &Ends); const FBox3f Box = Whole.Bounds();
		TArray<TArray<FPoly>> Parts; TArray<FBox3f> Bounds; int32 At = 0;
		for (int32 End : Ends)
		{
			TArray<FPoly>& S = Parts.AddDefaulted_GetRef(); FBox3f B(ForceInit);
			for (; At < End; At += 3)
			{
				FPoly T; for (int32 K = 0; K < 3; ++K) { const uint32 V = Whole.Indices[At + K]; T.Add({ Whole.Positions[V], Whole.Normals[V], Whole.UVs[V], Whole.Colors[V] }); B += Whole.Positions[V]; }
				if (FVector3f::CrossProduct(T[2].P - T[0].P, T[1].P - T[0].P).SizeSquared() > 1e-4f) { S.Add(T); }
			}
			Bounds.Add(B);
		}
		FRandomStream R(8100 + Kind * 31); TArray<FVector3f> Sites;
		const float Top = FPMCity::KindHeight(Kind); const int32 Layers = FMath::Max(3, FMath::RoundToInt(Top / 1050.f));
		for (int32 L = 0; L < Layers; ++L) { const int32 N = 5 + R.RandHelper(4); const float Turn = R.FRand() * 2.f * PI; for (int32 I = 0; I < N; ++I)
		{
			const float A = Turn + (I + 0.6f * R.FRand()) / N * 2.f * PI, Q = I == 0 ? 0.1f : R.FRandRange(0.45f, 0.95f);
			Sites.Add(FVector3f(FMath::Cos(A) * Q * 1500.f, FMath::Sin(A) * Q * 1300.f, (L + R.FRandRange(0.12f, 0.88f)) * Top / Layers));
		} }
		for (int32 I = 0; I < Sites.Num(); ++I)
		{
			TArray<TPair<float, int32>> Near;
			for (int32 J = 0; J < Sites.Num(); ++J) { const float D = (Sites[J] - Sites[I]).Size(); if (J != I && D < 6500.f) { Near.Emplace(D, J); } }
			Near.Sort([](const auto& A, const auto& B) { return A.Key < B.Key; });
			FPiece Piece; TArray<FVector3f> Trim; const int32 Id = Out.Pieces.Num();
			for (int32 P = 0; P < Parts.Num(); ++P)
			{
				TArray<FPoly> S; bool bGone = false; FBox3f B = Bounds[P];
				for (const auto& Pair : Near)
				{
					const FVector3f N = (Sites[Pair.Value] - Sites[I]).GetSafeNormal(), M = (Sites[Pair.Value] + Sites[I]) * 0.5f; const float D = M.Dot(N);
					const float Mid = B.GetCenter().Dot(N), Ext = B.GetExtent().Dot(N.GetAbs());
					if (Mid - Ext >= D) { bGone = true; break; }
					if (Mid + Ext <= D) { continue; }
					if (!S.Num()) { S = Parts[P]; }
					Clip(S, N, D);
					if (!S.Num()) { bGone = true; break; }
				}
				if (bGone) { continue; }
				if (!S.Num()) { S = Parts[P]; }
				for (const FPoly& Poly : S)
				{
					const int32 Base = Out.Mesh.NumVertices();
					FVector3f T, W; Poly[0].N.FindBestAxisVectors(T, W);
					for (const FVert& V : Poly) { Out.Mesh.AddVertex(V.P, V.Uv, V.C); Out.Mesh.Normals.Add(V.N); Out.Mesh.Tangents.Add(T); Out.Ids.Add(FVector2f(Id, 0)); (Poly[0].C.R < 0.5f ? Piece.Hull : Trim).Add(V.P); }
					for (int32 K = 1; K + 1 < Poly.Num(); ++K) { if (FVector3f::CrossProduct(Poly[K + 1].P - Poly[0].P, Poly[K].P - Poly[0].P).Size() > 0.05f) { Out.Mesh.AddTriangle(Base, Base + K, Base + K + 1); } }
				}
			}
			if (Piece.Hull.Num() < 4) { Piece.Hull = MoveTemp(Trim); }
			if (Piece.Hull.Num() >= 4) { Out.Pieces.Add(MoveTemp(Piece)); }
		}
		return Out;
	}
	/** How a building outside the simulated street goes down: it drops into the dust and leans. */
	static FTransform Sink(const FPMCity::FLot& L, float S)
	{
		const FTransform Rest(FRotator(0, L.Yaw, 0), FVector(L.Centre.X, L.Centre.Y, 0), FVector(1, 1, L.Stretch));
		const float A = S - Hit(L.Centre) - 0.25f - 0.9f * FMath::Frac(L.Id * 31.f);
		if (A <= 0) { return Rest; }
		const float Height = FPMCity::KindHeight(L.Kind) * L.Stretch + 2500.f, Left = 300.f + 1500.f * FMath::Square(FMath::Frac(L.Id * 77.f));
		const float Drop = FMath::Min(330.f * A * A, Height - Left), Lean = 13.f * FMath::SmoothStep(0.f, 5.f, A);
		const FRotator Tilt(Lean * (FMath::Frac(L.Id * 13.f) * 2.f - 0.7f), L.Yaw, Lean * (FMath::Frac(L.Id * 41.f) * 2.f - 1.f));
		return FTransform(Tilt, FVector(L.Centre.X, L.Centre.Y, -Drop), Rest.GetScale3D());
	}
	static FTransform SinkHero(float S)
	{
		const float A = FMath::Max(0.f, S - 0.5f);
		return FTransform(FRotator(14.f * FMath::Square(FMath::Min(A / 9.f, 1.f)), 0, -24.f * FMath::Square(FMath::Min(A / 9.f, 1.f))), FVector(FPMCity::HeroX, 0, -FMath::Min(190.f * A * A, FPMCity::HeroHeight + 7000.f)));
	}

	// ---- Camera ----
	/** Continues the climb of the last chapter, meets the wave, flees down the avenue and rises out of the dust. */
	static FPMCameraPose Camera(double T)
	{
		static const FVector2f X[] = { { -1, 8600 }, { 0, 13050 }, { 2, 19000 }, { 3.6f, 19500 }, { 5.4f, 11000 }, { 7.5f, 1500 }, { 10, -2200 }, { 14, -5600 }, { 17, -10000 }, { 21, -15500 }, { 31, -22000 } };
		static const FVector2f Z[] = { { -1, 6200 }, { 0, 9450 }, { 2, 14000 }, { 3.6f, 13500 }, { 5.4f, 7600 }, { 7.5f, 1900 }, { 10, 900 }, { 14, 2300 }, { 17, 9000 }, { 21, 14200 }, { 31, 17500 } };
		static const FVector2f Pitch[] = { { -1, 8 }, { 0, 5.5f }, { 2, 0 }, { 3.6f, -5 }, { 5.4f, -4 }, { 7.5f, 9 }, { 10, 13 }, { 14, 8 }, { 17, -7 }, { 21, -14 }, { 26, -7 }, { 31, 8 } };
		FVector P(0); double A = 0;
		for (int32 I = -3; I <= 3; ++I) { const float S = float(FMath::Clamp(T + I * 0.18, -1.0, 31.0)); P += FVector(PMGeo::Spline(X, S), 0, PMGeo::Spline(Z, S)); A += PMGeo::Spline(Pitch, S); }
		P /= 7.0; A = A / 7.0;
		P.Y = 130.0 * FMath::Sin((T + 30.0) * 0.5);
		double Yaw = FMath::RadiansToDegrees(0.05 * FMath::Sin((T + 30.0) * 0.37 + 1.0)), Roll = 0;
		// The ground hits back: when the light strikes, when the front passes, and as the towers land.
		static const FVector2f Shocks[] = { { 0.05f, 0.5f }, { 5.1f, 1.f }, { 10.f, 0.8f }, { 12.5f, 0.5f }, { 15.f, 0.35f } };
		for (const FVector2f& K : Shocks)
		{
			const double U = T - K.X; if (U < 0) { continue; }
			const double E = K.Y * FMath::Min(U * 12.0, 1.0) * FMath::Exp(-U * 1.7);
			A += E * 0.9 * FMath::Sin(U * 37.0); Yaw += E * 0.7 * FMath::Sin(U * 31.0 + 1.0); Roll += E * 1.3 * FMath::Sin(U * 23.0);
		}
		FPMCameraPose C;
		C.Position = P; C.Target = P + FRotator(A, Yaw, 0).Vector() * 6000.0; C.Fov = 74.f; C.Roll = float(Roll);
		return C;
	}
};
