#include "Geometry/PMMesh.h"
#include "Misc/Crc.h"
#include "Algo/BinarySearch.h"

int32 FPMMesh::AddVertex(const FVector3f& P, const FVector2f& UV, const FLinearColor& C)
{
	Positions.Add(P); UVs.Add(UV); Colors.Add(C);
	return Positions.Num() - 1;
}

void FPMMesh::Append(const FPMMesh& O, const FTransform3f& X)
{
	const uint32 Base = Positions.Num();
	for (const FVector3f& P : O.Positions) { Positions.Add(X.TransformPosition(P)); }
	for (const FVector3f& N : O.Normals) { Normals.Add(X.TransformVectorNoScale(N)); }
	for (const FVector3f& T : O.Tangents) { Tangents.Add(X.TransformVectorNoScale(T)); }
	UVs.Append(O.UVs);
	Colors.Append(O.Colors);
	Indices.Reserve(Indices.Num() + O.Indices.Num());
	for (uint32 I : O.Indices) { Indices.Add(Base + I); }
}

void FPMMesh::FlipWinding()
{
	for (int32 I = 0; I + 2 < Indices.Num(); I += 3) { Swap(Indices[I + 1], Indices[I + 2]); }
}

static FVector3f FaceCross(const FPMMesh& M, int32 I)
{
	const FVector3f& A = M.Positions[M.Indices[I]];
	const FVector3f& B = M.Positions[M.Indices[I + 1]];
	const FVector3f& C = M.Positions[M.Indices[I + 2]];
	return FVector3f::CrossProduct(C - A, B - A);
}

void FPMMesh::RemoveDegenerates(float MinArea)
{
	TArray<uint32> Kept;
	Kept.Reserve(Indices.Num());
	for (int32 I = 0; I + 2 < Indices.Num(); I += 3)
	{
		if (FaceCross(*this, I).Size() * 0.5f > MinArea) { Kept.Append({ Indices[I], Indices[I + 1], Indices[I + 2] }); }
	}
	Indices = MoveTemp(Kept);
}

static TArray<int32> WeldMap(const FPMMesh& M, float Distance)
{
	TMap<FIntVector, int32> Grid;
	Grid.Reserve(M.NumVertices());
	TArray<int32> Map;
	Map.SetNumUninitialized(M.NumVertices());
	const float Inv = 1.f / FMath::Max(Distance, 1e-6f);
	for (int32 I = 0; I < M.NumVertices(); ++I)
	{
		const FVector3f P = M.Positions[I] * Inv;
		Map[I] = Grid.FindOrAdd(FIntVector(FMath::RoundToInt(P.X), FMath::RoundToInt(P.Y), FMath::RoundToInt(P.Z)), I);
	}
	return Map;
}

void FPMMesh::ComputeNormals(float WeldDistance)
{
	const TArray<int32> Map = WeldMap(*this, WeldDistance);
	TArray<FVector3f> Sum;
	Sum.SetNumZeroed(NumVertices());
	for (int32 I = 0; I + 2 < Indices.Num(); I += 3)
	{
		const FVector3f N = FaceCross(*this, I);
		for (int32 K = 0; K < 3; ++K) { Sum[Map[Indices[I + K]]] += N; }
	}
	Normals.SetNumUninitialized(NumVertices());
	for (int32 I = 0; I < NumVertices(); ++I) { Normals[I] = Sum[Map[I]].GetSafeNormal(1e-20f, FVector3f::UpVector); }
}

void FPMMesh::ComputeTangents()
{
	TArray<FVector3f> Sum;
	Sum.SetNumZeroed(NumVertices());
	for (int32 I = 0; I + 2 < Indices.Num(); I += 3)
	{
		const uint32 A = Indices[I], B = Indices[I + 1], C = Indices[I + 2];
		const FVector3f E1 = Positions[B] - Positions[A], E2 = Positions[C] - Positions[A];
		const FVector2f D1 = UVs[B] - UVs[A], D2 = UVs[C] - UVs[A];
		const float Det = D1.X * D2.Y - D2.X * D1.Y;
		if (FMath::Abs(Det) < 1e-14f) { continue; }
		const FVector3f T = (E1 * D2.Y - E2 * D1.Y) / Det;
		Sum[A] += T; Sum[B] += T; Sum[C] += T;
	}
	Tangents.SetNumUninitialized(NumVertices());
	for (int32 I = 0; I < NumVertices(); ++I)
	{
		FVector3f T = Sum[I] - Normals[I] * FVector3f::DotProduct(Normals[I], Sum[I]);
		if (!T.Normalize(1e-12f))
		{
			FVector3f Unused;
			Normals[I].FindBestAxisVectors(T, Unused);
		}
		Tangents[I] = T;
	}
}

double FPMMesh::SignedVolume() const
{
	double V = 0.0;
	for (int32 I = 0; I + 2 < Indices.Num(); I += 3)
	{
		const FVector3d A(Positions[Indices[I]]), B(Positions[Indices[I + 1]]), C(Positions[Indices[I + 2]]);
		V += FVector3d::DotProduct(A, FVector3d::CrossProduct(C, B)) / 6.0;
	}
	return V;
}

double FPMMesh::SurfaceArea() const
{
	double A = 0.0;
	for (int32 I = 0; I + 2 < Indices.Num(); I += 3) { A += FaceCross(*this, I).Size() * 0.5; }
	return A;
}

FBox3f FPMMesh::Bounds() const { return FBox3f(Positions); }

uint32 FPMMesh::Hash() const
{
	uint32 H = FCrc::MemCrc32(Positions.GetData(), Positions.Num() * sizeof(FVector3f));
	return FCrc::MemCrc32(Indices.GetData(), Indices.Num() * sizeof(uint32), H);
}

FString FPMMeshReport::ToString() const
{
	return FString::Printf(TEXT("badIndices=%d degenerate=%d badNormals=%d nonFinite=%d openEdges=%d flipped=%d"),
		BadIndices, Degenerate, BadNormals, NonFinite, OpenEdges, FlippedNormals);
}

namespace PMGeo
{
float Spline(TConstArrayView<FVector2f> K, float X)
{
	const int32 N = K.Num();
	if (N == 0) { return 0.f; }
	if (X <= K[0].X) { return K[0].Y; }
	if (X >= K[N - 1].X) { return K[N - 1].Y; }
	int32 I = 0;
	while (I < N - 2 && X > K[I + 1].X) { ++I; }
	auto Slope = [&](int32 J) { return (K[J + 1].Y - K[J].Y) / (K[J + 1].X - K[J].X); };
	auto Tangent = [&](int32 J)
	{
		if (J == 0) { return Slope(0); }
		if (J == N - 1) { return Slope(N - 2); }
		const float A = Slope(J - 1), B = Slope(J);
		return A * B <= 0.f ? 0.f : 2.f * A * B / (A + B);
	};
	const float H = K[I + 1].X - K[I].X, T = (X - K[I].X) / H, T2 = T * T, T3 = T2 * T;
	return (2 * T3 - 3 * T2 + 1) * K[I].Y + (T3 - 2 * T2 + T) * H * Tangent(I)
		+ (-2 * T3 + 3 * T2) * K[I + 1].Y + (T3 - T2) * H * Tangent(I + 1);
}

static float Lattice(int32 X, int32 Y, int32 Z, uint32 Seed)
{
	uint32 H = uint32(X) * 374761393u + uint32(Y) * 668265263u + uint32(Z) * 2147483647u + Seed * 3266489917u;
	H = (H ^ (H >> 13)) * 1274126177u;
	H ^= H >> 16;
	return float(H & 0xFFFFFF) / float(0x7FFFFF) - 1.f;
}

float Noise(const FVector3f& P, uint32 Seed)
{
	const int32 X = FMath::FloorToInt(P.X), Y = FMath::FloorToInt(P.Y), Z = FMath::FloorToInt(P.Z);
	auto Fade = [](float T) { return T * T * T * (T * (T * 6.f - 15.f) + 10.f); };
	const float U = Fade(P.X - X), V = Fade(P.Y - Y), W = Fade(P.Z - Z);
	auto Row = [&](int32 DY, int32 DZ) { return FMath::Lerp(Lattice(X, Y + DY, Z + DZ, Seed), Lattice(X + 1, Y + DY, Z + DZ, Seed), U); };
	return FMath::Lerp(FMath::Lerp(Row(0, 0), Row(1, 0), V), FMath::Lerp(Row(0, 1), Row(1, 1), V), W);
}

float Fbm(FVector3f P, int32 Octaves, uint32 Seed)
{
	float Sum = 0.f, Amp = 0.5f;
	for (int32 I = 0; I < Octaves; ++I) { Sum += Amp * Noise(P, Seed + I); P = P * 2.03f + FVector3f(17.1f, 9.2f, 3.7f); Amp *= 0.5f; }
	return Sum;
}

float RidgedFbm(FVector3f P, int32 Octaves, uint32 Seed)
{
	float Sum = 0.f, Amp = 0.5f, Prev = 1.f;
	for (int32 I = 0; I < Octaves; ++I)
	{
		float R = 1.f - FMath::Abs(Noise(P, Seed + I));
		R *= R;
		Sum += R * Amp * Prev;
		Prev = R; P = P * 2.07f + FVector3f(5.3f, 11.9f, 7.7f); Amp *= 0.5f;
	}
	return Sum;
}

FPMMesh Parametric(int32 NU, int32 NV, TFunctionRef<FVector3f(float, float)> F)
{
	FPMMesh M;
	for (int32 I = 0; I <= NU; ++I)
	{
		for (int32 J = 0; J <= NV; ++J)
		{
			const FVector2f UV(float(I) / NU, float(J) / NV);
			M.AddVertex(F(UV.X, UV.Y), UV);
		}
	}
	const int32 S = NV + 1;
	for (int32 I = 0; I < NU; ++I)
	{
		for (int32 J = 0; J < NV; ++J) { M.AddQuad(I * S + J, I * S + J + 1, (I + 1) * S + J + 1, (I + 1) * S + J); }
	}
	M.RemoveDegenerates();
	M.ComputeNormals();
	M.ComputeTangents();
	return M;
}

FPMMesh Extrude(TConstArrayView<FVector2f> Outline, float Height)
{
	FPMMesh M;
	const int32 N = Outline.Num();
	float Along = 0.f;
	for (int32 I = 0; I < N; ++I)
	{
		const FVector2f A = Outline[I], B = Outline[(I + 1) % N];
		const float L = (B - A).Size();
		const int32 V = M.NumVertices();
		M.AddVertex(FVector3f(A.X, A.Y, 0), FVector2f(Along, 0));
		M.AddVertex(FVector3f(B.X, B.Y, 0), FVector2f(Along + L, 0));
		M.AddVertex(FVector3f(B.X, B.Y, Height), FVector2f(Along + L, Height));
		M.AddVertex(FVector3f(A.X, A.Y, Height), FVector2f(Along, Height));
		M.AddQuad(V, V + 3, V + 2, V + 1);
		Along += L;
	}
	for (int32 Cap = 0; Cap < 2; ++Cap)
	{
		const int32 Base = M.NumVertices();
		for (const FVector2f& P : Outline) { M.AddVertex(FVector3f(P.X, P.Y, Cap ? Height : 0.f), P); }
		for (int32 I = 1; I + 1 < N; ++I)
		{
			if (Cap) { M.AddTriangle(Base, Base + I + 1, Base + I); } else { M.AddTriangle(Base, Base + I, Base + I + 1); }
		}
	}
	if (M.SignedVolume() < 0) { M.FlipWinding(); }
	// Hard edges: each face has its own vertices, so the weld is disabled by using the vertices' own faces only.
	M.Normals.SetNumZeroed(M.NumVertices());
	for (int32 I = 0; I < M.Indices.Num(); I += 3)
	{
		const FVector3f FN = FaceCross(M, I).GetSafeNormal();
		for (int32 K = 0; K < 3; ++K) { M.Normals[M.Indices[I + K]] = FN; }
	}
	M.ComputeTangents();
	return M;
}

FPMMesh Revolve(TConstArrayView<FVector2f> Profile, int32 Segments)
{
	const int32 N = Profile.Num() - 1;
	FPMMesh M = Parametric(N, Segments, [&](float U, float V)
	{
		const FVector2f P = Profile[FMath::Clamp(FMath::RoundToInt(U * N), 0, N)];
		const float A = FMath::Fmod(V, 1.f) * 2.f * PI;
		return FVector3f(P.X * FMath::Cos(A), P.X * FMath::Sin(A), P.Y);
	});
	if (M.SignedVolume() < 0) { M.FlipWinding(); M.ComputeNormals(); M.ComputeTangents(); }
	return M;
}

FPMMesh Sweep(TConstArrayView<FVector3f> Path, TConstArrayView<float> Radii, int32 Sides)
{
	// Parallel transport keeps the frame from twisting at inflections.
	const int32 N = Path.Num();
	TArray<FVector3f> Side, Up;
	FVector3f T0 = (Path[1] - Path[0]).GetSafeNormal(), S, U;
	T0.FindBestAxisVectors(S, U);
	for (int32 I = 0; I < N; ++I)
	{
		const FVector3f T = (Path[FMath::Min(I + 1, N - 1)] - Path[FMath::Max(I - 1, 0)]).GetSafeNormal();
		S = (S - T * FVector3f::DotProduct(S, T)).GetSafeNormal();
		Side.Add(S);
		Up.Add(FVector3f::CrossProduct(T, S));
	}
	FPMMesh M = Parametric(N + 1, Sides, [&](float A, float B)
	{
		const int32 Ring = FMath::RoundToInt(A * (N + 1)) - 1;
		const int32 I = FMath::Clamp(Ring, 0, N - 1);
		const float R = (Ring < 0 || Ring >= N) ? 0.f : Radii[I];
		const float Ang = FMath::Fmod(B, 1.f) * 2.f * PI;
		return Path[I] + Side[I] * (R * FMath::Cos(Ang)) + Up[I] * (R * FMath::Sin(Ang));
	});
	if (M.SignedVolume() < 0) { M.FlipWinding(); M.ComputeNormals(); M.ComputeTangents(); }
	return M;
}

FPMMesh Terrain(int32 N, float Size, TFunctionRef<float(float, float)> Height)
{
	FPMMesh M = Parametric(N, N, [&](float U, float V)
	{
		const float X = (U - 0.5f) * Size, Y = (V - 0.5f) * Size;
		return FVector3f(X, Y, Height(X, Y));
	});
	if (M.Normals.Num() && M.Normals[M.NumVertices() / 2].Z < 0) { M.FlipWinding(); M.ComputeNormals(); M.ComputeTangents(); }
	return M;
}

FPMMesh FromSDF(const FBox3f& Box, int32 R, TFunctionRef<float(const FVector3f&)> SDF)
{
	FPMMesh M;
	const int32 S = R + 1;
	const FVector3f Cell = Box.GetSize() / float(R);
	auto Id = [S](int32 X, int32 Y, int32 Z) { return X + S * (Y + S * Z); };
	auto Pos = [&](int32 I) { return Box.Min + FVector3f(I % S, (I / S) % S, I / (S * S)) * Cell; };
	TArray<float> D;
	D.SetNumUninitialized(S * S * S);
	for (int32 I = 0; I < D.Num(); ++I)
	{
		D[I] = SDF(Pos(I));
		if (FMath::Abs(D[I]) < 1e-4f) { D[I] = 1e-4f; }   // never exactly on a corner: avoids slivers
	}
	TMap<uint64, int32> Edge;
	auto Cut = [&](int32 A, int32 B)
	{
		if (A > B) { Swap(A, B); }
		const uint64 Key = (uint64(A) << 32) | uint32(B);
		if (const int32* Found = Edge.Find(Key)) { return *Found; }
		const FVector3f P = FMath::Lerp(Pos(A), Pos(B), FMath::Clamp(D[A] / (D[A] - D[B]), 0.02f, 0.98f));
		return Edge.Add(Key, M.AddVertex(P, FVector2f(P.X, P.Y)));
	};
	auto Emit = [&](int32 A, int32 B, int32 C, const FVector3f& Outward)
	{
		const FVector3f N = FVector3f::CrossProduct(M.Positions[C] - M.Positions[A], M.Positions[B] - M.Positions[A]);
		if (FVector3f::DotProduct(N, Outward) >= 0) { M.AddTriangle(A, B, C); } else { M.AddTriangle(A, C, B); }
	};
	static const int32 Tets[6][4] = { {0,5,1,6},{0,1,2,6},{0,2,3,6},{0,3,7,6},{0,7,4,6},{0,4,5,6} };
	for (int32 Z = 0; Z < R; ++Z) for (int32 Y = 0; Y < R; ++Y) for (int32 X = 0; X < R; ++X)
	{
		const int32 C[8] = { Id(X,Y,Z), Id(X+1,Y,Z), Id(X+1,Y+1,Z), Id(X,Y+1,Z), Id(X,Y,Z+1), Id(X+1,Y,Z+1), Id(X+1,Y+1,Z+1), Id(X,Y+1,Z+1) };
		for (const auto& T : Tets)
		{
			TArray<int32, TInlineAllocator<4>> In, Out;
			for (int32 K : T) { (D[C[K]] < 0 ? In : Out).Add(C[K]); }
			if (In.Num() == 0 || Out.Num() == 0) { continue; }
			FVector3f CI(0), CO(0);
			for (int32 I : In) { CI += Pos(I) / float(In.Num()); }
			for (int32 I : Out) { CO += Pos(I) / float(Out.Num()); }
			const FVector3f Dir = CO - CI;
			if (In.Num() == 1) { Emit(Cut(In[0], Out[0]), Cut(In[0], Out[1]), Cut(In[0], Out[2]), Dir); }
			else if (Out.Num() == 1) { Emit(Cut(Out[0], In[0]), Cut(Out[0], In[1]), Cut(Out[0], In[2]), Dir); }
			else
			{
				const int32 A = Cut(In[0], Out[0]), B = Cut(In[0], Out[1]), E = Cut(In[1], Out[1]), F = Cut(In[1], Out[0]);
				Emit(A, B, E, Dir); Emit(A, E, F, Dir);
			}
		}
	}
	M.ComputeNormals(1e-4f);
	M.ComputeTangents();
	return M;
}

FPMMeshReport Validate(const FPMMesh& M)
{
	FPMMeshReport R;
	const uint32 N = M.NumVertices();
	if (M.Indices.Num() % 3 || M.Normals.Num() != int32(N) || M.UVs.Num() != int32(N) || M.Tangents.Num() != int32(N) || M.Colors.Num() != int32(N)) { ++R.BadIndices; return R; }
	for (uint32 I : M.Indices) { R.BadIndices += I >= N; }
	if (R.BadIndices) { return R; }
	for (uint32 I = 0; I < N; ++I)
	{
		R.NonFinite += M.Positions[I].ContainsNaN() || M.UVs[I].ContainsNaN();
		R.BadNormals += M.Normals[I].ContainsNaN() || !FMath::IsNearlyEqual(M.Normals[I].Size(), 1.f, 0.01f);
	}
	const TArray<int32> Map = WeldMap(M, 0.01f);
	TMap<uint64, int32> Edges;
	for (int32 I = 0; I < M.Indices.Num(); I += 3)
	{
		const FVector3f FN = FaceCross(M, I);
		R.Degenerate += FN.Size() * 0.5f <= 1e-6f;
		R.FlippedNormals += FVector3f::DotProduct(FN, M.Normals[M.Indices[I]] + M.Normals[M.Indices[I + 1]] + M.Normals[M.Indices[I + 2]]) < 0;
		for (int32 K = 0; K < 3; ++K)
		{
			const int32 A = Map[M.Indices[I + K]], B = Map[M.Indices[I + (K + 1) % 3]];
			if (A != B) { Edges.FindOrAdd((uint64(FMath::Min(A, B)) << 32) | uint32(FMath::Max(A, B)))++; }
		}
	}
	for (const auto& E : Edges) { R.OpenEdges += E.Value == 1; }
	return R;
}

TArray<FPMSurfaceSample> SampleSurface(const FPMMesh& M, int32 Count, int32 Seed)
{
	TArray<double> Cdf;
	Cdf.Reserve(M.NumTriangles());
	double Sum = 0.0;
	for (int32 I = 0; I + 2 < M.Indices.Num(); I += 3) { Sum += FaceCross(M, I).Size(); Cdf.Add(Sum); }
	TArray<FPMSurfaceSample> Out;
	if (Sum <= 0.0) { return Out; }
	Out.Reserve(Count);
	FRandomStream Rng(Seed);
	for (int32 I = 0; I < Count; ++I)
	{
		// Stratified along the CDF: same density everywhere, without clumps.
		const double Pick = (I + Rng.FRand()) / Count * Sum;
		const int32 T = FMath::Min(Algo::LowerBound(Cdf, Pick), Cdf.Num() - 1) * 3;
		const float R1 = FMath::Sqrt(Rng.FRand()), R2 = Rng.FRand();
		const float W[3] = { 1.f - R1, R1 * (1.f - R2), R1 * R2 };
		FPMSurfaceSample S{ FVector3f::ZeroVector, FVector3f::ZeroVector, FVector2f::ZeroVector, FLinearColor(0, 0, 0, 0) };
		for (int32 K = 0; K < 3; ++K)
		{
			const uint32 V = M.Indices[T + K];
			S.Position += M.Positions[V] * W[K];
			S.Normal += M.Normals[V] * W[K];
			S.UV += M.UVs[V] * W[K];
			S.Color += M.Colors[V] * W[K];
		}
		S.Normal = S.Normal.GetSafeNormal(1e-12f, FVector3f::UpVector);
		Out.Add(S);
	}
	return Out;
}
}
