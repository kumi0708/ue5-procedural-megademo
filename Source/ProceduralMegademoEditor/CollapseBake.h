#pragma once
#include "Scenes/Collapse.h"

/** Recorded motion: one row per frame, one column per body. */
struct FPMBake
{
	TArray<int32> Lots, First, Signs;
	int32 Bodies = 0;
	TArray<FVector4f> Position;   // world centre
	TArray<FFloat16> Rotation;    // quaternion, four halves
	int32 Fallen = 0;             // bodies that ended below the ground: must stay 0
	float Highest = 0.f;
};
void PMBakeCollapse(TConstArrayView<FPMCollapse::FFracture> Kinds, FPMBake& Out, float Seconds = FPMCollapse::Seconds);
