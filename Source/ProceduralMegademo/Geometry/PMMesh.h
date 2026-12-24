#pragma once
#include "CoreMinimal.h"

/** CPU mesh shared by runtime sections and editor-built static meshes. The outward normal of a triangle is Cross(C-A, B-A), as in Unreal. */
struct PROCEDURALMEGADEMO_API FPMMesh
{
	TArray<FVector3f> Positions;
	TArray<FVector3f> Normals;
	TArray<FVector3f> Tangents;
	TArray<FVector2f> UVs;
	TArray<FLinearColor> Colors;
	TArray<uint32> Indices;

	int32 NumVertices() const { return Positions.Num(); }
	int32 NumTriangles() const { return Indices.Num() / 3; }
	int32 AddVertex(const FVector3f& P, const FVector2f& UV = FVector2f::ZeroVector, const FLinearColor& C = FLinearColor::White);
	void AddTriangle(uint32 A, uint32 B, uint32 C) { Indices.Append({ A, B, C }); }
	void AddQuad(uint32 A, uint32 B, uint32 C, uint32 D) { AddTriangle(A, B, C); AddTriangle(A, C, D); }
	void Append(const FPMMesh& Other, const FTransform3f& Xform = FTransform3f::Identity);
	void FlipWinding();
	void RemoveDegenerates(float MinArea = 1e-5f);
	/** Area-weighted; vertices closer than WeldDistance share a normal, which hides parametric seams. */
	void ComputeNormals(float WeldDistance = 0.01f);
	void ComputeTangents();
	double SignedVolume() const;
	double SurfaceArea() const;
	FBox3f Bounds() const;
	uint32 Hash() const;
};

struct PROCEDURALMEGADEMO_API FPMMeshReport
{
	int32 BadIndices = 0;
	int32 Degenerate = 0;
	int32 BadNormals = 0;
	int32 NonFinite = 0;
	int32 OpenEdges = 0;
	int32 FlippedNormals = 0;
	bool IsValid() const { return !BadIndices && !Degenerate && !BadNormals && !NonFinite; }
	FString ToString() const;
};

struct FPMSurfaceSample
{
	FVector3f Position;
	FVector3f Normal;
	FVector2f UV;
	FLinearColor Color;
};

namespace PMGeo
{
	/** Monotone cubic interpolation: passes through every key without overshoot. */
	PROCEDURALMEGADEMO_API float Spline(TConstArrayView<FVector2f> Keys, float X);
	PROCEDURALMEGADEMO_API float Noise(const FVector3f& P, uint32 Seed);
	PROCEDURALMEGADEMO_API float Fbm(FVector3f P, int32 Octaves, uint32 Seed);
	PROCEDURALMEGADEMO_API float RidgedFbm(FVector3f P, int32 Octaves, uint32 Seed);

	/** F(u,v) over [0,1]^2. bWrapV joins the last column to the first in space (UVs keep a seam). */
	PROCEDURALMEGADEMO_API FPMMesh Parametric(int32 NU, int32 NV, TFunctionRef<FVector3f(float, float)> F);
	PROCEDURALMEGADEMO_API FPMMesh Extrude(TConstArrayView<FVector2f> ConvexOutline, float Height);
	/** Profile is (radius, z), listed from bottom to top. */
	PROCEDURALMEGADEMO_API FPMMesh Revolve(TConstArrayView<FVector2f> Profile, int32 Segments);
	PROCEDURALMEGADEMO_API FPMMesh Sweep(TConstArrayView<FVector3f> Path, TConstArrayView<float> Radii, int32 Sides);
	PROCEDURALMEGADEMO_API FPMMesh Terrain(int32 N, float Size, TFunctionRef<float(float, float)> Height);
	/** Marching tetrahedra; SDF is negative inside. */
	PROCEDURALMEGADEMO_API FPMMesh FromSDF(const FBox3f& Box, int32 Resolution, TFunctionRef<float(const FVector3f&)> SDF);

	PROCEDURALMEGADEMO_API FPMMeshReport Validate(const FPMMesh& Mesh);
	/** Uniform by triangle area. */
	PROCEDURALMEGADEMO_API TArray<FPMSurfaceSample> SampleSurface(const FPMMesh& Mesh, int32 Count, int32 Seed);
}
