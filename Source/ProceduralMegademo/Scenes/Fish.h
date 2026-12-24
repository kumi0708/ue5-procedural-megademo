#pragma once
#include "Geometry/PMMesh.h"

/** CPU twin of PMFishCenter in Shaders/Life.ush, used by the tests. KEEP IN SYNC. */
struct FPMFish
{
	static float Frac(float X) { return X - FMath::FloorToFloat(X); }
	static FVector3f Position(const FVector4f& S, float T, const FVector3f& Whale)
	{
		const float School = FMath::FloorToFloat(S.X * 5.f), N = School + 3.f;
		const FVector3f H(Frac(FMath::Sin(N * 12.9898f) * 43758.5453f), Frac(FMath::Sin(N * 78.233f) * 43758.5453f), Frac(FMath::Sin(N * 37.719f) * 43758.5453f));
		const float Speed = (0.10f + 0.05f * H.X) * (H.Y > 0.4f ? 1.f : -1.f);
		const float A = T * Speed + H.Z * 6.2831853f + (S.Y - 0.5f) * 1.5f;
		const float R = 1050.f + 900.f * H.X + 260.f * FMath::Sin(T * 0.23f + School * 2.1f + S.Y * 3.f);
		FVector3f C(FMath::Cos(A) * R, FMath::Sin(A) * R, -150.f + 620.f * (H.Y - 0.35f) + 150.f * FMath::Sin(A * 2.f + T * 0.17f + School));
		const float Tube = 60.f + 200.f * FMath::Sqrt(S.Z) * (0.75f + 0.25f * FMath::Sin(T * 0.4f + School));
		const float Roll = S.W * 6.2831853f + T * (0.35f + 0.3f * S.Z);
		C += FVector3f(FMath::Cos(A) * FMath::Cos(Roll), FMath::Sin(A) * FMath::Cos(Roll), FMath::Sin(Roll)) * Tube;
		const float W = T * (1.1f + S.W);
		C += FVector3f(FMath::Sin(W + S.Y * 40.f), FMath::Sin(W + S.Z * 40.f), FMath::Sin(W + S.X * 40.f)) * 22.f;
		const float D = FMath::Max(FVector3f(C.X / 980.f, C.Y / 560.f, C.Z / 330.f).Size(), 0.05f);
		return C * (1.f + 0.9f * FMath::Exp(-D * D * 1.6f) / D) + Whale;
	}
	/** Spindle body with a forked tail and fins, about 26 cm long, facing +X. */
	static FPMMesh Mesh()
	{
		static const FVector2f Height[] = { {0,0},{.08f,1.3f},{.3f,3.2f},{.5f,3.0f},{.75f,1.4f},{.9f,.55f},{1,0} };
		FPMMesh M = PMGeo::Parametric(9, 8, [&](float U, float V)
		{
			const float A = FMath::Fmod(V, 1.f) * 2.f * PI, H = PMGeo::Spline(Height, U);
			return FVector3f(13.f - U * 22.f, FMath::Cos(A) * H * 0.42f, FMath::Sin(A) * H);
		});
		if (M.SignedVolume() < 0) { M.FlipWinding(); }
		auto Tri = [&M](FVector3f A, FVector3f B, FVector3f C)
		{
			for (int32 Face = 0; Face < 2; ++Face)
			{
				const int32 I = M.AddVertex(A);
				M.AddVertex(B); M.AddVertex(C);
				if (Face) { M.AddTriangle(I, I + 2, I + 1); } else { M.AddTriangle(I, I + 1, I + 2); }
			}
		};
		Tri({ -7.5f, 0.02f, 0 }, { -13.f, 0, 4.2f }, { -10.2f, 0, 0 });
		Tri({ -7.5f, 0.02f, 0 }, { -10.2f, 0, 0 }, { -13.f, 0, -4.2f });
		Tri({ 4.5f, 0, 2.9f }, { -3.f, 0, 4.6f }, { -2.5f, 0, 2.f });
		M.ComputeNormals(0.f);
		M.ComputeTangents();
		return M;
	}
};
