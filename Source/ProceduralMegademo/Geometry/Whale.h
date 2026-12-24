#pragma once
#include "Geometry/PMMesh.h"

struct FPMWhaleParams
{
	float Length = 1400.f;      // cm, a mature humpback
	int32 LengthSegments = 110; // specification baseline; the hero mesh multiplies this
	int32 RingSegments = 56;
	int32 Seed = 20260;
};

/**
 * Humpback built from cross-section splines. Head faces +X, +Z is dorsal.
 * Vertex colour drives the shared deformation (Shaders/Whale.ush mirrors Deform):
 *   R part (0 body, 0.5 pectoral, 1 fluke), G span 0..1 along the fin, B ventral mask, A side (0 left, 1 right)
 */
class PROCEDURALMEGADEMO_API FPMWhale
{
public:
	explicit FPMWhale(const FPMWhaleParams& InParams) : P(InParams) {}

	struct FSection { float HalfWidth, Top, Bottom, CenterZ; };
	/** S runs 0 (snout) to 1 (tail stock), in units of body length. */
	static FSection Section(float S);

	FVector3f BodyPoint(float S, float Theta) const;
	FPMMesh BuildBody() const;
	FPMMesh BuildPectoral(bool bRight) const;
	FPMMesh BuildFlukes() const;
	FPMMesh BuildDorsal() const;
	FPMMesh BuildEye(bool bRight) const;
	FPMMesh BuildAll() const;

	/** Swimming pose as a pure function of time, so any moment can be seeked to directly. */
	static FVector3f Deform(const FVector3f& Rest, const FLinearColor& Rig, float Time, float Length);

private:
	FPMMesh Fin(int32 NU, int32 NV, float PartId, float Side,
		TFunctionRef<void(float, FVector3f&, FVector3f&, FVector3f&, float&, float&)> Frame) const;
	FPMWhaleParams P;
};
