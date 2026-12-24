#pragma once
#include "Components/InstancedStaticMeshComponent.h"
#include "Core/PMDirector.h"
#include "Engine/StaticMesh.h"
#include "ProceduralMegademo.h"

/** Loads a generated mesh and registers it for the current chapter. */
template <typename T = UStaticMeshComponent> T* PMPlace(APMDirector& D, const TCHAR* Asset, bool bShadow)
{
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Generated/Meshes/%s.%s"), Asset, Asset));
	if (!Mesh) { UE_LOG(LogMegademo, Error, TEXT("Missing %s: run Scripts/generate.ps1"), Asset); }
	T* C = D.Spawn<T>(Asset);
	C->SetStaticMesh(Mesh);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(bShadow);
	C->SetAffectDistanceFieldLighting(false);
	C->RegisterComponent();
	return C;
}

/** One flash over the finished image; joins two chapters without a cut to black. */
inline void PMFlash(FPostProcessSettings& S, const FLinearColor& C, double Amount)
{
	if (Amount <= 0.001) { return; }
	S.bOverride_ColorOffset = true; S.ColorOffset = FVector4(C.R * Amount, C.G * Amount, C.B * Amount, 0.0);
}
inline void PMManualExposure(FPostProcessSettings& S, float Bias)
{
	S.bOverride_AutoExposureMethod = true; S.AutoExposureMethod = AEM_Manual;
	S.bOverride_AutoExposureApplyPhysicalCameraExposure = true; S.AutoExposureApplyPhysicalCameraExposure = false;
	S.bOverride_AutoExposureBias = true; S.AutoExposureBias = Bias;
}
