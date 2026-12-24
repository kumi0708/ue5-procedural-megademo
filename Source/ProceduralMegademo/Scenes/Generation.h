#pragma once
#include "Geometry/Whale.h"
#include "Scenes/Beyond.h"
#include "Scenes/City.h"

/** Generation mode: how a shape of the show comes to be, from section curves to motion. The lines are cut from the real meshes. */
struct FPMGeneration
{
	enum { Kinds = 4, Stages = 5 };
	/** Whole bars at 96 BPM, so that every step falls on a beat. */
	static constexpr double Length = 30.0;
	static TConstArrayView<double> Starts() { static const double S[] = { 0.0, 5.0, 10.0, 15.0, 20.0, Length }; return S; }
	static int32 StageAt(double T) { int32 S = 0; while (S + 1 < Stages && T >= Starts()[S + 1]) { ++S; } return S; }
	/** 0..5: the stage and how far it has come. */
	static float Progress(double T) { const int32 S = StageAt(T); return S + float((FMath::Clamp(T, 0.0, Length) - Starts()[S]) / (Starts()[S + 1] - Starts()[S])); }

	struct FKind { const TCHAR* Mesh; float Size; float Lift; float Floor; float Distance; int32 Sections; };
	static const FKind& Kind(int32 K)
	{
		static const FKind All[] = { { TEXT("SM_WhaleLite"), 1.f, 0.f, -430.f, 2350.f, 64 }, { TEXT("SM_Tower10"), 0.046f, -640.f, -640.f, 2850.f, 56 }, { TEXT("SM_Ship"), 0.055f, 0.f, -420.f, 2550.f, 84 }, { TEXT("SM_Gate"), 0.030f, 0.f, -790.f, 3100.f, 72 } };
		return All[FMath::Clamp(K, 0, Kinds - 1)];
	}
	static FPMMesh Source(int32 K)
	{
		if (K == 0) { return FPMWhale(FPMWhaleParams()).BuildAll(); }
		if (K == 1) { return FPMCity::Building(10); }
		if (K == 2) { return FPMBeyond::Ship(); }
		FPMMesh M = FPMBeyond::Gate(false); M.Append(FPMBeyond::Gate(true)); return M;
	}
	static float Span(int32 K, const FBox3f& B) { return K == 1 ? B.Max.Z : K == 0 ? 1400.f : B.Max.X - B.Min.X; }
	static float Along(const FVector3f& P, int32 K, float Span)
	{
		return K == 0 ? 0.5f - P.X / Span : K == 1 ? P.Z / Span : K == 2 ? 0.5f + P.X / Span : FMath::Frac(FMath::Atan2(P.Y, P.Z) / (2.f * PI));
	}
	struct FLine { FVector3f A, B; float Along, Phase; FLinearColor Rig; };

	/** Where planes cut the triangles: the section curves of any shape. */
	static TArray<FLine> Sections(const FPMMesh& M, int32 K)
	{
		TArray<FLine> Out; const int32 N = Kind(K).Sections; const float S = Span(K, M.Bounds());
		for (int32 I = 0; I < M.Indices.Num(); I += 3)
		{
			const uint32 V[] = { M.Indices[I], M.Indices[I + 1], M.Indices[I + 2] }; float F[3];
			for (int32 J = 0; J < 3; ++J) { F[J] = Along(M.Positions[V[J]], K, S); }
			const float Lo = FMath::Min3(F[0], F[1], F[2]), Hi = FMath::Max3(F[0], F[1], F[2]);
			if (Hi - Lo > 0.5f && K == 3) { continue; }
			for (int32 L = FMath::Max(0, FMath::CeilToInt(Lo * N - 0.37f)); L < N && (L + 0.37f) / N < Hi; ++L)
			{
				const float At = (L + 0.37f) / N; FVector3f P[2]; FLinearColor C(0, 0, 0, 0); int32 Hits = 0;
				for (int32 J = 0; J < 3 && Hits < 2; ++J)
				{
					const int32 E = (J + 1) % 3; if ((F[J] < At) == (F[E] < At)) { continue; }
					const float T = (At - F[J]) / (F[E] - F[J]); P[Hits++] = FMath::Lerp(M.Positions[V[J]], M.Positions[V[E]], T); C = FMath::Lerp(M.Colors[V[J]], M.Colors[V[E]], T);
				}
				if (Hits < 2 || (P[0] - P[1]).Size() < S * 2e-5f) { continue; }
				const FVector3f Mid = (P[0] + P[1]) * 0.5f;
				const float Turn = K == 1 ? FMath::Atan2(Mid.Y, Mid.X) : K == 3 ? FMath::Atan2(Mid.X, FVector2f(Mid.Y, Mid.Z).Size() - 19000.f) : FMath::Atan2(Mid.Z, Mid.Y);
				Out.Add({ P[0], P[1], FMath::Clamp(At, 0.f, 1.f), FMath::Frac(Turn / (2.f * PI) + 1.f), C });
			}
		}
		return Out;
	}
	/** The edges of the mesh. Dense shapes are first merged on a grid until no more than Most edges are left. */
	static TArray<FLine> Edges(const FPMMesh& M, int32 K, int32 Most)
	{
		const float S = Span(K, M.Bounds());
		for (float Cell = S * 1e-5f;; Cell = FMath::Max(Cell * 1.35f, S * 5e-4f))
		{
			TMap<FIntVector, uint32> First; TArray<uint32> Id; Id.SetNumUninitialized(M.NumVertices());
			for (int32 I = 0; I < M.NumVertices(); ++I) { const FVector3f P = M.Positions[I] / Cell; Id[I] = First.FindOrAdd(FIntVector(FMath::RoundToInt(P.X), FMath::RoundToInt(P.Y), FMath::RoundToInt(P.Z)), I); }
			struct FEdge { FVector3f N; int32 Count; bool bBend; };
			TMap<uint64, FEdge> All;
			for (int32 I = 0; I < M.Indices.Num(); I += 3)
			{
				const uint32 V[] = { Id[M.Indices[I]], Id[M.Indices[I + 1]], Id[M.Indices[I + 2]] }; if (V[0] == V[1] || V[1] == V[2] || V[0] == V[2]) { continue; }
				const FVector3f N = FVector3f::CrossProduct(M.Positions[V[2]] - M.Positions[V[0]], M.Positions[V[1]] - M.Positions[V[0]]).GetSafeNormal();
				for (int32 J = 0; J < 3; ++J)
				{
					const uint32 A = FMath::Min(V[J], V[(J + 1) % 3]), B = FMath::Max(V[J], V[(J + 1) % 3]); const uint64 Key = uint64(A) << 32 | B;
					if (FEdge* E = All.Find(Key)) { ++E->Count; E->bBend |= (E->N | N) < 0.99999f; } else { All.Add(Key, { N, 1, false }); }
				}
			}
			// The diagonal of a flat panel is no edge of the shape.
			TArray<FLine> Out;
			for (const auto& E : All)
			{
				if (E.Value.Count == 2 && !E.Value.bBend) { continue; }
				const uint32 A = uint32(E.Key >> 32), B = uint32(E.Key & MAX_uint32); const FVector3f& P = M.Positions[A]; const FVector3f& Q = M.Positions[B];
				if ((P - Q).Size() < S * 2e-5f) { continue; }
				Out.Add({ P, Q, FMath::Clamp(Along((P + Q) * 0.5f, K, S), 0.f, 1.f), float((A * 2654435761u) >> 16) / 65536.f, M.Colors[A] });
				Out.Last().Phase = FMath::Frac(Out.Last().Phase);
			}
			if (Out.Num() <= Most) { return Out; }
		}
	}
};
