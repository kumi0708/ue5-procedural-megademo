#pragma once
#include "Geometry/PMMesh.h"
#include "Scenes/PMScene.h"

/** The last ten seconds: six shapes from the earlier chapters circle one light. Shaders/Return.ush repeats Orbit and Pieces. */
struct FPMReturn
{
	static constexpr float Scale = 1.25f;
	/** Brings a mesh of an earlier chapter to about 1000 units in radius, around the centre of its memory. */
	struct FPart { int32 Kind; const TCHAR* Mesh; float Size; FVector3f Offset; };
	static TConstArrayView<FPart> Parts()
	{
		static const TArray<FPart> All = []()
		{
			TArray<FPart> P = { { 0, TEXT("SM_Planet"), 6.2f, FVector3f(0) }, { 1, TEXT("SM_WhaleLite"), 2000.f / 1400.f, FVector3f(0) }, { 4, TEXT("SM_Ship"), 1.f / 15.f, FVector3f(0) }, { 5, TEXT("SM_Gate"), 0.045f, FVector3f(0) }, { 5, TEXT("SM_GateInner"), 0.045f, FVector3f(0) } };
			static const TCHAR* const City[] = { TEXT("SM_Tower6"), TEXT("SM_Tower9"), TEXT("SM_Tower7"), TEXT("SM_Tower10"), TEXT("SM_Tower11"), TEXT("SM_Tower8"), TEXT("SM_Tower5"), TEXT("SM_Tower8"), TEXT("SM_Tower4") };
			for (int32 I = 0; I < 9; ++I) { P.Add({ 2, City[I], 0.070f, FVector3f((I % 3 - 1) * 330.f, (I / 3 - 1) * 330.f, -950.f) }); }
			P.Add({ 3, TEXT("SM_Broken8"), 0.085f, FVector3f(-60, 0, -950) }); P.Add({ 3, TEXT("SM_Broken7"), 0.085f, FVector3f(420, 160, -950) }); P.Add({ 3, TEXT("SM_Broken5"), 0.085f, FVector3f(-440, -180, -950) });
			return P;
		}();
		return All;
	}
	static FTransform Orbit(int32 Kind, double T)
	{
		const double A = Kind * 1.0471976 + T * 0.17, R = 4300.0 + 350.0 * FMath::Sin(Kind * 2.4);
		return FTransform(FRotator(0, FMath::RadiansToDegrees(A) + 90.0, 0), FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, 650.0 * FMath::Sin(Kind * 1.9 + 0.6)), FVector(Scale));
	}
	static FTransform Place(const FPart& P, double T) { return FTransform(FQuat::Identity, FVector(P.Offset), FVector(P.Size)) * Orbit(P.Kind, T); }
	static FVector3f Pieces(float F, float Z) { const float U = FMath::SmoothStep(-950.f, 950.f, Z); return FVector3f(FMath::Sin(F * 1.7f), FMath::Sin(F * 2.9f + 1.f), 0.6f * FMath::Sin(F * 4.1f + 2.f)) * (60.f + 260.f * U); }

	/** Ends exactly where the camera of the Origin chapter begins, so that the show closes into a circle. */
	static FPMCameraPose Camera(double T)
	{
		const double Turn = FMath::SmoothStep(0.0, 9.6, T), A = -0.7 - 1.25 * (1.0 - Turn), El = FMath::Lerp(0.40, 0.10, FMath::SmoothStep(1.0, 9.6, T));
		const double R = FMath::Exp(FMath::Lerp(FMath::Lerp(FMath::Loge(10800.0), FMath::Loge(8200.0), FMath::SmoothStep(0.0, 7.6, T)), FMath::Loge(720.0), FMath::SmoothStep(6.6, 9.8, T)));
		FPMCameraPose C; C.Position = FVector(FMath::Cos(A) * FMath::Cos(El), FMath::Sin(A) * FMath::Cos(El), FMath::Sin(El)) * R; C.Target = FVector::ZeroVector;
		C.Fov = float(FMath::Lerp(60.0, 52.0, FMath::SmoothStep(3.0, 9.6, T))); C.Roll = float(-9.0 * FMath::Sin(PI * FMath::Clamp(T / 9.6, 0.0, 1.0)));
		return C;
	}
};
