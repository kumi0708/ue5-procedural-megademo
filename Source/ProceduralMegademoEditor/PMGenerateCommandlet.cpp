#include "PMGenerateCommandlet.h"
#include "Geometry/Whale.h"
#include "Scenes/Reef.h"
#include "Scenes/Fish.h"
#include "Scenes/Land.h"
#include "Scenes/City.h"
#include "Scenes/PMBakeInfo.h"
#include "CollapseBake.h"
#include "Scenes/Beyond.h"
#include "Scenes/Return.h"
#include "Scenes/Generation.h"
#include "Engine/Texture2D.h"
#include "Engine/VolumeTexture.h"
#include "Async/ParallelFor.h"
#include "Materials/MaterialExpressionSceneDepth.h"
#include "Materials/MaterialExpressionTextureObject.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/StaticMesh.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionDepthFade.h"
#include "Materials/MaterialExpressionLocalPosition.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionPreviousFrameSwitch.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTransform.h"
#include "Materials/MaterialExpressionTransformPosition.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionVertexInterpolator.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionVertexTangentWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialParameterCollection.h"
#include "MaterialDomain.h"
#include "Misc/PackageName.h"
#include "StaticMeshAttributes.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogPMGenerate, Log, All);

namespace
{
int32 GErrors = 0;

template <typename T> T* NewAsset(const FString& Folder, const FString& Name)
{
	UPackage* Package = CreatePackage(*(TEXT("/Game/Generated/") + Folder + TEXT("/") + Name));
	Package->FullyLoad();
	T* Asset = FindObject<T>(Package, *Name);
	if (!Asset)
	{
		Asset = NewObject<T>(Package, *Name, RF_Public | RF_Standalone);
		FAssetRegistryModule::AssetCreated(Asset);
	}
	return Asset;
}

void Save(UObject* Asset)
{
	UPackage* Package = Asset->GetOutermost();
	Package->MarkPackageDirty();
	const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	const bool bOk = UPackage::SavePackage(Package, Asset, *File, Args);
	GErrors += !bOk;
	UE_LOG(LogPMGenerate, Display, TEXT("PMGenerate: %s %s"), bOk ? TEXT("saved") : TEXT("FAILED"), *Package->GetName());
}

struct FIn { const TCHAR* Name; UMaterialExpression* Expr; int32 Output = 0; };

/** Thin wrapper so a material reads as a list of HLSL snippets and their inputs. */
struct FMat
{
	UMaterial* M;
	UMaterialParameterCollection* Params;
	const TCHAR* Library = TEXT("/Project/Life.ush");

	FMat(const TCHAR* Name, UMaterialParameterCollection* InParams) : M(NewAsset<UMaterial>(TEXT("Materials"), Name)), Params(InParams)
	{
		UMaterialEditingLibrary::DeleteAllMaterialExpressions(M);
	}
	template <typename T> T* E() { return CastChecked<T>(UMaterialEditingLibrary::CreateMaterialExpression(M, T::StaticClass())); }

	UMaterialExpression* Param(const TCHAR* Name)
	{
		auto* P = E<UMaterialExpressionCollectionParameter>();
		P->Collection = Params;
		P->ParameterName = Name;
		P->ParameterId = Params->GetParameterId(Name);
		return P;
	}
	/** Feeds last frame's value during the velocity pass, which gives correct motion vectors for shader-driven motion. */
	UMaterialExpression* Animated(const TCHAR* Now, const TCHAR* Before)
	{
		auto* S = E<UMaterialExpressionPreviousFrameSwitch>();
		S->CurrentFrame.Connect(0, Param(Now));
		S->PreviousFrame.Connect(0, Param(Before));
		return S;
	}
	UMaterialExpression* Code(ECustomMaterialOutputType Type, const TCHAR* Hlsl, std::initializer_list<FIn> In)
	{
		auto* C = E<UMaterialExpressionCustom>();
		C->OutputType = Type;
		C->Code = Hlsl;
		C->IncludeFilePaths = { Library };
		C->Inputs.Reset();
		for (const FIn& I : In)
		{
			FCustomInput& Slot = C->Inputs.AddDefaulted_GetRef();
			Slot.InputName = I.Name;
			Slot.Input.Connect(I.Output, I.Expr);
		}
		return C;
	}
	UMaterialExpression* ToVertex(UMaterialExpression* X) { auto* V = E<UMaterialExpressionVertexInterpolator>(); V->Input.Connect(0, X); return V; }
	/** bInstance also applies the rotation and scale of each instance. */
	UMaterialExpression* LocalToWorld(UMaterialExpression* X, bool bInstance = false)
	{
		auto* T = E<UMaterialExpressionTransform>();
		T->Input.Connect(0, X);
		T->TransformSourceType = bInstance ? TRANSFORMSOURCE_Instance : TRANSFORMSOURCE_Local; T->TransformType = TRANSFORM_World;
		return T;
	}
	UMaterialExpression* WorldToLocal(UMaterialExpression* X)
	{
		auto* T = E<UMaterialExpressionTransform>();
		T->Input.Connect(0, X);
		T->TransformSourceType = TRANSFORMSOURCE_World; T->TransformType = TRANSFORM_Local;
		return T;
	}
	UMaterialExpression* Rest()
	{
		auto* P = E<UMaterialExpressionLocalPosition>();
		P->IncludedOffsets = EPositionIncludedOffsets::ExcludeOffsets;
		return P;
	}
	UMaterialExpression* World() { return E<UMaterialExpressionWorldPosition>(); }
	UMaterialExpression* StillWorld() { auto* P = E<UMaterialExpressionWorldPosition>(); P->WorldPositionShaderOffset = WPT_ExcludeAllShaderOffsets; return P; }
	UMaterialExpression* Texture(const TCHAR* Name)
	{
		auto* P = E<UMaterialExpressionTextureObject>();
		P->Texture = LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("/Game/Generated/Textures/%s.%s"), Name, Name));
		if (!P->Texture) { ++GErrors; UE_LOG(LogPMGenerate, Error, TEXT("Error: missing texture %s"), Name); return P; }
		P->AutoSetSampleType();
		return P;
	}
	UMaterialExpression* UV() { return E<UMaterialExpressionTextureCoordinate>(); }
	void Out(UMaterialExpression* X, EMaterialProperty P)
	{
		if (!UMaterialEditingLibrary::ConnectMaterialProperty(X, FString(), P)) { ++GErrors; UE_LOG(LogPMGenerate, Error, TEXT("Error: %s cannot connect property %d"), *M->GetName(), int32(P)); }
	}
	void Finish()
	{
		for (const FString& Text : UMaterialEditingLibrary::RecompileMaterial(M)) { ++GErrors; UE_LOG(LogPMGenerate, Error, TEXT("Error: %s: %s"), *M->GetName(), *Text); }
		Save(M);
	}
};

UMaterialParameterCollection* MakeCollection()
{
	auto* C = NewAsset<UMaterialParameterCollection>(TEXT("Materials"), TEXT("MPC_Demo"));
	auto Scalar = [C](const TCHAR* Name, float Value)
	{
		if (!C->ScalarParameters.ContainsByPredicate([&](const auto& P) { return P.ParameterName == Name; }))
		{
			FCollectionScalarParameter P; P.ParameterName = Name; P.DefaultValue = Value; P.Id = FGuid::NewGuid();
			C->ScalarParameters.Add(P);
		}
	};
	auto Vector = [C](const TCHAR* Name)
	{
		if (!C->VectorParameters.ContainsByPredicate([&](const auto& P) { return P.ParameterName == Name; }))
		{
			FCollectionVectorParameter P; P.ParameterName = Name; P.Id = FGuid::NewGuid();
			C->VectorParameters.Add(P);
		}
	};
	Scalar(TEXT("Time"), 0); Scalar(TEXT("PrevTime"), 0); Scalar(TEXT("Dissolve"), 0); Scalar(TEXT("PrevDissolve"), 0);
	Scalar(TEXT("Sky"), 1); Scalar(TEXT("SunDisc"), 0); Scalar(TEXT("Rise"), 1);
	Vector(TEXT("Whale")); Vector(TEXT("PrevWhale"));
	C->PostEditChange();
	Save(C);
	return C;
}

void MakeMaterials()
{
	UMaterialParameterCollection* C = MakeCollection();
	{
		const FVector3f Eye = FPMWhale(FPMWhaleParams()).BodyPoint(0.222f, PI + 0.32f);
		const FString EyeAt = FString::Printf(TEXT("float3(%f, %f, %f)"), Eye.X, FMath::Abs(Eye.Y), Eye.Z);
		FMat X(TEXT("M_Whale"), C);
		X.M->BlendMode = BLEND_Masked;
		X.M->bTangentSpaceNormal = false;
		auto *Rest = X.Rest(), *VC = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionVertexColor>()), *Uv = X.UV();
		auto* Time = X.Animated(TEXT("Time"), TEXT("PrevTime"));
		X.Out(X.LocalToWorld(X.Code(CMOT_Float3, TEXT("return PMWhaleDeform(P, float4(RGB.r, UV.x, RGB.b, A), T, 1400.0) - P;"), { {TEXT("UV"), Uv}, {TEXT("P"), Rest}, {TEXT("RGB"), VC, 0}, {TEXT("A"), VC, 4}, {TEXT("T"), Time} })), MP_WorldPositionOffset);
		auto* N = X.WorldToLocal(X.E<UMaterialExpressionVertexNormalWS>());
		auto* Tg = X.WorldToLocal(X.E<UMaterialExpressionVertexTangentWS>());
		auto* NL = X.Code(CMOT_Float3, TEXT("return PMWhaleNormal(P, float4(RGB.r, UV.x, RGB.b, A), normalize(N), normalize(Tg), T, 1400.0);"), { {TEXT("UV"), Uv}, {TEXT("P"), Rest}, {TEXT("RGB"), VC, 0}, {TEXT("A"), VC, 4}, {TEXT("N"), N}, {TEXT("Tg"), Tg}, {TEXT("T"), X.Param(TEXT("Time"))} });
		auto* NW = X.ToVertex(X.LocalToWorld(NL));
		auto* PRest = X.ToVertex(Rest);
		X.Out(X.Code(CMOT_Float3, *(TEXT("return PMWhaleDetailNormal(P, normalize(N), UV, ") + EyeAt + TEXT(", length(W - Cam));")), { {TEXT("P"), PRest}, {TEXT("N"), NW}, {TEXT("UV"), Uv}, {TEXT("W"), X.World()}, {TEXT("Cam"), X.E<UMaterialExpressionCameraPositionWS>()} }), MP_Normal);
		auto* Skin = X.Code(CMOT_Float4, *(TEXT("return PMWhaleSkin(P, float4(RGB, A), UV, ") + EyeAt + TEXT(");")), { {TEXT("P"), PRest}, {TEXT("RGB"), VC, 0}, {TEXT("A"), VC, 4}, {TEXT("UV"), Uv} });
		X.Out(X.Code(CMOT_Float3, TEXT("return S.rgb;"), { {TEXT("S"), Skin} }), MP_BaseColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return S.a;"), { {TEXT("S"), Skin} }), MP_Roughness);
		X.Out(X.Code(CMOT_Float1, TEXT("return 0.45;"), { {TEXT("S"), Skin} }), MP_Specular);
		auto* Edge = X.Code(CMOT_Float1, TEXT("return PMDissolve(P, D);"), { {TEXT("P"), PRest}, {TEXT("D"), X.Param(TEXT("Dissolve"))} });
		X.Out(X.Code(CMOT_Float1, TEXT("return E > 0.0 ? 1.0 : 0.0;"), { {TEXT("E"), Edge} }), MP_OpacityMask);
		X.Out(X.Code(CMOT_Float3, TEXT("float3 Glow = D > 0.001 ? float3(0.25, 0.8, 1.0) * 7.0 * exp(-max(E, 0.0) * 75.0) : 0.0;\n"
			// The eye sits in shadow; a wet catchlight from the surface makes it read as alive.
			"if (UV.x > 1.5) { float3 H = normalize(normalize(Cam - W) + float3(0.1, 0.1, 0.9)); Glow += float3(0.5, 0.9, 1.0) * 1.4 * pow(saturate(dot(normalize(N), H)), 70.0) + float3(0.0010, 0.0022, 0.0026); }\n"
			"return Glow;"), { {TEXT("E"), Edge}, {TEXT("UV"), Uv}, {TEXT("N"), NW}, {TEXT("W"), X.World()}, {TEXT("Cam"), X.E<UMaterialExpressionCameraPositionWS>()}, {TEXT("D"), X.Param(TEXT("Dissolve"))} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		// 90,000 quads, one per area-weighted surface sample. UV0 is the corner, the normal is the skin normal.
		FMat X(TEXT("M_WhaleParticles"), C);
		X.M->BlendMode = BLEND_Additive;
		X.M->SetShadingModel(MSM_Unlit);
		X.M->TwoSided = true;
		auto *Rest = X.Rest(), *VC = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionVertexColor>()), *Uv = X.UV();
		auto* Id = X.E<UMaterialExpressionTextureCoordinate>(); Id->CoordinateIndex = 1;
		auto* N = X.WorldToLocal(X.E<UMaterialExpressionVertexNormalWS>());
		auto* Cam = X.E<UMaterialExpressionTransformPosition>();
		Cam->TransformSourceType = TRANSFORMPOSSOURCE_World; Cam->TransformType = TRANSFORMPOSSOURCE_Local;
		Cam->Input.Connect(0, X.E<UMaterialExpressionCameraPositionWS>());
		X.Out(X.LocalToWorld(X.Code(CMOT_Float3, TEXT(
			"float3 R = P - float3(0, UV.x - 0.5, UV.y - 0.5) * 0.4;\n"
			"float3 Q = PMWhaleDeform(R, float4(RGB, A), T, 1400.0) + N * 1.2;\n"
			"float Free = saturate(-PMDissolve(R, D) * 2.2);\n"
			"float3 S = PMHash31(Id.x * 91.7 + Id.y * 13.3) * 2.0 - 1.0;\n"
			"float3 Flow = float3(sin(Q.y * 0.006 + T * 0.7), sin(Q.z * 0.007 + T * 0.6), 1.1 + 0.5 * sin(Q.x * 0.005 + T * 0.5));\n"
			"Q += Free * Free * (N * 45.0 + S * 60.0 + Flow * 170.0);\n"
			"float3 F = normalize(Cam - Q), U = normalize(cross(F, float3(0.01, 0.02, 1))), V = cross(U, F);\n"
			"float Size = lerp(0.50, 1.7, Free) * (0.6 + 0.8 * Id.x) * (1.0 + length(Cam - Q) * 0.0004);\n"
			"return Q + (U * (UV.x - 0.5) + V * (UV.y - 0.5)) * 2.0 * Size - P;"),
			{ {TEXT("P"), Rest}, {TEXT("RGB"), VC, 0}, {TEXT("A"), VC, 4}, {TEXT("UV"), Uv}, {TEXT("Id"), Id}, {TEXT("N"), N}, {TEXT("Cam"), Cam}, {TEXT("T"), X.Animated(TEXT("Time"), TEXT("PrevTime"))}, {TEXT("D"), X.Animated(TEXT("Dissolve"), TEXT("PrevDissolve"))} })), MP_WorldPositionOffset);
		X.Out(X.Code(CMOT_Float3, TEXT(
			"float R = length(UV - 0.5) * 2.0, Glow = exp(-R * R * 5.0) * saturate(1.0 - R);\n"
			"float Wave = pow(saturate(0.5 + 0.5 * sin(P.x * 0.011 + T * 1.6 + Id.x * 1.2)), 6.0);\n"
			"float Free = saturate(-PMDissolve(P, D) * 2.2);\n"
			"float Twinkle = 0.55 + 0.45 * sin(T * (2.0 + 4.0 * Id.y) + Id.x * 60.0);\n"
			"return lerp(float3(0.05, 0.55, 1.0), float3(0.55, 1.0, 0.85), Id.y) * Glow * Twinkle * (0.02 + 0.55 * Wave + 2.4 * Free * (1.0 - 0.55 * Free));"),
			{ {TEXT("UV"), Uv}, {TEXT("Id"), Id}, {TEXT("P"), X.ToVertex(Rest)}, {TEXT("T"), X.Param(TEXT("Time"))}, {TEXT("D"), X.Param(TEXT("Dissolve"))} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		FMat X(TEXT("M_Fish"), C);
		X.M->TwoSided = true;
		X.M->bUsedWithInstancedStaticMeshes = true;
		X.M->bTangentSpaceNormal = false;
		auto Data = [&X](int32 I) { auto* D = X.E<UMaterialExpressionPerInstanceCustomData>(); D->DataIndex = I; return D; };
		UMaterialExpression* D[4] = { Data(0), Data(1), Data(2), Data(3) };
		auto* Rest = X.Rest();
		X.Out(X.Code(CMOT_Float3, TEXT("float3 F, V = PMFishVertex(P, float4(A, B, C, D), T, W.xyz, F), O = PMFishCenter(float4(A, B, C, D), T, W.xyz) - Cam; float L = max(length(O), 1.0); return V + O / L * 420.0 * exp(-L * L / 90000.0) - P;"),
			{ {TEXT("P"), Rest}, {TEXT("A"), D[0]}, {TEXT("B"), D[1]}, {TEXT("C"), D[2]}, {TEXT("D"), D[3]}, {TEXT("T"), X.Animated(TEXT("Time"), TEXT("PrevTime"))}, {TEXT("W"), X.Animated(TEXT("Whale"), TEXT("PrevWhale"))}, {TEXT("Cam"), X.E<UMaterialExpressionCameraPositionWS>()} }), MP_WorldPositionOffset);
		auto* N = X.ToVertex(X.Code(CMOT_Float3, TEXT("float3 F; PMFishVertex(0, float4(A, B, C, D), T, W.xyz, F); float3 S = normalize(cross(float3(0, 0, 1), F)); return normalize(F * N.x + S * N.y + cross(F, S) * N.z);"),
			{ {TEXT("N"), X.E<UMaterialExpressionVertexNormalWS>()}, {TEXT("A"), D[0]}, {TEXT("B"), D[1]}, {TEXT("C"), D[2]}, {TEXT("D"), D[3]}, {TEXT("T"), X.Param(TEXT("Time"))}, {TEXT("W"), X.Param(TEXT("Whale"))} }));
		X.Out(X.Code(CMOT_Float3, TEXT("return normalize(N);"), { {TEXT("N"), N} }), MP_Normal);
		auto* PRest = X.ToVertex(Rest);
		X.Out(X.Code(CMOT_Float3, TEXT("float Up = smoothstep(-0.8, 1.8, P.z); float Line = smoothstep(0.5, 0.0, abs(P.z - 0.7)); float Fin = max(smoothstep(-7.0, -9.0, P.x), smoothstep(3.0, 3.6, P.z)); float2 Sc = float2(P.x * 1.5, P.z * 1.9); Sc.x += 0.5 * frac(floor(Sc.y) * 0.5) * 2.0; float Scale = length(frac(Sc) - float2(0.35, 0.5)); float3 C = lerp(float3(0.40, 0.47, 0.50), float3(0.025, 0.075, 0.11), Up) + Line * float3(0.04, 0.14, 0.16); C *= (0.75 + 0.35 * PMNoise(P * float3(2.2, 1.0, 3.0))) * (1.12 - 0.42 * smoothstep(0.35, 0.62, Scale)); C = lerp(C, float3(0.035, 0.060, 0.066) * (0.7 + 0.5 * frac(P.z * 1.7 + P.x * 0.4)), Fin); float Eye = length(P.xz - float2(10.2, 0.45)); return Eye < 0.62 ? (Eye < 0.36 ? 0.004 : float3(0.45, 0.42, 0.25)) : C * (abs(P.x - 7.6 + 0.12 * P.z * P.z) < 0.13 ? 0.5 : 1.0);"), { {TEXT("P"), PRest} }), MP_BaseColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return max(smoothstep(-7.0, -9.0, P.x), smoothstep(3.0, 3.6, P.z)) > 0.5 ? 0.75 : 0.36;"), { {TEXT("P"), PRest} }), MP_Roughness);
		X.Out(X.Code(CMOT_Float1, TEXT("return max(smoothstep(-7.0, -9.0, P.x), smoothstep(3.0, 3.6, P.z)) > 0.5 ? 0.0 : 0.35;"), { {TEXT("P"), PRest} }), MP_Metallic);
		X.Finish();
	}
	{
		FMat X(TEXT("M_Seabed"), C);
		X.M->bTangentSpaceNormal = false; X.M->bUsedWithNanite = true;
		auto *W = X.World(), *N = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionVertexNormalWS>()), *Cam = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionCameraPositionWS>());
		auto* S = X.Code(CMOT_Float4, TEXT("return PMSand(W, normalize(N), length(W - Cam));"), { {TEXT("W"), W}, {TEXT("N"), N}, {TEXT("Cam"), Cam} });
		X.Out(X.Code(CMOT_Float3, TEXT("return S.rgb;"), { {TEXT("S"), S} }), MP_BaseColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return S.a;"), { {TEXT("S"), S} }), MP_Roughness);
		X.Out(X.Code(CMOT_Float1, TEXT("return 0.30 + 0.0 * W.x;"), { {TEXT("W"), W} }), MP_Specular);
		X.Out(X.Code(CMOT_Float3, TEXT("return PMSandNormal(W, normalize(N), length(W - Cam));"), { {TEXT("W"), W}, {TEXT("N"), N}, {TEXT("Cam"), Cam} }), MP_Normal);
		X.Finish();
	}
	for (int32 Kind = 0; Kind < 2; ++Kind)
	{
		FMat X(Kind ? TEXT("M_Coral") : TEXT("M_Reef"), C);
		X.M->bTangentSpaceNormal = false; X.M->bUsedWithNanite = true; X.M->bUsedWithInstancedStaticMeshes = true;
		auto *W = X.World(), *N = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionVertexNormalWS>()), *L = X.Rest();
		auto* Tint = X.E<UMaterialExpressionPerInstanceCustomData>(); Tint->DataIndex = 0;
		auto* S = X.Code(CMOT_Float4, Kind ? TEXT("return PMCoral(L, W, normalize(N), Tint);") : TEXT("return PMRock(W, normalize(N), Tint);"), { {TEXT("L"), L}, {TEXT("W"), W}, {TEXT("N"), N}, {TEXT("Tint"), Tint} });
		X.Out(X.Code(CMOT_Float3, TEXT("return S.rgb;"), { {TEXT("S"), S} }), MP_BaseColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return S.a;"), { {TEXT("S"), S} }), MP_Roughness);
		X.Out(X.Code(CMOT_Float1, TEXT("return 0.30 + 0.0 * W.x;"), { {TEXT("W"), W} }), MP_Specular);
		X.Out(X.Code(CMOT_Float3, Kind ? TEXT("return PMBump(W * 0.55, normalize(N), 0.55);") : TEXT("return PMBump(W * 0.10, PMBump(W * 0.021, normalize(N), 0.9), 0.75);"), { {TEXT("W"), W}, {TEXT("N"), N} }), MP_Normal);
		X.Finish();
	}
	{
		// Kelp: light passes through the blades, and the whole plant leans with a slow swell.
		FMat X(TEXT("M_Kelp"), C);
		X.M->SetShadingModel(MSM_TwoSidedFoliage);
		X.M->TwoSided = true; X.M->bUsedWithInstancedStaticMeshes = true;
		auto *Uv = X.UV(), *L = X.Rest();
		auto* Tint = X.E<UMaterialExpressionPerInstanceCustomData>(); Tint->DataIndex = 0;
		auto* Phase = X.E<UMaterialExpressionPerInstanceCustomData>(); Phase->DataIndex = 1;
		X.Out(X.Code(CMOT_Float3, TEXT(
			"float H = max(L.z, 0.0) / 600.0, K = Ph * 6.2831853;\n"
			"float S = sin(T * 0.62 + K * 0.4 - H * 1.9), S2 = sin(T * 1.7 + K - H * 5.0 + L.x * 0.02);\n"
			"return float3(0.86, 0.5, 0.0) * (0.35 + S) * 105.0 * H * H + float3(-0.4, 0.8, 0.0) * S2 * 15.0 * H + float3(0, 0, -34.0) * H * H * S * S;"),
			{ {TEXT("L"), L}, {TEXT("Ph"), Phase}, {TEXT("T"), X.Animated(TEXT("Time"), TEXT("PrevTime"))} }), MP_WorldPositionOffset);
		auto* PRest = X.ToVertex(L);
		auto* Col = X.Code(CMOT_Float3, TEXT("float Vein = smoothstep(0.10, 0.0, abs(UV.x - 0.5)); float3 G = lerp(float3(0.030, 0.050, 0.014), float3(0.085, 0.092, 0.022), saturate(UV.y + (Tint - 0.5) * 0.8)); return G * (0.65 + 0.6 * PMNoise(P * 0.35)) * (1.0 + 0.5 * Vein);"), { {TEXT("UV"), Uv}, {TEXT("P"), PRest}, {TEXT("Tint"), Tint} });
		X.Out(Col, MP_BaseColor);
		X.Out(X.Code(CMOT_Float3, TEXT("return C * float3(1.0, 1.5, 0.8);"), { {TEXT("C"), Col} }), MP_SubsurfaceColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return 0.78 + 0.0 * C.x;"), { {TEXT("C"), Col} }), MP_Roughness);
		X.Out(X.Code(CMOT_Float1, TEXT("return 0.12 + 0.0 * C.x;"), { {TEXT("C"), Col} }), MP_Specular);
		X.Finish();
	}
	{
		// The light itself carries the caustics, so they land on every surface and carve shafts in the volumetric fog.
		FMat X(TEXT("M_CausticLight"), C);
		X.M->MaterialDomain = MD_LightFunction;
		X.M->SetShadingModel(MSM_Unlit);
		X.Out(X.Code(CMOT_Float3, TEXT("float2 Q = W.xy + W.z * float2(0.335, 0.226); float Broad = smoothstep(0.40, 0.62, PMFbm(float3(Q * 0.0022, T * 0.12), 3)); float2 Warp = float2(PMNoise(float3(Q * 0.006, T * 0.25)), PMNoise(float3(Q * 0.006 + 40.0, T * 0.25))) * 60.0; return (0.26 + 0.62 * Broad) * (0.62 + 1.25 * PMCausticWeb((Q + Warp) * 0.0105, T));"), { {TEXT("W"), X.World()}, {TEXT("T"), X.Param(TEXT("Time"))} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		// Seen from below: a bright Snell window straight up, dark total reflection around it.
		FMat X(TEXT("M_Surface"), C);
		X.M->SetShadingModel(MSM_Unlit);
		X.M->TwoSided = true;
		X.Out(X.Code(CMOT_Float3, TEXT(
			"float3 V = normalize(W - Cam); float2 Q = W.xy * 0.003;\n"
			"float2 G = float2(PMNoise(float3(Q * 2.0, T * 0.5)) - 0.5, PMNoise(float3(Q * 2.0 + 31.0, T * 0.5)) - 0.5) + 0.5 * float2(PMNoise(float3(Q * 7.0, T * 1.1)) - 0.5, PMNoise(float3(Q * 7.0 + 17.0, T * 1.1)) - 0.5);\n"
			"float Up = abs(dot(V, normalize(float3(G * 0.55, 1.0))));\n"
			"float Window = smoothstep(0.58, 0.98, Up);\n"
			"float Sun = pow(saturate(dot(normalize(V + float3(G * 0.35, 0)), normalize(float3(-0.31, -0.21, 0.93)))), 90.0);\n"
			"return (lerp(float3(0.002, 0.030, 0.052), float3(0.10, 0.42, 0.56), Window) + Sun * float3(4, 5.2, 5) + PMCausticWeb(W.xy * 0.004, T) * float3(0.10, 0.22, 0.24) * (0.15 + Window)) * smoothstep(15000.0, 3500.0, length(W - Cam));"),
			{ {TEXT("W"), X.World()}, {TEXT("Cam"), X.E<UMaterialExpressionCameraPositionWS>()}, {TEXT("T"), X.Param(TEXT("Time"))} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		// Sun shafts: long soft cards aligned with the light that turn about their axis towards the camera.
		FMat X(TEXT("M_Shafts"), C);
		X.M->BlendMode = BLEND_Additive;
		X.M->SetShadingModel(MSM_Unlit);
		X.M->TwoSided = true;
		auto *Rest = X.Rest(), *Uv = X.UV(), *Cam = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionCameraPositionWS>());
		auto* Id = X.E<UMaterialExpressionTextureCoordinate>(); Id->CoordinateIndex = 1;
		X.Out(X.Code(CMOT_Float3, TEXT(
			"float3 R = P - float3(0, UV.x - 0.5, UV.y - 0.5) * 0.4, L = float3(0.3106, 0.2095, -0.9272);\n"
			"float3 Side = normalize(cross(L, Cam - R));\n"
			"return R + Side * (UV.x - 0.5) * lerp(160.0, 520.0, Id.x) * (0.55 + 0.75 * UV.y) + L * UV.y * lerp(2200.0, 3400.0, Id.y) - P;"),
			{ {TEXT("P"), Rest}, {TEXT("UV"), Uv}, {TEXT("Id"), Id}, {TEXT("Cam"), Cam} }), MP_WorldPositionOffset);
		// Without this the cards cut a hard line where they enter the whale.
		auto* Soft = X.E<UMaterialExpressionDepthFade>(); Soft->FadeDistanceDefault = 450.f;
		X.Out(X.Code(CMOT_Float3, TEXT(
			"float U = UV.x * 2.0 - 1.0, Soft = pow(saturate(1.0 - U * U), 2.0);\n"
			"float Fibre = 0.45 + 0.55 * PMNoise(float3(UV.x * 7.0 + Id.x * 50.0, UV.y * 0.6, T * 0.22));\n"
			"float Breathe = smoothstep(0.30, 0.80, PMNoise(float3(Id * 40.0, T * 0.16)));\n"
			"float Along = smoothstep(0.0, 0.10, UV.y) * pow(saturate(1.0 - UV.y), 1.5), D = length(W - Cam);\n"
			"return float3(0.10, 0.42, 0.50) * 0.34 * Soft * Fibre * Breathe * Along * smoothstep(150.0, 900.0, D) * smoothstep(7000.0, 3500.0, D) * Fade;"),
			{ {TEXT("UV"), Uv}, {TEXT("Id"), Id}, {TEXT("W"), X.World()}, {TEXT("Cam"), Cam}, {TEXT("T"), X.Param(TEXT("Time"))}, {TEXT("Fade"), Soft} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		// Marine snow: a box of quads that wraps around the camera, so the water is never empty.
		FMat X(TEXT("M_Motes"), C);
		X.M->BlendMode = BLEND_Additive;
		X.M->SetShadingModel(MSM_Unlit);
		X.M->TwoSided = true;
		auto *Rest = X.Rest(), *Uv = X.UV(), *Cam = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionCameraPositionWS>());
		X.Out(X.Code(CMOT_Float3, TEXT(
			"float3 R = P - float3(0, UV.x - 0.5, UV.y - 0.5) * 0.4; float3 H = R * 0.173; float3 Q = R + float3(sin(T * 0.31 + H.y), cos(T * 0.27 + H.z), sin(T * 0.23 + H.x)) * 14.0 - float3(T * 5.0, 0, T * 3.0);\n"
			"Q = Cam + (frac((Q - Cam) / 1600.0) - 0.5) * 1600.0;\n"
			"float3 F = normalize(Cam - Q), U = normalize(cross(F, float3(0.01, 0.02, 1))), V = cross(U, F);\n"
			"return Q + (U * (UV.x - 0.5) + V * (UV.y - 0.5)) * (0.7 + 1.1 * frac(R.x * 3.7)) - P;"), { {TEXT("P"), Rest}, {TEXT("UV"), Uv}, {TEXT("Cam"), Cam}, {TEXT("T"), X.Animated(TEXT("Time"), TEXT("PrevTime"))} }), MP_WorldPositionOffset);
		X.Out(X.Code(CMOT_Float3, TEXT("float R = length(UV - 0.5) * 2.0, D = length(W - Cam); return float3(0.35, 0.8, 0.9) * exp(-R * R * 4.0) * saturate(1.0 - R) * 0.35 * smoothstep(40.0, 160.0, D) * smoothstep(800.0, 400.0, D);"), { {TEXT("UV"), Uv}, {TEXT("W"), X.World()}, {TEXT("Cam"), Cam} }), MP_EmissiveColor);
		X.Finish();
	}
}

void MakeCosmosMaterials()
{
	UMaterialParameterCollection* C = MakeCollection();
	const TCHAR* Lib = TEXT("/Project/Cosmos.ush");
	auto Cam = [](FMat& X) { return static_cast<UMaterialExpression*>(X.E<UMaterialExpressionCameraPositionWS>()); };
	{
		FMat X(TEXT("M_Space"), C); X.Library = Lib;
		X.M->SetShadingModel(MSM_Unlit);
		X.Out(X.Code(CMOT_Float3, TEXT("float3 D = normalize(W - Cam); float S = dot(D, normalize(Sun.xyz)); return PMSpace(D) * Sky + Disc * (float3(1, 0.93, 0.82) * 60.0 * smoothstep(0.99985, 0.99992, S) + float3(1, 0.75, 0.5) * (1.6 * pow(saturate(S), 3000.0) + 0.16 * pow(saturate(S), 90.0)));"),
			{ {TEXT("W"), X.World()}, {TEXT("Cam"), Cam(X)}, {TEXT("Sky"), X.Param(TEXT("Sky"))}, {TEXT("Disc"), X.Param(TEXT("SunDisc"))}, {TEXT("Sun"), X.Param(TEXT("Whale"))} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		FMat X(TEXT("M_Nebula"), C); X.Library = Lib;
		X.M->BlendMode = BLEND_AlphaComposite; X.M->SetShadingModel(MSM_Unlit); X.M->bDisableDepthTest = true;
		auto* Steps = X.E<UMaterialExpressionScalarParameter>(); Steps->ParameterName = TEXT("Steps"); Steps->DefaultValue = 28; Steps->bUseCustomPrimitiveData = true; Steps->PrimitiveDataIndex = 0;
		auto* N = X.Code(CMOT_Float4, TEXT("return PMNebula(Cam, normalize(W - Cam), T, InterleavedGradientNoise(Parameters.SvPosition.xy, View.StateFrameIndexMod8), Sun.xyz, Glow, int(N));"),
			{ {TEXT("W"), X.World()}, {TEXT("Cam"), Cam(X)}, {TEXT("T"), X.Param(TEXT("Time"))}, {TEXT("Sun"), X.Param(TEXT("Whale"))}, {TEXT("Glow"), X.Param(TEXT("Dissolve"))}, {TEXT("N"), Steps} });
		X.Out(X.Code(CMOT_Float3, TEXT("return N.rgb;"), { {TEXT("N"), N} }), MP_EmissiveColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return N.a;"), { {TEXT("N"), N} }), MP_Opacity);
		X.Finish();
	}
	{
		FMat X(TEXT("M_Stars"), C); X.Library = Lib;
		X.M->BlendMode = BLEND_Additive; X.M->SetShadingModel(MSM_Unlit); X.M->TwoSided = true;
		auto *Rest = X.Rest(), *Uv = X.UV(), *K = Cam(X);
		auto* Id = X.E<UMaterialExpressionTextureCoordinate>(); Id->CoordinateIndex = 1;
		auto* Layer = X.E<UMaterialExpressionScalarParameter>(); Layer->ParameterName = TEXT("Layer"); Layer->bUseCustomPrimitiveData = true; Layer->PrimitiveDataIndex = 0;
		X.Out(X.Code(CMOT_Float3, TEXT(
			"float Heat; float3 Q = PMStar(Id + Layer, T, Heat); float D = length(Cam - Q), H = frac(Id.x * 53.0 + Id.y * 17.0);\n"
			"float3 F = (Cam - Q) / max(D, 1.0), U = normalize(cross(F, float3(0.01, 0.02, 1))), V = cross(U, F);\n"
			"float Size = max(1.6 + 3.4 * pow(H, 8.0) * 2.0, D * 0.0011) * (D > 60.0 ? 1.0 : D / 60.0);\n"
			"return Q + (U * (UV.x - 0.5) + V * (UV.y - 0.5)) * 2.0 * Size - P;"),
			{ {TEXT("P"), Rest}, {TEXT("UV"), Uv}, {TEXT("Id"), Id}, {TEXT("Layer"), Layer}, {TEXT("Cam"), K}, {TEXT("T"), X.Animated(TEXT("Time"), TEXT("PrevTime"))} }), MP_WorldPositionOffset);
		auto* Tone = X.ToVertex(X.Code(CMOT_Float4, TEXT("float Heat; float3 Q = PMStar(Id + Layer, T, Heat); float D = length(Cam - Q), H = frac(Id.x * 53.0 + Id.y * 17.0), S = 1.6 + 6.8 * pow(H, 8.0); float Dim = min(1.0, pow(S / (D * 0.0011), 2.0)); return float4(PMStarColor(Heat, H) * Dim * (0.7 + 2.5 * pow(H, 12.0)), smoothstep(1.65, 2.5, T));"),
			{ {TEXT("Id"), Id}, {TEXT("Layer"), Layer}, {TEXT("Cam"), K}, {TEXT("T"), X.Param(TEXT("Time"))} }));
		X.Out(X.Code(CMOT_Float3, TEXT("float R = length(UV - 0.5) * 2.0; return Tone.rgb * Tone.a * exp(-R * R * 5.0) * saturate(1.0 - R) * (0.55 + 2.2 * exp(-max(T - 1.7, 0.0) * 0.9));"), { {TEXT("UV"), Uv}, {TEXT("Tone"), Tone}, {TEXT("T"), X.Param(TEXT("Time"))} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		FMat X(TEXT("M_Planet"), C); X.Library = Lib;
		X.M->bTangentSpaceNormal = false;
		auto *L = X.Rest(), *Age = X.Param(TEXT("Dissolve"));
		auto* S = X.Code(CMOT_Float4, TEXT("float3 G; return PMPlanetColor(normalize(L), Age, G);"), { {TEXT("L"), L}, {TEXT("Age"), Age} });
		X.Out(X.Code(CMOT_Float3, TEXT("return S.rgb;"), { {TEXT("S"), S} }), MP_BaseColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return S.a;"), { {TEXT("S"), S} }), MP_Roughness);
		X.Out(X.Code(CMOT_Float3, TEXT("float3 G; PMPlanetColor(normalize(L), Age, G); return G;"), { {TEXT("L"), L}, {TEXT("Age"), Age} }), MP_EmissiveColor);
		X.Out(X.LocalToWorld(X.Code(CMOT_Float3, TEXT("float3 P = normalize(L); return PMPlanetNormal(P, P, Age);"), { {TEXT("L"), L}, {TEXT("Age"), Age} })), MP_Normal);
		X.Finish();
	}
	{
		FMat X(TEXT("M_CloudShell"), C); X.Library = Lib;
		X.M->BlendMode = BLEND_Translucent; X.M->SetShadingModel(MSM_Unlit);
		auto *L = X.Rest();
		auto* Cover = X.Code(CMOT_Float1, TEXT("return PMCloudCover(normalize(L), T, Age);"), { {TEXT("L"), L}, {TEXT("T"), X.Param(TEXT("Time"))}, {TEXT("Age"), X.Param(TEXT("Dissolve"))} });
		X.Out(X.Code(CMOT_Float1, TEXT("return C * 0.94;"), { {TEXT("C"), Cover} }), MP_Opacity);
		X.Out(X.Code(CMOT_Float3, TEXT("float D = dot(normalize(N), normalize(Sun.xyz)); return lerp(float3(1.0, 0.45, 0.22), 1.0, smoothstep(0.0, 0.35, D)) * smoothstep(-0.10, 0.75, D) * (0.95 + 0.75 * C) + 0.002;"), { {TEXT("N"), X.E<UMaterialExpressionVertexNormalWS>()}, {TEXT("Sun"), X.Param(TEXT("Whale"))}, {TEXT("C"), Cover} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		FMat X(TEXT("M_AirShell"), C); X.Library = Lib;
		X.M->BlendMode = BLEND_Additive; X.M->SetShadingModel(MSM_Unlit);
		X.Out(X.Code(CMOT_Float3, TEXT("return PMAir(Cam, normalize(W - Cam), normalize(Sun.xyz), 1000.0, Age);"), { {TEXT("W"), X.World()}, {TEXT("Cam"), Cam(X)}, {TEXT("Sun"), X.Param(TEXT("Whale"))}, {TEXT("Age"), X.Param(TEXT("Dissolve"))} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		FMat X(TEXT("M_Land"), C); X.Library = Lib;
		X.M->bTangentSpaceNormal = false; X.M->bUsedWithNanite = true;
		auto *W = X.World(), *N = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionVertexNormalWS>()), *K = Cam(X);
		// The same rule as FPMLand::SproutTime.
		auto* S = X.Code(CMOT_Float4, TEXT("return PMLand(W, normalize(N), length(W - Cam), T, 11.6 + 11.0 * saturate((W.x * 0.01 + 1900.0) / 3300.0), Rise);"), { {TEXT("W"), W}, {TEXT("N"), N}, {TEXT("Cam"), K}, {TEXT("T"), X.Param(TEXT("Time"))}, {TEXT("Rise"), X.Param(TEXT("Rise"))} });
		X.Out(X.Code(CMOT_Float3, TEXT("return S.rgb;"), { {TEXT("S"), S} }), MP_BaseColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return S.a;"), { {TEXT("S"), S} }), MP_Roughness);
		X.Out(X.Code(CMOT_Float1, TEXT("return 0.25 + 0.0 * W.x;"), { {TEXT("W"), W} }), MP_Specular);
		X.Out(X.Code(CMOT_Float3, TEXT("float D = length(W - Cam); N = PMBump(W * 0.0011, normalize(N), 0.35 + 0.5 * saturate((1.0 - N.z) * 2.5)); [branch] if (D < 26000.0) { N = normalize(lerp(PMBump(W * 0.0065, N, 0.6), N, smoothstep(12000.0, 26000.0, D))); } [branch] if (D < 6000.0) { N = normalize(lerp(PMBump(W * 0.034, N, 0.5), N, smoothstep(2000.0, 6000.0, D))); } return N;"), { {TEXT("W"), W}, {TEXT("N"), N}, {TEXT("Cam"), K} }), MP_Normal);
		X.Finish();
	}
	{
		FMat X(TEXT("M_Tree"), C); X.Library = Lib;
		X.M->SetShadingModel(MSM_TwoSidedFoliage); X.M->TwoSided = true; X.M->bUsedWithNanite = true; X.M->bUsedWithInstancedStaticMeshes = true;
		auto *L = X.Rest(), *VC = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionVertexColor>());
		auto* Start = X.E<UMaterialExpressionPerInstanceCustomData>(); Start->DataIndex = 0;
		auto* Tint = X.E<UMaterialExpressionPerInstanceCustomData>(); Tint->DataIndex = 1;
		// Growth scales the plant about its foot; leaves open last. A little overshoot gives it spring.
		X.Out(X.LocalToWorld(X.Code(CMOT_Float3, TEXT(
			"float U = saturate((T - S) / 2.4), G = 1.0 - pow(1.0 - U, 3.0) * cos(U * 5.0); float H = L.z / 1400.0;\n"
			"float3 Sway = float3(sin(T * 1.3 + S * 9.0 + H * 2.0), cos(T * 1.1 + S * 7.0), 0) * 16.0 * H * H + Leaf * sin(T * 3.1 + L.yzx * 0.05 + S * 20.0) * 2.2;\n"
			"return L * (max(G, 0.0) - 1.0) + Sway * U;"), { {TEXT("L"), L}, {TEXT("T"), X.Animated(TEXT("Time"), TEXT("PrevTime"))}, {TEXT("S"), Start}, {TEXT("Leaf"), VC, 1} }), true), MP_WorldPositionOffset);
		auto* Col = X.Code(CMOT_Float3, TEXT("float3 G = lerp(float3(0.026, 0.055, 0.012), float3(0.105, 0.125, 0.022), saturate(R * 0.6 + Tint * 0.55 - 0.1)); G = lerp(G, float3(0.20, 0.095, 0.018), smoothstep(0.93, 0.98, Tint) * 0.6); return lerp(float3(0.070, 0.050, 0.036), G, Leaf);"), { {TEXT("Leaf"), VC, 1}, {TEXT("R"), VC, 2}, {TEXT("Tint"), Tint} });
		X.Out(Col, MP_BaseColor);
		X.Out(X.Code(CMOT_Float3, TEXT("return C * Leaf * float3(1.3, 1.7, 0.8);"), { {TEXT("C"), Col}, {TEXT("Leaf"), VC, 1} }), MP_SubsurfaceColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return 0.72 + 0.0 * C.x;"), { {TEXT("C"), Col} }), MP_Roughness);
		X.Out(X.Code(CMOT_Float1, TEXT("return 0.2 + 0.0 * C.x;"), { {TEXT("C"), Col} }), MP_Specular);
		X.Finish();
	}
	{
		FMat X(TEXT("M_Sea"), C); X.Library = Lib;
		X.M->bTangentSpaceNormal = false; X.M->TwoSided = true;
		auto *W = X.World(), *VC = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionVertexColor>()), *K = Cam(X), *T = X.Param(TEXT("Time"));
		auto* Foam = X.Code(CMOT_Float1, TEXT("float Line = Shoal + 0.05 * sin(T * 0.9 + PMNoise(W * 0.0012) * 9.0); return smoothstep(0.80, 0.97, Line + (PMFbm(float3(W.xy * 0.004, T * 0.25), 4) - 0.45) * 0.55) * Surf;"), { {TEXT("Shoal"), VC, 1}, {TEXT("Surf"), VC, 2}, {TEXT("W"), W}, {TEXT("T"), T} });
		X.Out(X.Code(CMOT_Float3, TEXT("return lerp(lerp(float3(0.0035, 0.020, 0.036), float3(0.035, 0.170, 0.165), smoothstep(0.02, 0.75, Shoal)), 0.75, F);"), { {TEXT("Shoal"), VC, 1}, {TEXT("F"), Foam} }), MP_BaseColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return lerp(0.07, 0.7, F) + 0.16 * saturate(length(W - Cam) / 300000.0);"), { {TEXT("F"), Foam}, {TEXT("W"), W}, {TEXT("Cam"), K} }), MP_Roughness);
		X.Out(X.Code(CMOT_Float3, TEXT("float3 N = PMSeaNormal(W.xy, T, length(W - Cam)); return Cam.z < 0.0 ? -N : N;"), { {TEXT("W"), W}, {TEXT("T"), T}, {TEXT("Cam"), K} }), MP_Normal);
		X.Finish();
	}
	{
		FMat X(TEXT("M_Cumulus"), C); X.Library = Lib;
		X.M->MaterialDomain = MD_Volume; X.M->BlendMode = BLEND_Additive; X.M->bUsedWithVolumetricCloud = true;
		auto* D = X.Code(CMOT_Float1, TEXT("return PMCloudDensity(W, T);"), { {TEXT("W"), X.World()}, {TEXT("T"), X.Param(TEXT("Time"))} });
		X.Out(X.Code(CMOT_Float3, TEXT("return 0.02 * D;"), { {TEXT("D"), D} }), MP_SubsurfaceColor);
		X.Out(X.Code(CMOT_Float3, TEXT("return 0.98 + 0.0 * D;"), { {TEXT("D"), D} }), MP_BaseColor);
		X.Finish();
	}
}

void MakeCityMaterials()
{
	UMaterialParameterCollection* C = MakeCollection();
	const TCHAR* Lib = TEXT("/Project/City.ush");
	auto Data = [](FMat& X, int32 I) { auto* D = X.E<UMaterialExpressionPerInstanceCustomData>(); D->DataIndex = I; return static_cast<UMaterialExpression*>(D); };
	{
		FMat X(TEXT("M_Facade"), C); X.Library = Lib;
		X.M->bUsedWithNanite = true; X.M->bUsedWithInstancedStaticMeshes = true;
		auto *W = X.World(), *VC = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionVertexColor>()), *K = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionCameraPositionWS>()), *T = X.Param(TEXT("Time")), *Id = Data(X, 0);
		auto* S = X.Code(CMOT_Float4, TEXT("float3 V = W - Cam; float D = length(V); return PMFacade(UV, normalize(N), V / D, VC, Id, D, PMPower(W, T), T);"),
			{ {TEXT("W"), W}, {TEXT("Cam"), K}, {TEXT("UV"), X.UV()}, {TEXT("N"), X.E<UMaterialExpressionVertexNormalWS>()}, {TEXT("VC"), VC, 0}, {TEXT("Id"), Id}, {TEXT("T"), T} });
		X.Out(X.Code(CMOT_Float3, TEXT("return S.rgb;"), { {TEXT("S"), S} }), MP_EmissiveColor);
		X.Out(X.Code(CMOT_Float3, TEXT("float G = PMFbm(W * 0.012, 3); float3 Wall = lerp(float3(0.045, 0.047, 0.052), float3(0.16, 0.14, 0.12), frac(Id * 9.7)) * (0.5 + G); return lerp(Wall, float3(0.012, 0.015, 0.020), S.a);"), { {TEXT("S"), S}, {TEXT("W"), W}, {TEXT("Id"), Id} }), MP_BaseColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return lerp(0.42, 0.09, S.a);"), { {TEXT("S"), S} }), MP_Roughness);
		X.Finish();
	}
	for (int32 Walk = 0; Walk < 2; ++Walk)
	{
		FMat X(Walk ? TEXT("M_Pavement") : TEXT("M_Street"), C); X.Library = Lib;
		X.M->bTangentSpaceNormal = false; X.M->bUsedWithNanite = true; X.M->bUsedWithInstancedStaticMeshes = true;
		auto *W = X.World(), *K = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionCameraPositionWS>());
		auto* S = X.Code(CMOT_Float4, Walk ? TEXT("return PMStreet(W, length(W - Cam), 1.0);") : TEXT("return PMStreet(W, length(W - Cam), 0.0);"), { {TEXT("W"), W}, {TEXT("Cam"), K} });
		X.Out(X.Code(CMOT_Float3, TEXT("return S.rgb;"), { {TEXT("S"), S} }), MP_BaseColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return S.a;"), { {TEXT("S"), S} }), MP_Roughness);
		X.Out(X.Code(CMOT_Float3, TEXT("return N.z > 0.7 ? PMStreetNormal(W, length(W - Cam), T) : N;"), { {TEXT("W"), W}, {TEXT("Cam"), K}, {TEXT("T"), X.Param(TEXT("Time"))}, {TEXT("N"), X.E<UMaterialExpressionVertexNormalWS>()} }), MP_Normal);
		X.Finish();
	}
	{
		FMat X(TEXT("M_Car"), C); X.Library = Lib;
		X.M->bUsedWithInstancedStaticMeshes = true;
		auto *VC = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionVertexColor>()), *Id = Data(X, 3), *V = Data(X, 1);
		auto* Lane = X.LocalToWorld(X.Code(CMOT_Float3, TEXT("return float3(frac(S + T * V / L) * L, 0, 0);"), { {TEXT("T"), X.Animated(TEXT("Time"), TEXT("PrevTime"))}, {TEXT("S"), Data(X, 0)}, {TEXT("V"), V}, {TEXT("L"), Data(X, 2)} }), true);
		// Once the shock has passed (after 30 s), nothing holds a flying car up.
		X.Out(X.Code(CMOT_Float3, TEXT("if (T > 30.0) { float A = max(0.0, T - 30.0 - PMHit((W + O).xy)); O.z -= 420.0 * A * A; } return O;"), { {TEXT("O"), Lane}, {TEXT("W"), X.StillWorld()}, {TEXT("T"), X.Animated(TEXT("Time"), TEXT("PrevTime"))} }), MP_WorldPositionOffset);
		X.Out(X.Code(CMOT_Float3, TEXT("if (P.b > 0.5) { return 0.012; } if (P.r > 0.25) { return 0.008; } float H = frac(Id * 7.0); return H < 0.35 ? 0.35 : H < 0.7 ? 0.015 : lerp(0.03, PMNeon(Id * 11.0) * 0.45, 0.8);"), { {TEXT("P"), VC, 0}, {TEXT("Id"), Id} }), MP_BaseColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return P.b > 0.5 ? 0.7 : P.r > 0.25 ? 0.05 : 0.16;"), { {TEXT("P"), VC, 0} }), MP_Roughness);
		X.Out(X.Code(CMOT_Float1, TEXT("return P.b > 0.5 || P.r > 0.25 ? 0.0 : 0.35;"), { {TEXT("P"), VC, 0} }), MP_Metallic);
		X.Out(X.Code(CMOT_Float3, TEXT("return P.r > 0.75 ? (P.g > 0.5 ? float3(1.0, 0.94, 0.82) * 30.0 : float3(1.0, 0.03, 0.015) * (V < 1.0 ? 22.0 : 9.0)) * PMPower(W, T) : 0.0;"), { {TEXT("P"), VC, 0}, {TEXT("V"), V}, {TEXT("W"), X.World()}, {TEXT("T"), X.Param(TEXT("Time"))} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		FMat X(TEXT("M_Lamp"), C); X.Library = Lib;
		X.M->bUsedWithNanite = true; X.M->bUsedWithInstancedStaticMeshes = true;
		auto* VC = X.E<UMaterialExpressionVertexColor>();
		X.Out(X.Code(CMOT_Float3, TEXT("return 0.03 + 0.0 * P;"), { {TEXT("P"), VC, 0} }), MP_BaseColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return 0.3 + 0.0 * P.r;"), { {TEXT("P"), VC, 0} }), MP_Roughness);
		X.Out(X.Code(CMOT_Float3, TEXT("return P.r * float3(1.0, 0.72, 0.42) * 26.0 * PMPower(W, T);"), { {TEXT("P"), VC, 0}, {TEXT("W"), X.World()}, {TEXT("T"), X.Param(TEXT("Time"))} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		FMat X(TEXT("M_Sign"), C); X.Library = Lib;
		X.M->bUsedWithInstancedStaticMeshes = true;
		auto *L = X.Rest(), *VC = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionVertexColor>());
		X.Out(X.Code(CMOT_Float3, TEXT("return 0.02 + 0.0 * P;"), { {TEXT("P"), VC, 0} }), MP_BaseColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return 0.25 + 0.0 * P.r;"), { {TEXT("P"), VC, 0} }), MP_Roughness);
		// Mirrored on the rear face so that both sides read in the same direction.
		X.Out(X.Code(CMOT_Float3, TEXT("if (abs(L.x) < 49.0) { return 0.0; } float2 P = float2(L.x > 0.0 ? 0.5 + L.y * 0.01 : 0.5 - L.y * 0.01, 0.5 + L.z * 0.01); return PMSign(P, float2(Sx, Sy), Id, T) * 2.2 * PMPower(W, T);"),
			{ {TEXT("L"), L}, {TEXT("Id"), Data(X, 0)}, {TEXT("Sx"), Data(X, 1)}, {TEXT("Sy"), Data(X, 2)}, {TEXT("T"), X.Param(TEXT("Time"))}, {TEXT("W"), X.World()} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		FMat X(TEXT("M_Rain"), C); X.Library = Lib;
		X.M->BlendMode = BLEND_Additive; X.M->SetShadingModel(MSM_Unlit); X.M->TwoSided = true;
		auto *Rest = X.Rest(), *Uv = X.UV(), *K = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionCameraPositionWS>());
		X.Out(X.Code(CMOT_Float3, TEXT(
			"float3 R = P - float3(0, UV.x - 0.5, UV.y - 0.5) * 0.4; float H = frac(R.x * 0.713 + R.y * 0.317); float3 Fall = normalize(float3(0.10, 0.05, -1.0));\n"
			"float3 Box = float3(3200, 3200, 2400), Q = Cam + (frac((R * float3(3.2, 3.2, 2.4) / 1.6 + Fall * T * (1050.0 + 250.0 * H) - Cam) / Box) - 0.5) * Box;\n"
			"float3 V = Q - Cam; float D = length(V); float3 S = normalize(cross(Fall, V));\n"
			"return Q + S * (UV.x - 0.5) * max(0.45, D * 0.0011) + Fall * (UV.y - 0.5) * (38.0 + 30.0 * H) - P;"), { {TEXT("P"), Rest}, {TEXT("UV"), Uv}, {TEXT("Cam"), K}, {TEXT("T"), X.Animated(TEXT("Time"), TEXT("PrevTime"))} }), MP_WorldPositionOffset);
		X.Out(X.Code(CMOT_Float3, TEXT("float D = length(W - Cam); float2 E = abs(UV - 0.5) * 2.0; return float3(0.55, 0.62, 0.75) * 0.16 * (1.0 - E.x) * (1.0 - E.y * E.y) * smoothstep(60.0, 220.0, D) * smoothstep(1500.0, 700.0, D) * PMPower(W, T);"), { {TEXT("UV"), Uv}, {TEXT("W"), X.World()}, {TEXT("Cam"), K}, {TEXT("T"), X.Param(TEXT("Time"))} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		FMat X(TEXT("M_CitySky"), C); X.Library = Lib;
		X.M->SetShadingModel(MSM_Unlit); X.M->bIsSky = true;
		X.Out(X.Code(CMOT_Float3, TEXT("float3 D = normalize(W - Cam); return PMCitySky(D, T) + PMStar(Cam, D, T);"), { {TEXT("W"), X.World()}, {TEXT("Cam"), X.E<UMaterialExpressionCameraPositionWS>()}, {TEXT("T"), X.Param(TEXT("Time"))} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		// The whale of the last chapter returns as light. Same deformation, so it swims the same way.
		FMat X(TEXT("M_Hologram"), C);
		X.M->BlendMode = BLEND_Additive; X.M->SetShadingModel(MSM_Unlit);
		auto *Rest = X.Rest(), *VC = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionVertexColor>()), *Uv = X.UV(), *T = X.Param(TEXT("Time"));
		X.Out(X.LocalToWorld(X.Code(CMOT_Float3, TEXT("return PMWhaleDeform(P, float4(RGB.r, UV.x, RGB.b, A), T, 1400.0) - P;"), { {TEXT("UV"), Uv}, {TEXT("P"), Rest}, {TEXT("RGB"), VC, 0}, {TEXT("A"), VC, 4}, {TEXT("T"), X.Animated(TEXT("Time"), TEXT("PrevTime"))} })), MP_WorldPositionOffset);
		X.Out(X.Code(CMOT_Float3, TEXT(
			"float3 V = normalize(Cam - W); float F = pow(1.0 - saturate(abs(dot(V, normalize(N)))), 2.2);\n"
			"float Scan = 0.82 + 0.18 * sin(W.z * 0.045 - T * 5.0), Sweep = exp(-pow(frac(W.z * 0.00023 - T * 0.16) - 0.5, 2.0) * 260.0);\n"
			"float Skin = PMFbm(P * 0.03, 4); float3 C = lerp(float3(0.05, 0.55, 1.0), float3(0.75, 0.20, 1.0), saturate(P.x * 0.0007 + 0.5));\n"
			"return C * (0.07 + 1.3 * F + 0.30 * smoothstep(0.42, 0.62, Skin) + 1.0 * Sweep) * Scan * smoothstep(1.5, 4.5, T) * 1.7;"),
			{ {TEXT("W"), X.World()}, {TEXT("Cam"), X.E<UMaterialExpressionCameraPositionWS>()}, {TEXT("N"), X.E<UMaterialExpressionVertexNormalWS>()}, {TEXT("P"), X.ToVertex(Rest)}, {TEXT("T"), T} }), MP_EmissiveColor);
		X.Finish();
	}
}

struct FMeshOptions { const TCHAR* Material; float BoundsPad = 0.f; bool bKeepSlivers = false; const TArray<FVector2f>* UV1 = nullptr; bool bNanite = false; bool bLeaves = false; };

void MakeMesh(const TCHAR* Name, const FPMMesh& Src, const FMeshOptions& Opt)
{
	const FPMMeshReport Report = PMGeo::Validate(Src);
	if (!Report.IsValid()) { ++GErrors; UE_LOG(LogPMGenerate, Error, TEXT("Error: mesh %s is invalid: %s"), Name, *Report.ToString()); return; }
	FMeshDescription Desc;
	FStaticMeshAttributes A(Desc);
	A.Register();
	A.GetVertexInstanceUVs().SetNumChannels(Opt.UV1 ? 2 : 1);
	Desc.ReserveNewVertices(Src.NumVertices());
	Desc.ReserveNewTriangles(Src.NumTriangles());
	for (const FVector3f& P : Src.Positions) { A.GetVertexPositions()[Desc.CreateVertex()] = P; }
	const FPolygonGroupID Group = Desc.CreatePolygonGroup();
	A.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Main");
	auto N = A.GetVertexInstanceNormals(); auto T = A.GetVertexInstanceTangents(); auto S = A.GetVertexInstanceBinormalSigns();
	auto Col = A.GetVertexInstanceColors(); auto Uv = A.GetVertexInstanceUVs();
	for (int32 I = 0; I < Src.Indices.Num(); I += 3)
	{
		FVertexInstanceID Corner[3];
		for (int32 K = 0; K < 3; ++K)
		{
			const uint32 V = Src.Indices[I + K];
			const FVertexInstanceID Id = Corner[K] = Desc.CreateVertexInstance(FVertexID(V));
			N[Id] = Src.Normals[V]; T[Id] = Src.Tangents[V]; S[Id] = 1.f;
			// The mesh build stores RGB as sRGB but materials read the raw bytes: undo the curve so rig data survives.
			const FLinearColor Rig = FLinearColor(Src.Colors[V].ToFColor(false));
			Col[Id] = FVector4f(Rig.R, Rig.G, Rig.B, Src.Colors[V].A);
			Uv.Set(Id, 0, Src.UVs[V]);
			if (Opt.UV1) { Uv.Set(Id, 1, (*Opt.UV1)[V]); }
		}
		Desc.CreateTriangle(Group, Corner);
	}
	UStaticMesh* Mesh = NewAsset<UStaticMesh>(TEXT("Meshes"), Name);
	Mesh->GetStaticMaterials().Reset();
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Generated/Materials/%s.%s"), Opt.Material, Opt.Material));
	if (!Mat) { ++GErrors; UE_LOG(LogPMGenerate, Error, TEXT("Error: missing material %s"), Opt.Material); }
	Mesh->GetStaticMaterials().Add(FStaticMaterial(Mat, TEXT("Main")));
	Mesh->SetNumSourceModels(1);
	FMeshBuildSettings& B = Mesh->GetSourceModel(0).BuildSettings;
	B.bRecomputeNormals = false; B.bRecomputeTangents = false; B.bGenerateLightmapUVs = false;
	B.bRemoveDegenerates = !Opt.bKeepSlivers; B.bUseFullPrecisionUVs = true; B.bUseHighPrecisionTangentBasis = true;
	B.DistanceFieldResolutionScale = Opt.BoundsPad > 0.f ? 0.f : 1.f;
	FMeshNaniteSettings Nanite = Mesh->GetNaniteSettings();
	Nanite.bEnabled = Opt.bNanite;
	if (Opt.bLeaves) { Nanite.ShapePreservation = ENaniteShapePreservation::PreserveArea; }
	Mesh->SetNaniteSettings(Nanite);
	Mesh->CreateMeshDescription(0, MoveTemp(Desc));
	Mesh->CommitMeshDescription(0);
	Mesh->SetPositiveBoundsExtension(FVector(Opt.BoundsPad));
	Mesh->SetNegativeBoundsExtension(FVector(Opt.BoundsPad));
	Mesh->Build(true);
	Mesh->CalculateExtendedBounds();
	UE_LOG(LogPMGenerate, Display, TEXT("PMGenerate: %s has %d triangles"), Name, Src.NumTriangles());
	Save(Mesh);
}

/** One small quad per point; the shader recentres it, turns it to the camera and scales it. */
void AddQuad(FPMMesh& M, TArray<FVector2f>& Ids, const FVector3f& P, const FVector3f& Normal, const FLinearColor& Rig, const FVector2f& Id)
{
	static const FVector2f Corner[] = { {0,0}, {1,0}, {1,1}, {0,1} };
	const int32 Base = M.NumVertices();
	FVector3f T, B;
	Normal.FindBestAxisVectors(T, B);
	for (const FVector2f& C : Corner)
	{
		M.AddVertex(P + FVector3f(0, C.X - 0.5f, C.Y - 0.5f) * 0.4f, C, Rig);
		M.Normals.Add(Normal); M.Tangents.Add(T); Ids.Add(Id);
	}
	M.AddQuad(Base, Base + 1, Base + 2, Base + 3);
}

FPMMesh Sphere(int32 N, bool bInward)
{
	FPMMesh M = PMGeo::Parametric(N, N * 2, [](float U, float V) { const float A = U * PI, B = FMath::Fmod(V, 1.f) * 2.f * PI; return FVector3f(FMath::Sin(A) * FMath::Cos(B), FMath::Sin(A) * FMath::Sin(B), FMath::Cos(A)) * 100.f; });
	if ((M.SignedVolume() < 0) != bInward) { M.FlipWinding(); M.ComputeNormals(); M.ComputeTangents(); }
	return M;
}

void MakeLandMeshes()
{
	MakeMesh(TEXT("SM_Land"), FPMLand::Ground(1024), { TEXT("M_Land"), 0.f, false, nullptr, true });
	MakeMesh(TEXT("SM_Sea"), FPMLand::Sea(), { TEXT("M_Sea"), 1.f });
	MakeMesh(TEXT("SM_Broadleaf"), FPMLand::Tree(FPMLand::Broadleaf), { TEXT("M_Tree"), 0.f, false, nullptr, true, true });
	MakeMesh(TEXT("SM_Conifer"), FPMLand::Tree(FPMLand::Conifer), { TEXT("M_Tree"), 0.f, false, nullptr, true, true });
}

void MakeCityMeshes()
{
	for (int32 K = 0; K < FPMCity::Kinds; ++K) { MakeMesh(*FString::Printf(TEXT("SM_Tower%d"), K), FPMCity::Building(K), { TEXT("M_Facade"), 0.f, false, nullptr, true }); }
	MakeMesh(TEXT("SM_Hero"), FPMCity::Hero(), { TEXT("M_Facade"), 0.f, false, nullptr, true });
	MakeMesh(TEXT("SM_Car"), FPMCity::Car(), { TEXT("M_Car"), 170000.f });
	MakeMesh(TEXT("SM_Lamp"), FPMCity::Lamp(), { TEXT("M_Lamp"), 0.f, false, nullptr, true });
	{ FPMMesh Unit; FPMCity::Box(Unit, FVector3f(0), FVector3f(100), FLinearColor::Black); MakeMesh(TEXT("SM_Sign"), Unit, { TEXT("M_Sign"), 0.f }); }
	{ FPMMesh B; FPMCity::Box(B, FVector3f(0, 0, 0), FVector3f(10700, 6700, 30), FLinearColor::Black); MakeMesh(TEXT("SM_Block"), B, { TEXT("M_Pavement"), 0.f }); }
	MakeMesh(TEXT("SM_Street"), PMGeo::Terrain(64, 400000.f, [](float, float) { return 0.f; }), { TEXT("M_Street"), 0.f });
	MakeMesh(TEXT("SM_CitySky"), Sphere(24, true), { TEXT("M_CitySky"), 1.f });
	{
		FPMMesh Q; TArray<FVector2f> Ids; FRandomStream R(3131);
		for (int32 I = 0; I < 24000; ++I) { AddQuad(Q, Ids, FVector3f(R.FRandRange(-800, 800), R.FRandRange(-800, 800), R.FRandRange(-800, 800)), FVector3f::UpVector, FLinearColor::White, FVector2f::ZeroVector); }
		MakeMesh(TEXT("SM_Rain"), Q, { TEXT("M_Rain"), 200000.f, true });
	}
}

// ---- Collapse ----
template <typename T> void Finish(T* Tex, TextureCompressionSettings Format, bool bMips)
{
	Tex->CompressionSettings = Format; Tex->SRGB = false; Tex->MipGenSettings = bMips ? TMGS_SimpleAverage : TMGS_NoMipmaps; Tex->NeverStream = true; Tex->Filter = bMips ? TF_Default : TF_Nearest;
	Tex->PostEditChange(); Save(Tex);
}
/** Tiling billows (r) and finer detail (g) for the dust: inverted distances to scattered points, summed over octaves. */
void MakeDustNoise()
{
	constexpr int32 N = 96; TArray<uint8> Px; Px.SetNumZeroed(N * N * N * 4);
	auto Cell = [](FVector3f P, int32 Period, uint32 Seed)
	{
		P *= float(Period); const FIntVector I(FMath::FloorToInt(P.X), FMath::FloorToInt(P.Y), FMath::FloorToInt(P.Z)); float Best = 4.f;
		for (int32 K = 0; K < 27; ++K)
		{
			const FIntVector C(I.X + K % 3 - 1, I.Y + K / 3 % 3 - 1, I.Z + K / 9 - 1);
			auto Wrap = [Period](int32 V) { return (V % Period + Period) % Period; };
			FRandomStream R(HashCombine(Seed, uint32(Wrap(C.X) + Wrap(C.Y) * 131 + Wrap(C.Z) * 17161))); R.FRand();
			const float X = R.FRand(), Y = R.FRand(), Z = R.FRand();
			Best = FMath::Min(Best, (FVector3f(C.X + X, C.Y + Y, C.Z + Z) - P).SizeSquared());
		}
		return 1.f - FMath::Min(FMath::Sqrt(Best), 1.f);
	};
	ParallelFor(N, [&](int32 Z) { for (int32 Y = 0; Y < N; ++Y) { for (int32 X = 0; X < N; ++X)
	{
		const FVector3f P = (FVector3f(X, Y, Z) + 0.5f) / N;
		const float A = 0.62f * Cell(P, 4, 11) + 0.26f * Cell(P, 9, 12) + 0.12f * Cell(P, 19, 13), B = 0.5f * Cell(P, 8, 21) + 0.3f * Cell(P, 17, 22) + 0.2f * Cell(P, 32, 23);
		uint8* D = &Px[(X + (Y + Z * N) * N) * 4]; D[2] = uint8(FMath::Clamp(A * 1.35f, 0.f, 1.f) * 255.f); D[1] = uint8(FMath::Clamp(B * 1.35f, 0.f, 1.f) * 255.f); D[0] = 0; D[3] = 255;
	} } });
	auto* V = NewAsset<UVolumeTexture>(TEXT("Textures"), TEXT("T_DustNoise"));
	V->Source.Init(N, N, N, 1, TSF_BGRA8, Px.GetData());
	Finish(V, TC_VectorDisplacementmap, true);
}

void MakeCollapseMotion(TConstArrayView<FPMCollapse::FFracture> Kinds)
{
	FPMBake Bake; PMBakeCollapse(Kinds, Bake);
	if (Bake.Bodies > 8192 || Bake.Fallen) { ++GErrors; UE_LOG(LogPMGenerate, Error, TEXT("Error: collapse has %d bodies, %d below the ground"), Bake.Bodies, Bake.Fallen); }
	auto* P = NewAsset<UTexture2D>(TEXT("Textures"), TEXT("T_BodyPosition"));
	P->Source.Init(Bake.Bodies, FPMCollapse::Frames, 1, 1, TSF_RGBA32F, reinterpret_cast<const uint8*>(Bake.Position.GetData())); Finish(P, TC_HDR_F32, false);
	auto* Q = NewAsset<UTexture2D>(TEXT("Textures"), TEXT("T_BodyRotation"));
	Q->Source.Init(Bake.Bodies, FPMCollapse::Frames, 1, 1, TSF_RGBA16F, reinterpret_cast<const uint8*>(Bake.Rotation.GetData())); Finish(Q, TC_HDR, false);
	auto* Info = NewAsset<UPMBakeInfo>(TEXT("Meshes"), TEXT("DA_Collapse"));
	Info->Lots = Bake.Lots; Info->First = Bake.First; Info->Signs = Bake.Signs; Info->Bodies = Bake.Bodies; Save(Info);
}

void MakeCollapseMaterials()
{
	UMaterialParameterCollection* C = MakeCollection();
	const TCHAR* Lib = TEXT("/Project/Collapse.ush");
	auto Data = [](FMat& X, int32 I) { auto* D = X.E<UMaterialExpressionPerInstanceCustomData>(); D->DataIndex = I; return static_cast<UMaterialExpression*>(D); };
	// Moves a vertex with its rigid body. Home is the body's centre in the first row, or a fixed point for cars.
	auto Ride = [&](FMat& X, UMaterialExpression* Column, bool bCar)
	{
		auto *P = X.Texture(TEXT("T_BodyPosition")), *Q = X.Texture(TEXT("T_BodyRotation"));
		X.Out(X.Code(CMOT_Float3, bCar ? TEXT("float3 C; float4 R; PMBody(P, Q, I, S, C, R); return PMTurn(R, W - float3(0, 0, 60)) + C - W;")
			: TEXT("float3 C, H = P.Load(int3(int(I + 0.5), 0, 0)).xyz; float4 R; PMBody(P, Q, I, S, C, R); return PMTurn(R, W - H) + C - W;"),
			{ {TEXT("P"), P}, {TEXT("Q"), Q}, {TEXT("I"), Column}, {TEXT("S"), X.Animated(TEXT("Dissolve"), TEXT("PrevDissolve"))}, {TEXT("W"), X.StillWorld()} }), MP_WorldPositionOffset);
		X.M->bTangentSpaceNormal = false;
		auto* Turn = X.Code(CMOT_Float4, TEXT("float3 C; float4 R; PMBody(P, Q, I, S, C, R); return R;"), { {TEXT("P"), P}, {TEXT("Q"), Q}, {TEXT("I"), Column}, {TEXT("S"), X.Param(TEXT("Dissolve"))} });
		X.Out(X.Code(CMOT_Float3, TEXT("return PMTurn(R, normalize(N));"), { {TEXT("R"), Turn}, {TEXT("N"), X.E<UMaterialExpressionVertexNormalWS>()} }), MP_Normal);
		return Turn;
	};
	{
		FMat X(TEXT("M_Broken"), C); X.Library = Lib;
		X.M->bUsedWithInstancedStaticMeshes = true;
		auto* Piece = X.E<UMaterialExpressionTextureCoordinate>(); Piece->CoordinateIndex = 1;
		auto *Id = Data(X, 0), *Column = X.Code(CMOT_Float1, TEXT("return A.x + B;"), { {TEXT("A"), Piece}, {TEXT("B"), Data(X, 1)} }), *Turn = Ride(X, Column, false);
		auto *VC = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionVertexColor>()), *W = X.StillWorld(), *T = X.Param(TEXT("Time")), *N = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionVertexNormalWS>());
		auto* S = X.Code(CMOT_Float4, TEXT("if (VC.b > 0.5 && VC.r < 0.5) { return 0.0; } float3 V = Now - Cam; float D = length(V); V = PMTurn(float4(-R.xyz, R.w), V / D); return PMFacade(UV, normalize(N), V, VC, Id, D, PMPower(W, T), T);"),
			{ {TEXT("W"), W}, {TEXT("Now"), X.World()}, {TEXT("Cam"), X.E<UMaterialExpressionCameraPositionWS>()}, {TEXT("UV"), X.UV()}, {TEXT("N"), N}, {TEXT("VC"), VC, 0}, {TEXT("Id"), Id}, {TEXT("T"), T}, {TEXT("R"), Turn} });
		X.Out(X.Code(CMOT_Float3, TEXT("return S.rgb;"), { {TEXT("S"), S} }), MP_EmissiveColor);
		X.Out(X.Code(CMOT_Float3, TEXT(
			"if (VC.b > 0.5 && VC.r < 0.5) { return PMWound(W); }\n"
			"float G = PMFbm(W * 0.012, 3); float3 Wall = lerp(float3(0.045, 0.047, 0.052), float3(0.16, 0.14, 0.12), frac(Id * 9.7)) * (0.5 + G);\n"
			"float Coat = smoothstep(0.0, 5.0, T - 30.0 - PMHit(W.xy)) * (0.35 + 0.6 * G); return lerp(lerp(Wall, float3(0.012, 0.015, 0.020), S.a), float3(0.24, 0.22, 0.20), Coat);"),
			{ {TEXT("S"), S}, {TEXT("W"), W}, {TEXT("Id"), Id}, {TEXT("VC"), VC, 0}, {TEXT("T"), T} }), MP_BaseColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return VC.b > 0.5 && VC.r < 0.5 ? 0.9 : lerp(lerp(0.42, 0.09, S.a), 0.8, smoothstep(0.0, 5.0, T - 30.0 - PMHit(W.xy)));"), { {TEXT("S"), S}, {TEXT("VC"), VC, 0}, {TEXT("W"), W}, {TEXT("T"), T} }), MP_Roughness);
		X.Finish();
	}
	{
		FMat X(TEXT("M_CarFall"), C); X.Library = Lib;
		X.M->bUsedWithInstancedStaticMeshes = true;
		auto* Column = Data(X, 0); Ride(X, Column, true);
		auto *VC = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionVertexColor>()), *Id = Data(X, 3);
		X.Out(X.Code(CMOT_Float3, TEXT("if (P.b > 0.5) { return 0.012; } if (P.r > 0.25) { return 0.008; } float H = frac(Id * 7.0); return H < 0.35 ? 0.35 : H < 0.7 ? 0.015 : lerp(0.03, PMNeon(Id * 11.0) * 0.45, 0.8);"), { {TEXT("P"), VC, 0}, {TEXT("Id"), Id} }), MP_BaseColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return P.b > 0.5 ? 0.7 : P.r > 0.25 ? 0.05 : 0.16;"), { {TEXT("P"), VC, 0} }), MP_Roughness);
		X.Out(X.Code(CMOT_Float1, TEXT("return P.b > 0.5 || P.r > 0.25 ? 0.0 : 0.35;"), { {TEXT("P"), VC, 0} }), MP_Metallic);
		// Headlamps outlive the shock for a while: they sweep through the dust as the cars tumble.
		X.Out(X.Code(CMOT_Float3, TEXT("float Late = T - 30.0 - PMHit(W.xy); return P.r > 0.75 ? (P.g > 0.5 ? float3(1.0, 0.94, 0.82) * 30.0 : float3(1.0, 0.03, 0.015) * 9.0) * smoothstep(5.0 + 4.0 * Id, 3.0, Late) : 0.0;"), { {TEXT("P"), VC, 0}, {TEXT("W"), X.World()}, {TEXT("T"), X.Param(TEXT("Time"))}, {TEXT("Id"), Id} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		FMat X(TEXT("M_SignFall"), C); X.Library = Lib;
		X.M->bUsedWithInstancedStaticMeshes = true;
		Ride(X, Data(X, 3), false);
		auto *L = X.Rest(), *VC = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionVertexColor>());
		X.Out(X.Code(CMOT_Float3, TEXT("return 0.02 + 0.0 * P;"), { {TEXT("P"), VC, 0} }), MP_BaseColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return 0.25 + 0.0 * P.r;"), { {TEXT("P"), VC, 0} }), MP_Roughness);
		X.Out(X.Code(CMOT_Float3, TEXT("if (abs(L.x) < 49.0) { return 0.0; } float2 P = float2(L.x > 0.0 ? 0.5 + L.y * 0.01 : 0.5 - L.y * 0.01, 0.5 + L.z * 0.01); return PMSign(P, float2(Sx, Sy), Id, T) * 2.2 * PMSpark(W, T, Id);"),
			{ {TEXT("L"), L}, {TEXT("Id"), Data(X, 0)}, {TEXT("Sx"), Data(X, 1)}, {TEXT("Sy"), Data(X, 2)}, {TEXT("T"), X.Param(TEXT("Time"))}, {TEXT("W"), X.StillWorld()} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		FMat X(TEXT("M_Dust"), C); X.Library = Lib;
		X.M->BlendMode = BLEND_AlphaComposite; X.M->SetShadingModel(MSM_Unlit); X.M->bDisableDepthTest = true;
		auto* Steps = X.E<UMaterialExpressionScalarParameter>(); Steps->ParameterName = TEXT("Steps"); Steps->DefaultValue = 30; Steps->bUseCustomPrimitiveData = true; Steps->PrimitiveDataIndex = 0;
		auto* A = X.Code(CMOT_Float4, TEXT("float3 Ray = normalize(W - Cam); return PMCollapseAir(Noise, NoiseSampler, Cam, Ray, Depth / max(dot(Ray, ResolvedView.ViewForward), 0.05), S, InterleavedGradientNoise(Parameters.SvPosition.xy, View.StateFrameIndexMod8), int(N));"),
			{ {TEXT("W"), X.World()}, {TEXT("Cam"), X.E<UMaterialExpressionCameraPositionWS>()}, {TEXT("Noise"), X.Texture(TEXT("T_DustNoise"))}, {TEXT("Depth"), X.E<UMaterialExpressionSceneDepth>()}, {TEXT("S"), X.Param(TEXT("Dissolve"))}, {TEXT("N"), Steps} });
		X.Out(X.Code(CMOT_Float3, TEXT("return A.rgb;"), { {TEXT("A"), A} }), MP_EmissiveColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return A.a;"), { {TEXT("A"), A} }), MP_Opacity);
		X.Finish();
	}
	{
		// Splinters: thrown from the front walls when the shock passes, a pure ballistic curve each.
		FMat X(TEXT("M_Shards"), C); X.Library = Lib;
		X.M->bTangentSpaceNormal = false;
		auto* Id = X.E<UMaterialExpressionTextureCoordinate>(); Id->CoordinateIndex = 1;
		X.Out(X.Code(CMOT_Float3, TEXT(
			"float3 H = PMHash31(Id.x * 917.0 + 3.1), K = PMHash31(Id.x * 533.0 + 9.7); float Side = K.z < 0.5 ? -1.0 : 1.0;\n"
			"float3 From = float3(lerp(-14000.0, 52000.0, H.x), Side * 1720.0, 60.0 + 9500.0 * H.y * H.y); float A = S - PMHit(From.xy) - 0.6 * K.x;\n"
			"if (A <= 0.0) { return -P; }\n"
			"float3 V = float3(-200.0 - 2600.0 * K.y, -Side * (150.0 + 1900.0 * H.z * H.z), 900.0 * K.x - 100.0); float Land = (V.z + sqrt(V.z * V.z + 1960.0 * From.z)) / 980.0, F = min(A, Land);\n"
			"float Rise = max(0.0, S - 18.4 - 2.0 * K.x); float3 Q = From + V * F * float3(1.0 / (1.0 + 0.25 * F), 1.0 / (1.0 + 0.25 * F), 1.0) - float3(0, 0, 490.0 * F * F); Q.z = max(Q.z, 6.0) + step(0.45, K.y) * 60.0 * Rise * Rise * (0.5 + H.z);\n"
			"float4 R = float4(normalize(H - 0.5) * sin(F * (3.0 + 9.0 * K.z) + 0.3 * Rise), cos(F * (3.0 + 9.0 * K.z) + 0.3 * Rise));\n"
			"return Q + PMTurn(R, P * float3(1.0, 1.0, 0.45)) * (5.0 + 34.0 * pow(H.x * 7.0 - floor(H.x * 7.0), 5.0)) - P;"),
			{ {TEXT("P"), X.Rest()}, {TEXT("Id"), Id}, {TEXT("S"), X.Animated(TEXT("Dissolve"), TEXT("PrevDissolve"))} }), MP_WorldPositionOffset);
		X.Out(X.Code(CMOT_Float3, TEXT("return normalize(cross(ddy(W), ddx(W)));"), { {TEXT("W"), X.World()} }), MP_Normal);
		X.Out(X.Code(CMOT_Float3, TEXT("return Id.y < 0.3 ? 0.03 : lerp(0.07, 0.22, frac(Id.y * 7.0));"), { {TEXT("Id"), Id} }), MP_BaseColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return Id.y < 0.3 ? 0.08 : 0.8;"), { {TEXT("Id"), Id} }), MP_Roughness);
		X.Finish();
	}
	{
		FMat X(TEXT("M_Embers"), C); X.Library = Lib;
		X.M->BlendMode = BLEND_Additive; X.M->SetShadingModel(MSM_Unlit); X.M->TwoSided = true;
		auto *Rest = X.Rest(), *Uv = X.UV(), *K = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionCameraPositionWS>());
		X.Out(X.Code(CMOT_Float3, TEXT(
			"float3 R = P - float3(0, UV.x - 0.5, UV.y - 0.5) * 0.4, H = PMHash31(dot(R, float3(0.713, 0.317, 0.531))); const float Box = 14000.0;\n"
			"float Up = max(0.0, S - 18.0); float3 Flow = float3(-240.0 * S, 160.0 * sin(S * 0.4 + H.x * 6.0), 90.0 * S + 170.0 * Up * Up * (0.3 + H.y) + 130.0 * sin(S * 0.7 + H.z * 6.0));\n"
			"float3 Q = Cam + (frac((R * Box / 1600.0 + Flow - Cam) / Box) - 0.5) * Box, V = Q - Cam; float D = length(V); float3 A = normalize(cross(V, float3(0, 0, 1))), B = normalize(cross(A, V));\n"
			"return Q + (A * (UV.x - 0.5) + B * (UV.y - 0.5)) * max(5.0 + 13.0 * H.x * H.x, D * 0.0022) - P;"), { {TEXT("P"), Rest}, {TEXT("UV"), Uv}, {TEXT("Cam"), K}, {TEXT("S"), X.Animated(TEXT("Dissolve"), TEXT("PrevDissolve"))} }), MP_WorldPositionOffset);
		X.Out(X.Code(CMOT_Float3, TEXT("float D = length(W - Cam), R = length(UV - 0.5) * 2.0, On = 0.45 * smoothstep(5.0, 9.0, S) + smoothstep(17.0, 24.0, S); return float3(1.0, 0.42, 0.12) * 5.0 * exp(-R * R * 5.0) * smoothstep(1.0, 0.8, R) * smoothstep(100.0, 600.0, D) * smoothstep(6900.0, 4200.0, D) * On;"), { {TEXT("UV"), Uv}, {TEXT("W"), X.World()}, {TEXT("Cam"), K}, {TEXT("S"), X.Param(TEXT("Dissolve"))} }), MP_EmissiveColor);
		X.Finish();
	}
}

void MakeCollapse(bool bMotion)
{
	TArray<FPMCollapse::FFracture> Kinds; Kinds.SetNum(FPMCity::Kinds);
	ParallelFor(FPMCity::Kinds, [&](int32 K) { Kinds[K] = FPMCollapse::Fracture(K); });
	if (bMotion) { MakeDustNoise(); MakeCollapseMotion(Kinds); }
	MakeCollapseMaterials();
	if (!bMotion) { return; }
	for (int32 K = 0; K < FPMCity::Kinds; ++K)
	{
		if (!FPMCity::Lots().ContainsByPredicate([K](const FPMCity::FLot& L) { return L.Kind == K && FPMCollapse::IsFractured(L); })) { continue; }
		MakeMesh(*FString::Printf(TEXT("SM_Broken%d"), K), Kinds[K].Mesh, { TEXT("M_Broken"), 20000.f, true, &Kinds[K].Ids });
	}
	MakeMesh(TEXT("SM_Dust"), Sphere(24, true), { TEXT("M_Dust"), 1.f });
	{
		FPMMesh Q; TArray<FVector2f> Ids; FRandomStream R(6161);
		static const FVector3f Corner[] = { { 1, 1, 1 }, { 1, -1, -1 }, { -1, 1, -1 }, { -1, -1, 1 } }; static const int32 Face[4][3] = { { 0, 1, 2 }, { 0, 3, 1 }, { 0, 2, 3 }, { 1, 3, 2 } };
		for (int32 I = 0; I < 14000; ++I)
		{
			const FVector2f Id((I + 0.5f) / 14000.f, R.FRand()); FVector3f P[4]; const FVector3f Stretch(R.FRandRange(0.3f, 1.f), R.FRandRange(0.5f, 1.f), R.FRandRange(0.15f, 0.8f));
			for (int32 K = 0; K < 4; ++K) { P[K] = Corner[K] * Stretch * R.FRandRange(0.7f, 1.2f); }
			for (const auto& F : Face)
			{
				const int32 Base = Q.NumVertices(); FVector3f N = FVector3f::CrossProduct(P[F[2]] - P[F[0]], P[F[1]] - P[F[0]]).GetSafeNormal(); const bool bFlip = N.Dot(P[F[0]]) < 0; if (bFlip) { N = -N; }
				FVector3f T, B; N.FindBestAxisVectors(T, B);
				for (int32 K = 0; K < 3; ++K) { Q.AddVertex(P[F[K]]); Q.Normals.Add(N); Q.Tangents.Add(T); Ids.Add(Id); }
				if (bFlip) { Q.AddTriangle(Base, Base + 2, Base + 1); } else { Q.AddTriangle(Base, Base + 1, Base + 2); }
			}
		}
		MakeMesh(TEXT("SM_Shards"), Q, { TEXT("M_Shards"), 200000.f, true, &Ids });
	}
	{
		FPMMesh Q; TArray<FVector2f> Ids; FRandomStream R(7171);
		for (int32 I = 0; I < 9000; ++I) { AddQuad(Q, Ids, FVector3f(R.FRandRange(-800, 800), R.FRandRange(-800, 800), R.FRandRange(-800, 800)), FVector3f::UpVector, FLinearColor::White, FVector2f::ZeroVector); }
		MakeMesh(TEXT("SM_Embers"), Q, { TEXT("M_Embers"), 200000.f, true });
	}
}

void MakeBeyondMaterials()
{
	UMaterialParameterCollection* C = MakeCollection();
	const TCHAR* Lib = TEXT("/Project/Beyond.ush");
	auto Cam = [](FMat& X) { return static_cast<UMaterialExpression*>(X.E<UMaterialExpressionCameraPositionWS>()); };
	auto Data = [](FMat& X) { UMaterialExpression* K[3]; for (int32 I = 0; I < 3; ++I) { auto* D = X.E<UMaterialExpressionPerInstanceCustomData>(); D->DataIndex = I; K[I] = D; } return X.Code(CMOT_Float3, TEXT("return float3(A, B, C);"), { {TEXT("A"), K[0]}, {TEXT("B"), K[1]}, {TEXT("C"), K[2]} }); };
	{
		FMat X(TEXT("M_BeyondSky"), C); X.Library = Lib; X.M->SetShadingModel(MSM_Unlit);
		X.Out(X.Code(CMOT_Float3, TEXT("return PMOuterSky(Cam, normalize(W - Cam), T);"), { {TEXT("W"), X.World()}, {TEXT("Cam"), Cam(X)}, {TEXT("T"), X.Param(TEXT("Time"))} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		FMat X(TEXT("M_InnerSpace"), C); X.Library = Lib;
		X.M->BlendMode = BLEND_AlphaComposite; X.M->SetShadingModel(MSM_Unlit); X.M->bDisableDepthTest = true;
		auto* Steps = X.E<UMaterialExpressionScalarParameter>(); Steps->ParameterName = TEXT("Steps"); Steps->DefaultValue = 68; Steps->bUseCustomPrimitiveData = true; Steps->PrimitiveDataIndex = 0;
		auto* A = X.Code(CMOT_Float4, TEXT("float3 Ray = normalize(W - Cam); return PMInnerSpace(Cam, Ray, Depth / max(dot(Ray, ResolvedView.ViewForward), 0.05), T, InterleavedGradientNoise(Parameters.SvPosition.xy, View.StateFrameIndexMod8), int(N));"),
			{ {TEXT("W"), X.World()}, {TEXT("Cam"), Cam(X)}, {TEXT("Depth"), X.E<UMaterialExpressionSceneDepth>()}, {TEXT("T"), X.Param(TEXT("Time"))}, {TEXT("N"), Steps} });
		X.Out(X.Code(CMOT_Float3, TEXT("return A.rgb;"), { {TEXT("A"), A} }), MP_EmissiveColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return A.a;"), { {TEXT("A"), A} }), MP_Opacity);
		X.Finish();
	}
	// Mirror light is added by formula: with no traced reflections the plates would otherwise look like paper.
	const TCHAR* Sheen = TEXT("float3 V = normalize(W - Cam), M = normalize(N); float F = 0.05 + 0.95 * pow(1.0 - saturate(-dot(V, M)), 5.0); return G + PMMirror(reflect(V, M), W.x, T) * (F + 0.16) * (1.0 - R) * 1.2;");
	{
		FMat X(TEXT("M_Hull"), C); X.Library = Lib; X.M->bUsedWithNanite = true;
		auto *L = X.Rest(), *Uv = X.UV(), *VC = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionVertexColor>()), *T = X.Param(TEXT("Time"));
		auto* S = X.Code(CMOT_Float4, TEXT("return PMPlating(L, UV, float4(VC, A));"), { {TEXT("L"), L}, {TEXT("UV"), Uv}, {TEXT("VC"), VC, 0}, {TEXT("A"), VC, 4} });
		auto* G = X.Code(CMOT_Float3, TEXT("return PMHullGlow(L, UV, float4(VC, A), T);"), { {TEXT("L"), L}, {TEXT("UV"), Uv}, {TEXT("VC"), VC, 0}, {TEXT("A"), VC, 4}, {TEXT("T"), T} });
		X.Out(X.Code(CMOT_Float3, TEXT("return S.rgb;"), { {TEXT("S"), S} }), MP_BaseColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return S.a;"), { {TEXT("S"), S} }), MP_Roughness);
		X.Out(X.Code(CMOT_Float1, TEXT("return 0.35 + 0.0 * S.a;"), { {TEXT("S"), S} }), MP_Metallic);
		X.Out(X.Code(CMOT_Float3, Sheen, { {TEXT("W"), X.World()}, {TEXT("Cam"), Cam(X)}, {TEXT("N"), X.E<UMaterialExpressionVertexNormalWS>()}, {TEXT("G"), G}, {TEXT("R"), X.Code(CMOT_Float1, TEXT("return S.a;"), { {TEXT("S"), S} })}, {TEXT("T"), T} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		FMat X(TEXT("M_Asteroid"), C); X.Library = Lib; X.M->bUsedWithNanite = true; X.M->bUsedWithInstancedStaticMeshes = true; X.M->bTangentSpaceNormal = false;
		auto *L = X.Rest(), *W = X.World(), *N = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionVertexNormalWS>());
		X.Out(X.Code(CMOT_Float3, TEXT("float A = PMFbm(L * 0.05, 5), B = PMFbm(L * 0.31 + 3.0, 4); return lerp(float3(0.045, 0.042, 0.045), float3(0.20, 0.165, 0.135), saturate(A * 1.5 - 0.3)) * (0.45 + 1.1 * B);"), { {TEXT("L"), L} }), MP_BaseColor);
		X.Out(X.Code(CMOT_Float3, TEXT("return PMBump(W * 0.0045, PMBump(W * 0.0011, normalize(N), 0.9), 0.8);"), { {TEXT("W"), W}, {TEXT("N"), N} }), MP_Normal);
		X.Out(X.Code(CMOT_Float1, TEXT("return 0.88 + 0.0 * L.x;"), { {TEXT("L"), L} }), MP_Roughness);
		X.Finish();
	}
	{
		FMat X(TEXT("M_Fighter"), C); X.Library = Lib; X.M->bUsedWithInstancedStaticMeshes = true; X.M->bTangentSpaceNormal = false;
		auto *Id = Data(X), *L = X.Rest(), *VC = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionVertexColor>()), *T = X.Param(TEXT("Time"));
		X.Out(X.Code(CMOT_Float3, TEXT("float3 C, F, S, U; PMFrame(Id, T, C, F, S, U); return C + F * P.x + S * P.y + U * P.z - P;"), { {TEXT("Id"), Id}, {TEXT("P"), L}, {TEXT("T"), X.Animated(TEXT("Time"), TEXT("PrevTime"))} }), MP_WorldPositionOffset);
		auto* N = X.ToVertex(X.Code(CMOT_Float3, TEXT("float3 C, F, S, U; PMFrame(Id, T, C, F, S, U); return F * N.x + S * N.y + U * N.z;"), { {TEXT("Id"), Id}, {TEXT("N"), X.E<UMaterialExpressionVertexNormalWS>()}, {TEXT("T"), T} }));
		X.Out(X.Code(CMOT_Float3, TEXT("return normalize(N);"), { {TEXT("N"), N} }), MP_Normal);
		X.Out(X.Code(CMOT_Float3, TEXT("return VC.r > 0.9 ? PMSquad(Id.x) * 0.6 : lerp(0.07, 0.48, VC.r);"), { {TEXT("VC"), VC, 0}, {TEXT("Id"), Id} }), MP_BaseColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return 0.34 + 0.0 * VC.r;"), { {TEXT("VC"), VC, 0} }), MP_Roughness);
		X.Out(X.Code(CMOT_Float3, Sheen, { {TEXT("W"), X.World()}, {TEXT("Cam"), Cam(X)}, {TEXT("N"), N}, {TEXT("G"), X.Code(CMOT_Float3, TEXT("return VC.b > 0.5 ? (PMSquad(Id.x) + 0.25) * 26.0 : 0.0;"), { {TEXT("VC"), VC, 0}, {TEXT("Id"), Id} })}, {TEXT("R"), X.Code(CMOT_Float1, TEXT("return 0.4 + 0.0 * VC.r;"), { {TEXT("VC"), VC, 0} })}, {TEXT("T"), T} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		FMat X(TEXT("M_Trail"), C); X.Library = Lib;
		X.M->BlendMode = BLEND_Additive; X.M->SetShadingModel(MSM_Unlit); X.M->TwoSided = true; X.M->bUsedWithInstancedStaticMeshes = true;
		auto *Id = Data(X), *L = X.Rest(), *Uv = X.UV();
		X.Out(X.Code(CMOT_Float3, TEXT("float A = T - UV.x * (0.55 + 0.6 * frac(Id.z * 7.0)) - 0.027; float3 C = PMSwarm(Id, A), F = normalize(PMSwarm(Id, A + 0.03) - PMSwarm(Id, A - 0.03)), V = Cam - C; float D = length(V); return C + normalize(cross(F, V)) * (UV.y - 0.5) * max(62.0 * (1.0 - 0.6 * UV.x), D * 0.0026) - P;"),
			{ {TEXT("Id"), Id}, {TEXT("P"), L}, {TEXT("UV"), Uv}, {TEXT("Cam"), Cam(X)}, {TEXT("T"), X.Animated(TEXT("Time"), TEXT("PrevTime"))} }), MP_WorldPositionOffset);
		X.Out(X.Code(CMOT_Float3, TEXT("float Y = (UV.y - 0.5) * 2.0, Dist = length(W - Cam), Core = exp(-Y * Y * 9.0) * saturate(1.0 - Y * Y), Old = 1.0 - UV.x; float Thin = min(1.0, 62.0 / (Dist * 0.0026)); return (PMSquad(Id.x) * (0.35 + 0.65 * Old) + 0.7 * pow(Old, 14.0)) * Core * Old * Old * 5.0 * Thin * smoothstep(300.0, 1800.0, Dist) * (W.x > 0.0 ? exp(-Dist / 52000.0) : 1.0);"),
			{ {TEXT("Id"), Id}, {TEXT("UV"), Uv}, {TEXT("W"), X.World()}, {TEXT("Cam"), Cam(X)} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		FMat X(TEXT("M_Plume"), C); X.Library = Lib;
		X.M->BlendMode = BLEND_Additive; X.M->SetShadingModel(MSM_Unlit);
		auto *L = X.Rest(), *Id = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionTextureCoordinate>()); CastChecked<UMaterialExpressionTextureCoordinate>(Id)->CoordinateIndex = 1;
		X.Out(X.Code(CMOT_Float3, TEXT("float U = saturate((-15000.0 - 0.45 * Id.x - L.x) / (Id.x * 13.0)), F = pow(saturate(dot(normalize(N), normalize(Cam - W))), 2.2); float Flow = PMFbm(float3(L.x * 0.0022 + T * 9.0, L.yz * 0.006), 3), Knot = 0.75 + 0.5 * pow(0.5 + 0.5 * cos(U * 34.0), 4.0) * exp(-U * 4.0); return lerp(float3(0.75, 0.92, 1.0), float3(0.10, 0.32, 1.0), saturate(U * 2.6)) * F * pow(1.0 - U, 2.4) * (0.45 + 1.1 * Flow) * Knot * 5.0;"),
			{ {TEXT("L"), L}, {TEXT("Id"), Id}, {TEXT("N"), X.E<UMaterialExpressionVertexNormalWS>()}, {TEXT("Cam"), Cam(X)}, {TEXT("W"), X.World()}, {TEXT("T"), X.Param(TEXT("Time"))} }), MP_EmissiveColor);
		X.Finish();
	}
}
void MakeReturnMaterials()
{
	UMaterialParameterCollection* C = MakeCollection();
	const TCHAR* Lib = TEXT("/Project/Return.ush");
	auto Cam = [](FMat& X) { return static_cast<UMaterialExpression*>(X.E<UMaterialExpressionCameraPositionWS>()); };
	auto Second = [](FMat& X) { auto* U = X.E<UMaterialExpressionTextureCoordinate>(); U->CoordinateIndex = 1; return static_cast<UMaterialExpression*>(U); };
	{
		FMat X(TEXT("M_LastSky"), C); X.Library = Lib; X.M->SetShadingModel(MSM_Unlit);
		X.Out(X.Code(CMOT_Float3, TEXT("return PMLastSky(normalize(W - Cam), T);"), { {TEXT("W"), X.World()}, {TEXT("Cam"), Cam(X)}, {TEXT("T"), X.Param(TEXT("Time"))} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		FMat X(TEXT("M_Relic"), C); X.Library = Lib; X.M->SetShadingModel(MSM_Unlit); X.M->BlendMode = BLEND_Masked; X.M->bUsedWithNanite = true; X.M->TwoSided = true;
		static const TCHAR* Names[] = { TEXT("Kind"), TEXT("Size"), TEXT("OffX"), TEXT("OffY"), TEXT("OffZ") }; UMaterialExpression* P[5];
		for (int32 I = 0; I < 5; ++I) { auto* S = X.E<UMaterialExpressionScalarParameter>(); S->ParameterName = Names[I]; S->DefaultValue = I == 1 ? 1.f : 0.f; S->bUseCustomPrimitiveData = true; S->PrimitiveDataIndex = I; P[I] = S; }
		auto *Rest = X.Rest(), *VC = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionVertexColor>()), *Uv = X.UV(), *Id = Second(X);
		auto* L = X.Code(CMOT_Float3, TEXT("float3 L = P * S + float3(X, Y, Z); return abs(K - 3.0) < 0.5 ? L + PMPieces(round(Id.x), L.z) : L;"), { {TEXT("P"), Rest}, {TEXT("S"), P[1]}, {TEXT("X"), P[2]}, {TEXT("Y"), P[3]}, {TEXT("Z"), P[4]}, {TEXT("K"), P[0]}, {TEXT("Id"), Id} });
		X.Out(X.LocalToWorld(X.Code(CMOT_Float3, TEXT("return abs(K - 1.0) < 0.5 ? PMWhaleDeform(P, float4(VC.r, UV.x, VC.b, A), T, 1400.0) - P : (L - float3(X, Y, Z)) / S - P;"),
			{ {TEXT("L"), L}, {TEXT("P"), Rest}, {TEXT("S"), P[1]}, {TEXT("X"), P[2]}, {TEXT("Y"), P[3]}, {TEXT("Z"), P[4]}, {TEXT("K"), P[0]}, {TEXT("VC"), VC, 0}, {TEXT("A"), VC, 4}, {TEXT("UV"), Uv}, {TEXT("T"), X.Animated(TEXT("Time"), TEXT("PrevTime"))} })), MP_WorldPositionOffset);
		auto* R = X.Code(CMOT_Float4, TEXT("float M; float3 E = PMRelic(L, W, Cam, N, UV, float4(VC, A), K, T, M); return float4(E, M);"),
			{ {TEXT("L"), L}, {TEXT("W"), X.World()}, {TEXT("Cam"), Cam(X)}, {TEXT("N"), X.E<UMaterialExpressionVertexNormalWS>()}, {TEXT("UV"), Uv}, {TEXT("VC"), VC, 0}, {TEXT("A"), VC, 4}, {TEXT("K"), P[0]}, {TEXT("T"), X.Param(TEXT("Time"))} });
		X.Out(X.Code(CMOT_Float3, TEXT("return R.rgb;"), { {TEXT("R"), R} }), MP_EmissiveColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return R.a;"), { {TEXT("R"), R} }), MP_OpacityMask);
		X.Finish();
	}
	{
		// Colour: rig of the whale in r, g, a; kind of the shape in b. UV1: two random numbers.
		FMat X(TEXT("M_Sparks"), C); X.Library = Lib; X.M->BlendMode = BLEND_Additive; X.M->SetShadingModel(MSM_Unlit); X.M->TwoSided = true;
		auto *Rest = X.Rest(), *VC = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionVertexColor>()), *Uv = X.UV(), *Id = Second(X), *K = Cam(X);
		X.Out(X.Code(CMOT_Float3, TEXT(
			"float3 R = P - float3(0, UV.x - 0.5, UV.y - 0.5) * 0.4, H = PMHash31(Id.x * 91.7 + Id.y * 313.1); float Kind = round(VC.b * 8.0), K, K0; float4 Rig = float4(VC.r, VC.g, 0, A);\n"
			"float3 Q = PMSpark(R, Kind, Rig, H, T, K), Q0 = PMSpark(R, Kind, Rig, H, T - 0.03, K0), F = normalize(Cam - Q); float D = length(Cam - Q);\n"
			"float Size = max((K > 0.0 ? 9.0 : 4.5) * (0.6 + 0.9 * H.z), D * 0.0009) * (1.0 - 0.7 * K);\n"
			"float3 V = (Q - Q0) * (K > 0.0 ? 1.0 : 0.0); V -= F * dot(V, F); float Len = length(V); float3 S = Len > 1.0 ? V / Len : normalize(cross(F, float3(0.01, 0.02, 1))), U = cross(F, S);\n"
			"return Q + S * (UV.x - 0.5) * (2.0 * Size + min(Len, 420.0)) + U * (UV.y - 0.5) * 2.0 * Size - P;"),
			{ {TEXT("P"), Rest}, {TEXT("VC"), VC, 0}, {TEXT("A"), VC, 4}, {TEXT("UV"), Uv}, {TEXT("Id"), Id}, {TEXT("Cam"), K}, {TEXT("T"), X.Animated(TEXT("Time"), TEXT("PrevTime"))} }), MP_WorldPositionOffset);
		auto* Tone = X.ToVertex(X.Code(CMOT_Float3, TEXT(
			"float3 R = P - float3(0, UV.x - 0.5, UV.y - 0.5) * 0.4, H = PMHash31(Id.x * 91.7 + Id.y * 313.1); float Kind = round(VC.b * 8.0), K, K0;\n"
			"float3 Q = PMSpark(R, Kind, float4(VC.r, VC.g, 0, A), H, T, K), Q0 = PMSpark(R, Kind, float4(VC.r, VC.g, 0, A), H, T - 0.03, K0); float D = length(Cam - Q), S = 4.5 * (0.6 + 0.9 * H.z);\n"
			"float Dim = min(1.0, pow(S * 2.0 / (D * 0.0009), 2.0)) * 2.0 * S / (2.0 * S + min(length(Q - Q0), 420.0) * 0.12), Star = Kind > 5.5 ? 1.0 : 0.0;\n"
			"float3 C = lerp(PMTint(Kind, H.y), float3(1.0, 0.72, 0.42), smoothstep(0.35, 1.0, K));\n"
			"return C * Dim * lerp(lerp(0.18 + 0.5 * pow(0.5 + 0.5 * sin(R.x * 0.012 + T * 3.0 + Kind), 6.0), 0.62, smoothstep(0.0, 0.06, K)), 0.9 + 2.0 * pow(H.z, 8.0), Star) * (1.0 - 0.45 * K) * (1.0 - smoothstep(0.96, 1.0, K));"),
			{ {TEXT("P"), Rest}, {TEXT("VC"), VC, 0}, {TEXT("A"), VC, 4}, {TEXT("UV"), Uv}, {TEXT("Id"), Id}, {TEXT("Cam"), K}, {TEXT("T"), X.Param(TEXT("Time"))} }));
		X.Out(X.Code(CMOT_Float3, TEXT("float2 Q = (UV - 0.5) * 2.0; float R = dot(Q, Q); return Tone * exp(-R * 4.0) * saturate(1.0 - R);"), { {TEXT("UV"), Uv}, {TEXT("Tone"), Tone} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		FMat X(TEXT("M_OneLight"), C); X.Library = Lib; X.M->BlendMode = BLEND_Additive; X.M->SetShadingModel(MSM_Unlit); X.M->TwoSided = true;
		auto *Uv = X.UV(), *K = Cam(X);
		X.Out(X.Code(CMOT_Float3, TEXT("float3 F = normalize(Cam), U = normalize(cross(F, float3(0, 0, 1))), V = cross(U, F); return (U * (UV.x - 0.5) + V * (UV.y - 0.5)) * 3.6 * length(Cam) - P;"), { {TEXT("P"), X.Rest()}, {TEXT("UV"), Uv}, {TEXT("Cam"), K} }), MP_WorldPositionOffset);
		X.Out(X.Code(CMOT_Float3, TEXT("return PMOneLight(Cam, normalize(W - Cam), (UV - 0.5) * 2.0, T);"), { {TEXT("W"), X.World()}, {TEXT("Cam"), K}, {TEXT("UV"), Uv}, {TEXT("T"), X.Param(TEXT("Time"))} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		FMat X(TEXT("M_Disc"), C); X.Library = Lib; X.M->BlendMode = BLEND_Additive; X.M->SetShadingModel(MSM_Unlit); X.M->TwoSided = true;
		X.Out(X.Code(CMOT_Float3, TEXT("return PMDisc(W, Cam, T);"), { {TEXT("W"), X.World()}, {TEXT("Cam"), Cam(X)}, {TEXT("T"), X.Param(TEXT("Time"))} }), MP_EmissiveColor);
		X.Finish();
	}
}
/** Custom primitive data of Generation mode: 0 progress, 1 kind, 2 span. */
void MakeForgeMaterials()
{
	UMaterialParameterCollection* C = MakeCollection();
	const TCHAR* Lib = TEXT("/Project/Forge.ush");
	auto Data = [](FMat& X, int32 I) { static const TCHAR* Names[] = { TEXT("Q"), TEXT("Kind"), TEXT("Span") }; auto* S = X.E<UMaterialExpressionScalarParameter>(); S->ParameterName = Names[I]; S->DefaultValue = I == 2 ? 1400.f : 0.f; S->bUseCustomPrimitiveData = true; S->PrimitiveDataIndex = I; return static_cast<UMaterialExpression*>(S); };
	auto Cam = [](FMat& X) { return static_cast<UMaterialExpression*>(X.E<UMaterialExpressionCameraPositionWS>()); };
	auto LocalCam = [](FMat& X) { auto* K = X.E<UMaterialExpressionTransformPosition>(); K->TransformSourceType = TRANSFORMPOSSOURCE_World; K->TransformType = TRANSFORMPOSSOURCE_Local; K->Input.Connect(0, X.E<UMaterialExpressionCameraPositionWS>()); return static_cast<UMaterialExpression*>(K); };
	auto Second = [](FMat& X) { auto* U = X.E<UMaterialExpressionTextureCoordinate>(); U->CoordinateIndex = 1; return static_cast<UMaterialExpression*>(U); };
	{
		FMat X(TEXT("M_ForgeSky"), C); X.Library = Lib; X.M->SetShadingModel(MSM_Unlit);
		X.Out(X.Code(CMOT_Float3, TEXT("return PMForgeBack(normalize(W - Cam), T);"), { {TEXT("W"), X.World()}, {TEXT("Cam"), Cam(X)}, {TEXT("T"), X.Param(TEXT("Time"))} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		FMat X(TEXT("M_ForgeFloor"), C); X.Library = Lib;
		auto* F = X.Code(CMOT_Float4, TEXT("return PMForgeFloor(W, Cam, Q, T);"), { {TEXT("W"), X.World()}, {TEXT("Cam"), Cam(X)}, {TEXT("Q"), Data(X, 0)}, {TEXT("T"), X.Param(TEXT("Time"))} });
		X.Out(X.Code(CMOT_Float3, TEXT("return F.rgb;"), { {TEXT("F"), F} }), MP_EmissiveColor);
		X.Out(X.Code(CMOT_Float3, TEXT("return float3(0.0055, 0.0075, 0.011) * F.a;"), { {TEXT("F"), F} }), MP_BaseColor);
		X.Out(X.Code(CMOT_Float1, TEXT("return 0.55 + 0.0 * F.a;"), { {TEXT("F"), F} }), MP_Roughness);
		X.Out(X.Code(CMOT_Float1, TEXT("return 0.12 * F.a;"), { {TEXT("F"), F} }), MP_Specular);
		X.Finish();
	}
	for (int32 Whale = 0; Whale < 2; ++Whale)
	{
		// The surface closes behind one front, and the real material of the chapter follows behind a second.
		const FVector3f Eye = FPMWhale(FPMWhaleParams()).BodyPoint(0.222f, PI + 0.32f);
		const FString EyeAt = FString::Printf(TEXT("float3(%f, %f, %f)"), Eye.X, FMath::Abs(Eye.Y), Eye.Z);
		FMat X(Whale ? TEXT("M_ForgeWhale") : TEXT("M_Forge"), C); X.Library = Lib; X.M->BlendMode = BLEND_Masked; X.M->bTangentSpaceNormal = false; X.M->bUsedWithNanite = !Whale;
		auto *Rest = X.Rest(), *VC = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionVertexColor>()), *Uv = X.UV(), *T = X.Param(TEXT("Time")), *Q = Data(X, 0), *Kind = Data(X, 1), *Span = Data(X, 2);
		UMaterialExpression* N = X.E<UMaterialExpressionVertexNormalWS>();
		UMaterialExpression* P = Rest;
		if (Whale)
		{
			X.Out(X.LocalToWorld(X.Code(CMOT_Float3, TEXT("return PMWhaleDeform(P, float4(RGB.r, UV.x, RGB.b, A), T, 1400.0) - P;"), { {TEXT("UV"), Uv}, {TEXT("P"), Rest}, {TEXT("RGB"), VC, 0}, {TEXT("A"), VC, 4}, {TEXT("T"), X.Animated(TEXT("Time"), TEXT("PrevTime"))} })), MP_WorldPositionOffset);
			N = X.ToVertex(X.LocalToWorld(X.Code(CMOT_Float3, TEXT("return PMWhaleNormal(P, float4(RGB.r, UV.x, RGB.b, A), normalize(N), normalize(Tg), T, 1400.0);"), { {TEXT("UV"), Uv}, {TEXT("P"), Rest}, {TEXT("RGB"), VC, 0}, {TEXT("A"), VC, 4}, {TEXT("N"), X.WorldToLocal(N)}, {TEXT("Tg"), X.WorldToLocal(X.E<UMaterialExpressionVertexTangentWS>())}, {TEXT("T"), T} })));
			P = X.ToVertex(Rest);
		}
		auto* Along = X.Code(CMOT_Float1, TEXT("return PMAlong(P, Kind, Span) + (PMFbm(P / Span * 40.0, 3) - 0.5) * 0.05;"), { {TEXT("P"), P}, {TEXT("Kind"), Kind}, {TEXT("Span"), Span} });
		auto* M = X.Code(CMOT_Float1, TEXT("return smoothstep(0.0, 0.05, PMFront(Q, 3.0) - S);"), { {TEXT("Q"), Q}, {TEXT("S"), Along} });
		auto* Lit = Whale ? X.Code(CMOT_Float4, TEXT("return 0.0 * Q;"), { {TEXT("Q"), Q} })
			: X.Code(CMOT_Float4, TEXT("if (Kind > 1.5) { return 0.0; } float3 V = P - Cam; float D = length(V); float On = saturate((Q - 4.0) * 5.0 - P.z / Span * 1.2 + 0.2); return PMFacade(UV, normalize(N), V / D, VC, 0.37, D, On, T);"), { {TEXT("Kind"), Kind}, {TEXT("P"), P}, {TEXT("Cam"), LocalCam(X)}, {TEXT("Q"), Q}, {TEXT("Span"), Span}, {TEXT("UV"), Uv}, {TEXT("N"), N}, {TEXT("VC"), VC, 0}, {TEXT("T"), T} });
		auto* Skin = Whale ? X.Code(CMOT_Float4, *(TEXT("return PMWhaleSkin(P, float4(RGB, A), UV, ") + EyeAt + TEXT(");")), { {TEXT("P"), P}, {TEXT("RGB"), VC, 0}, {TEXT("A"), VC, 4}, {TEXT("UV"), Uv} })
			: X.Code(CMOT_Float4, TEXT("if (Kind > 1.5) { return PMPlating(P, UV, float4(VC, A)); } float G = PMFbm(P * 0.012, 3); float Pane = L.a; return float4(lerp(float3(0.13, 0.12, 0.11) * (0.5 + G), float3(0.012, 0.015, 0.020), Pane), lerp(0.42, 0.09, Pane));"), { {TEXT("Kind"), Kind}, {TEXT("P"), P}, {TEXT("UV"), Uv}, {TEXT("VC"), VC, 0}, {TEXT("A"), VC, 4}, {TEXT("L"), Lit} });
		X.Out(X.Code(CMOT_Float3, TEXT("return lerp(float3(0.30, 0.31, 0.33), S.rgb, M);"), { {TEXT("S"), Skin}, {TEXT("M"), M} }), MP_BaseColor);
		auto* Rough = X.Code(CMOT_Float1, TEXT("return lerp(0.62, S.a, M);"), { {TEXT("S"), Skin}, {TEXT("M"), M} });
		X.Out(Rough, MP_Roughness);
		X.Out(X.Code(CMOT_Float1, TEXT("return Kind > 1.5 ? 0.35 * M : 0.0;"), { {TEXT("Kind"), Kind}, {TEXT("M"), M} }), MP_Metallic);
		UMaterialExpression* Bent = Whale ? X.Code(CMOT_Float3, *(TEXT("return normalize(lerp(normalize(N), PMWhaleDetailNormal(P, normalize(N), UV, ") + EyeAt + TEXT(", length(W - Cam)), M));")), { {TEXT("P"), P}, {TEXT("N"), N}, {TEXT("UV"), Uv}, {TEXT("W"), X.World()}, {TEXT("Cam"), Cam(X)}, {TEXT("M"), M} })
			: X.Code(CMOT_Float3, TEXT("return normalize(N);"), { {TEXT("N"), N} });
		X.Out(Bent, MP_Normal);
		auto* Left = X.Code(CMOT_Float1, TEXT("return PMLeft(P, PMAlong(P, Kind, Span), Span, Q);"), { {TEXT("P"), P}, {TEXT("Kind"), Kind}, {TEXT("Span"), Span}, {TEXT("Q"), Q} });
		X.Out(X.Code(CMOT_Float1, TEXT("return PMFront(Q, 2.0) > S && (Q < 4.7 || L > 0.0) ? 1.0 : 0.0;"), { {TEXT("Q"), Q}, {TEXT("S"), Along}, {TEXT("L"), Left} }), MP_OpacityMask);
		auto* Glow = Whale ? X.Code(CMOT_Float3, TEXT("return 0.0 * Q;"), { {TEXT("Q"), Q} })
			: X.Code(CMOT_Float3, TEXT("return Kind > 1.5 ? PMHullGlow(P, UV, float4(VC, A), T) * smoothstep(3.9, 4.15, Q) : L.rgb;"), { {TEXT("Kind"), Kind}, {TEXT("P"), P}, {TEXT("UV"), Uv}, {TEXT("VC"), VC, 0}, {TEXT("A"), VC, 4}, {TEXT("T"), T}, {TEXT("Q"), Q}, {TEXT("L"), Lit} });
		X.Out(X.Code(CMOT_Float3, TEXT(
			"float3 V = normalize(W - Cam); float F = 0.04 + 0.96 * pow(1.0 - saturate(-dot(V, N)), 5.0);\n"
			"float3 E = G + PMStudio(reflect(V, N)) * (F + (Kind > 1.5 ? 0.16 * M : 0.0)) * (1.0 - R) * lerp(0.5, Kind < 0.5 ? 0.55 : 1.3, M) + B * float3(0.030, 0.042, 0.062) * (0.8 + 0.5 * N.z);\n"
			"E += float3(0.35, 0.75, 1.0) * 5.0 * exp(-max(PMFront(Q, 2.0) - S, 0.0) * 90.0) * step(Q, 3.02) + float3(1.0, 0.55, 0.18) * 4.0 * exp(-abs(PMFront(Q, 3.0) - S) * 80.0) * step(3.0, Q);\n"
			"return E + (Q > 4.7 ? float3(0.35, 0.80, 1.0) * 6.0 * exp(-max(L, 0.0) * 30.0) * PMGone(Q) : 0.0);"),
			{ {TEXT("W"), X.World()}, {TEXT("Cam"), Cam(X)}, {TEXT("N"), Bent}, {TEXT("Kind"), Kind}, {TEXT("M"), M}, {TEXT("R"), Rough}, {TEXT("G"), Glow}, {TEXT("Q"), Q}, {TEXT("S"), Along}, {TEXT("L"), Left}, {TEXT("B"), X.Code(CMOT_Float3, TEXT("return lerp(float3(0.9, 0.92, 1.0), S.rgb * 3.0, M);"), { {TEXT("S"), Skin}, {TEXT("M"), M} })} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		// One quad per line. The normal is the direction of the line; UV.x is the side, UV1 the place on the shape and along the curve.
		// Drawn at full resolution after temporal upscaling: without motion vectors thin moving lines would turn grainy.
		FMat X(TEXT("M_ForgeLine"), C); X.Library = Lib; X.M->TranslucencyPass = MTP_AfterMotionBlur; X.M->BlendMode = BLEND_Additive; X.M->SetShadingModel(MSM_Unlit); X.M->TwoSided = true;
		auto *Rest = X.Rest(), *VC = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionVertexColor>()), *Uv = X.UV();
		X.Out(X.LocalToWorld(X.Code(CMOT_Float3, TEXT(
			"float3 D = normalize(N), S = normalize(cross(D, abs(D.z) < 0.9 ? float3(0, 0, 1) : float3(1, 0, 0))); float3 R = P - S * (UV.x - 0.5) * 0.4, X = R;\n"
			"if (Kind < 0.5) { float4 Rig = float4(VC.r, VC.g, 0, A); X = PMWhaleDeform(R, Rig, T, 1400.0); D = normalize(PMWhaleDeform(R + D * 2.0, Rig, T, 1400.0) - X); }\n"
			"float3 F = Cam - X; float L = length(F); F /= L; float3 U = cross(D, F); U /= max(length(U), 1e-3);\n"
			"return X + F * L * 0.003 + U * (UV.x - 0.5) * 2.0 * L * (VC.b > 0.5 ? 0.00135 : 0.00085) - P;"),
			{ {TEXT("P"), Rest}, {TEXT("N"), X.WorldToLocal(X.E<UMaterialExpressionVertexNormalWS>())}, {TEXT("Kind"), Data(X, 1)}, {TEXT("VC"), VC, 0}, {TEXT("A"), VC, 4}, {TEXT("UV"), Uv}, {TEXT("Cam"), LocalCam(X)}, {TEXT("T"), X.Animated(TEXT("Time"), TEXT("PrevTime"))} })), MP_WorldPositionOffset);
		X.Out(X.Code(CMOT_Float3, TEXT("return PMForgeLine(VC.b, Id.x, Id.y, Q, (UV.x - 0.5) * 2.0, T);"), { {TEXT("VC"), VC, 0}, {TEXT("Id"), Second(X)}, {TEXT("Q"), Data(X, 0)}, {TEXT("UV"), Uv}, {TEXT("T"), X.Param(TEXT("Time"))} }), MP_EmissiveColor);
		X.Finish();
	}
	{
		FMat X(TEXT("M_ForgePoint"), C); X.Library = Lib; X.M->TranslucencyPass = MTP_AfterMotionBlur; X.M->BlendMode = BLEND_Additive; X.M->SetShadingModel(MSM_Unlit); X.M->TwoSided = true;
		auto *Rest = X.Rest(), *VC = static_cast<UMaterialExpression*>(X.E<UMaterialExpressionVertexColor>()), *Uv = X.UV(), *Id = Second(X), *Q = Data(X, 0), *Kind = Data(X, 1), *Span = Data(X, 2);
		X.Out(X.LocalToWorld(X.Code(CMOT_Float3, TEXT(
			"float3 R = P - float3(0, UV.x - 0.5, UV.y - 0.5) * 0.4, X = Kind < 0.5 ? PMWhaleDeform(R, float4(VC.r, VC.g, 0, A), T, 1400.0) : R, H = PMHash31(Id.x * 91.7 + Id.y * 13.3) * 2.0 - 1.0;\n"
			"float K = Span / 1400.0, Free = saturate(-PMLeft(R, PMAlong(R, Kind, Span), Span, Q) * 1.3) * step(4.7, Q);\n"
			"X += (normalize(N) * 60.0 + H * 110.0 + float3(0, 0, 130.0)) * Free * Free * K * (Kind > 2.5 ? 2.0 : 1.0);\n"
			"float3 F = normalize(Cam - X), U = normalize(cross(F, float3(0.01, 0.02, 1))), V = cross(U, F); float S = length(Cam - X) * lerp(0.0007, 0.0014, saturate(Free * 4.0)) * (0.6 + 0.8 * Id.x);\n"
			"return X + F * length(Cam - X) * 0.002 + (U * (UV.x - 0.5) + V * (UV.y - 0.5)) * 2.0 * S - P;"),
			{ {TEXT("P"), Rest}, {TEXT("N"), X.WorldToLocal(X.E<UMaterialExpressionVertexNormalWS>())}, {TEXT("Kind"), Kind}, {TEXT("Span"), Span}, {TEXT("Q"), Q}, {TEXT("VC"), VC, 0}, {TEXT("A"), VC, 4}, {TEXT("UV"), Uv}, {TEXT("Id"), Id}, {TEXT("Cam"), LocalCam(X)}, {TEXT("T"), X.Animated(TEXT("Time"), TEXT("PrevTime"))} })), MP_WorldPositionOffset);
		X.Out(X.Code(CMOT_Float3, TEXT(
			"float R = length(UV - 0.5) * 2.0, G = exp(-R * R * 4.0) * saturate(1.0 - R), S = PMAlong(P, Kind, Span), Free = saturate(-PMLeft(P, S, Span, Q) * 1.3) * step(4.7, Q);\n"
			"float Wave = pow(0.5 + 0.5 * sin(S * 14.0 - T * 1.8 + Id.x), 8.0) * smoothstep(4.05, 4.3, Q);\n"
			"return lerp(float3(0.10, 0.60, 1.0), float3(1.0, 0.70, 0.35), step(0.8, Id.y)) * G * (0.55 * Wave + 1.9 * saturate(Free * 6.0) * (1.0 - Free) * (1.0 - smoothstep(4.93, 5.0, Q)));"),
			{ {TEXT("UV"), Uv}, {TEXT("P"), X.ToVertex(Rest)}, {TEXT("Kind"), Kind}, {TEXT("Span"), Span}, {TEXT("Q"), Q}, {TEXT("Id"), Id}, {TEXT("T"), X.Param(TEXT("Time"))} }), MP_EmissiveColor);
		X.Finish();
	}
}
void MakeForgeMeshes()
{
	FPMMesh Floor; for (const FVector2f& C : { FVector2f(0, 0), FVector2f(1, 0), FVector2f(1, 1), FVector2f(0, 1) }) { Floor.AddVertex(FVector3f((C.X - 0.5f) * 40000.f, (C.Y - 0.5f) * 40000.f, 0), C); Floor.Normals.Add(FVector3f::UpVector); Floor.Tangents.Add(FVector3f::ForwardVector); } Floor.AddQuad(0, 3, 2, 1);
	MakeMesh(TEXT("SM_ForgeFloor"), Floor, { TEXT("M_ForgeFloor"), 1.f });
	struct FSet { FPMMesh Curves, Wire, Points; TArray<FVector2f> CurveIds, WireIds, PointIds; }; TArray<FSet> Sets; Sets.SetNum(FPMGeneration::Kinds);
	ParallelFor(FPMGeneration::Kinds, [&Sets](int32 K)
	{
		FSet& S = Sets[K]; const FPMMesh M = FPMGeneration::Source(K);
		auto Draw = [](FPMMesh& Q, TArray<FVector2f>& Ids, const TArray<FPMGeneration::FLine>& Lines, float Curve)
		{
			for (const auto& L : Lines)
			{
				const FVector3f D = (L.B - L.A).GetSafeNormal(), Side = FVector3f::CrossProduct(D, FMath::Abs(D.Z) < 0.9f ? FVector3f(0, 0, 1) : FVector3f(1, 0, 0)).GetSafeNormal() * 0.2f; const int32 Base = Q.NumVertices();
				for (const FVector2f& C : { FVector2f(0, 0), FVector2f(1, 0), FVector2f(1, 1), FVector2f(0, 1) }) { Q.AddVertex((C.Y > 0.5f ? L.B : L.A) + Side * (C.X > 0.5f ? 1.f : -1.f), C, FLinearColor(L.Rig.R, L.Rig.G, Curve, L.Rig.A)); Q.Normals.Add(D); Q.Tangents.Add(Side.GetSafeNormal()); Ids.Add(FVector2f(L.Along, L.Phase)); }
				Q.AddQuad(Base, Base + 1, Base + 2, Base + 3);
			}
		};
		Draw(S.Curves, S.CurveIds, FPMGeneration::Sections(M, K), 1.f); Draw(S.Wire, S.WireIds, FPMGeneration::Edges(M, K, 45000), 0.f);
		FRandomStream R(9100 + K);
		for (const FPMSurfaceSample& P : PMGeo::SampleSurface(M, 60000, 9200 + K)) { AddQuad(S.Points, S.PointIds, P.Position, P.Normal, FLinearColor(P.Color.R, P.Color.G, 0, P.Color.A), FVector2f(R.FRand(), R.FRand())); }
	});
	for (int32 K = 0; K < FPMGeneration::Kinds; ++K)
	{
		const float Pad = K == 0 ? 500.f : 6000.f; FSet& S = Sets[K];
		MakeMesh(*FString::Printf(TEXT("SM_GenCurves%d"), K), S.Curves, { TEXT("M_ForgeLine"), Pad, true, &S.CurveIds });
		MakeMesh(*FString::Printf(TEXT("SM_GenWire%d"), K), S.Wire, { TEXT("M_ForgeLine"), Pad, true, &S.WireIds });
		MakeMesh(*FString::Printf(TEXT("SM_GenPoints%d"), K), S.Points, { TEXT("M_ForgePoint"), Pad, true, &S.PointIds });
	}
}
void MakeReturnMeshes()
{
	auto Sheet = [](float Half) { FPMMesh M; for (const FVector2f& C : { FVector2f(0, 0), FVector2f(1, 0), FVector2f(1, 1), FVector2f(0, 1) }) { M.AddVertex(FVector3f((C.X - 0.5f) * 2.f * Half, (C.Y - 0.5f) * 2.f * Half, 0), C); M.Normals.Add(FVector3f::UpVector); M.Tangents.Add(FVector3f::ForwardVector); } M.AddQuad(0, 3, 2, 1); return M; };
	MakeMesh(TEXT("SM_OneLight"), Sheet(50.f), { TEXT("M_OneLight"), 40000.f });
	MakeMesh(TEXT("SM_Disc"), Sheet(11000.f), { TEXT("M_Disc"), 1.f });
	// The very shapes of the earlier chapters, sampled as points.
	const auto Parts = FPMReturn::Parts(); TArray<FPMMesh> Shape; Shape.SetNum(Parts.Num());
	ParallelFor(Parts.Num(), [&](int32 I)
	{
		const FString Name = Parts[I].Mesh; FPMMesh& M = Shape[I]; const int32 Number = FCString::Atoi(*Name.Mid(8));
		if (Name == TEXT("SM_Planet")) { M = Sphere(96, false); }
		else if (Name == TEXT("SM_WhaleLite")) { M = FPMWhale(FPMWhaleParams()).BuildAll(); }
		else if (Name == TEXT("SM_Ship")) { M = FPMBeyond::Ship(); }
		else if (Name == TEXT("SM_Gate")) { M = FPMBeyond::Gate(false); }
		else if (Name == TEXT("SM_GateInner")) { M = FPMBeyond::Gate(true); }
		else if (Name.StartsWith(TEXT("SM_Tower"))) { M = FPMCity::Building(Number); }
		else { FPMCollapse::FFracture F = FPMCollapse::Fracture(FCString::Atoi(*Name.Mid(9))); M = MoveTemp(F.Mesh); M.UVs = MoveTemp(F.Ids); }
		for (FVector3f& P : M.Positions) { P = P * Parts[I].Size + Parts[I].Offset; }
	});
	for (int32 Layer = 0; Layer < 2; ++Layer)
	{
		constexpr int32 Each = 14000; FPMMesh Q; TArray<FVector2f> Ids; FRandomStream R(20270 + Layer);
		for (int32 Kind = 0; Kind < 6; ++Kind)
		{
			double Sum = 0; for (int32 I = 0; I < Parts.Num(); ++I) { if (Parts[I].Kind == Kind) { Sum += Shape[I].SurfaceArea(); } }
			for (int32 I = 0; I < Parts.Num(); ++I)
			{
				if (Parts[I].Kind != Kind) { continue; }
				for (const FPMSurfaceSample& S : PMGeo::SampleSurface(Shape[I], FMath::RoundToInt32(Each * Shape[I].SurfaceArea() / Sum), 7300 + Layer * 100 + I))
				{
					const FVector3f P = S.Position + (Kind == 3 ? FPMReturn::Pieces(FMath::RoundToFloat(S.UV.X), S.Position.Z) : FVector3f::ZeroVector);
					AddQuad(Q, Ids, P, S.Normal, Kind == 1 ? FLinearColor(S.Color.R, S.Color.G, Kind / 8.f, S.Color.A) : FLinearColor(0, 0, Kind / 8.f, 1), FVector2f(R.FRand(), R.FRand()));
				}
			}
		}
		while (Ids.Num() < 120000 * 4) { AddQuad(Q, Ids, FVector3f(R.FRandRange(-900, 900), R.FRandRange(-900, 900), R.FRandRange(-900, 900)), FVector3f::UpVector, FLinearColor(0, 0, 6.f / 8.f, 1), FVector2f(R.FRand(), R.FRand())); }
		MakeMesh(*FString::Printf(TEXT("SM_Sparks%d"), Layer), Q, { TEXT("M_Sparks"), 14000.f, true, &Ids });
	}
}
void MakeBeyondMeshes()
{
	MakeMesh(TEXT("SM_BeyondSky"), Sphere(24, true), { TEXT("M_BeyondSky"), 1.f });
	MakeMesh(TEXT("SM_InnerSpace"), Sphere(24, true), { TEXT("M_InnerSpace"), 1.f });
	MakeMesh(TEXT("SM_Ship"), FPMBeyond::Ship(), { TEXT("M_Hull"), 0.f, false, nullptr, true });
	MakeMesh(TEXT("SM_Gate"), FPMBeyond::Gate(false), { TEXT("M_Hull"), 0.f, false, nullptr, true });
	MakeMesh(TEXT("SM_GateInner"), FPMBeyond::Gate(true), { TEXT("M_Hull"), 0.f, false, nullptr, true });
	TArray<FVector2f> Ids; const FPMMesh Fire = FPMBeyond::Plumes(Ids); MakeMesh(TEXT("SM_Plumes"), Fire, { TEXT("M_Plume"), 1.f, false, &Ids });
	MakeMesh(TEXT("SM_Fighter"), FPMBeyond::Fighter(), { TEXT("M_Fighter"), 400000.f });
	MakeMesh(TEXT("SM_Trail"), FPMBeyond::Trail(), { TEXT("M_Trail"), 400000.f, true });
}

void MakeCosmosMeshes()
{
	MakeMesh(TEXT("SM_Space"), Sphere(24, true), { TEXT("M_Space"), 1.f });
	MakeMesh(TEXT("SM_Nebula"), Sphere(24, true), { TEXT("M_Nebula"), 1.f });
	MakeMesh(TEXT("SM_Planet"), Sphere(160, false), { TEXT("M_Planet"), 1.f });
	MakeMesh(TEXT("SM_CloudShell"), Sphere(160, false), { TEXT("M_CloudShell"), 1.f });
	MakeMesh(TEXT("SM_AirShell"), Sphere(96, false), { TEXT("M_AirShell"), 1.f });
	{
		FPMMesh Q; TArray<FVector2f> Ids; FRandomStream R(2024);
		for (int32 I = 0; I < 60000; ++I) { AddQuad(Q, Ids, FVector3f(R.FRandRange(-500, 500), R.FRandRange(-500, 500), R.FRandRange(-500, 500)), FVector3f::UpVector, FLinearColor::White, FVector2f(R.FRand(), R.FRand())); }
		MakeMesh(TEXT("SM_Stars"), Q, { TEXT("M_Stars"), 6000.f, true, &Ids });
	}
	MakeLandMeshes();
}

void MakeMeshes()
{
	FPMWhaleParams P;
	const FPMMesh Baseline = FPMWhale(P).BuildAll();
	// Full density is for Ultra. At 1080p most of its triangles are smaller than a pixel, so the other levels use Lite.
	auto Dense = [Base = P](int32 Along, int32 Around) { FPMWhaleParams D = Base; D.LengthSegments *= Along; D.RingSegments *= Around; return FPMWhale(D).BuildAll(); };
	MakeMesh(TEXT("SM_Whale"), Dense(4, 5), { TEXT("M_Whale"), 500.f });
	MakeMesh(TEXT("SM_WhaleLite"), Dense(3, 3), { TEXT("M_Whale"), 500.f });
	{
		FPMMesh Q; TArray<FVector2f> Ids; FRandomStream R(515);
		for (const FPMSurfaceSample& S : PMGeo::SampleSurface(Baseline, 90000, 20260)) { AddQuad(Q, Ids, S.Position, S.Normal, S.Color, FVector2f(R.FRand(), R.FRand())); }
		MakeMesh(TEXT("SM_WhaleParticles"), Q, { TEXT("M_WhaleParticles"), 900.f, true, &Ids });
	}
	{
		FPMMesh Q; TArray<FVector2f> Ids; FRandomStream R(88);
		for (int32 I = 0; I < 9000; ++I) { AddQuad(Q, Ids, FVector3f(R.FRandRange(-800, 800), R.FRandRange(-800, 800), R.FRandRange(-800, 800)), FVector3f::UpVector, FLinearColor::White, FVector2f::ZeroVector); }
		MakeMesh(TEXT("SM_Motes"), Q, { TEXT("M_Motes"), 100000.f, true });
	}
	{
		FPMMesh Q; TArray<FVector2f> Ids; FRandomStream R(303);
		for (int32 I = 0; I < 90; ++I) { AddQuad(Q, Ids, FVector3f(R.FRandRange(-4200, 3400), R.FRandRange(-3600, 2800), 2250.f), FVector3f::UpVector, FLinearColor::White, FVector2f(R.FRand(), R.FRand())); }
		MakeMesh(TEXT("SM_Shafts"), Q, { TEXT("M_Shafts"), 6000.f, true, &Ids });
	}
	MakeMesh(TEXT("SM_Fish"), FPMFish::Mesh(), { TEXT("M_Fish"), 6000.f });
	MakeMesh(TEXT("SM_Seabed"), PMGeo::Terrain(768, 36000.f, &FPMReef::Height), { TEXT("M_Seabed"), 0.f, false, nullptr, true });
	for (int32 I = 0; I < FPMReef::RockShapes; ++I) { MakeMesh(*FString::Printf(TEXT("SM_Rock%d"), I), FPMReef::RockMesh(I), { TEXT("M_Reef"), 0.f, false, nullptr, true }); }
	MakeMesh(TEXT("SM_CoralStag"), FPMReef::CoralMesh(FPMReef::Stag), { TEXT("M_Coral"), 0.f, false, nullptr, true });
	MakeMesh(TEXT("SM_CoralFan"), FPMReef::CoralMesh(FPMReef::Fan), { TEXT("M_Coral"), 0.f, false, nullptr, true });
	MakeMesh(TEXT("SM_Sponge"), FPMReef::CoralMesh(FPMReef::Sponge), { TEXT("M_Coral"), 0.f, false, nullptr, true });
	MakeMesh(TEXT("SM_Kelp"), FPMReef::KelpMesh(), { TEXT("M_Kelp"), 200.f });
	const FVector2f Square[] = { {-400000,-400000}, {400000,-400000}, {400000,400000}, {-400000,400000} };
	MakeMesh(TEXT("SM_Surface"), PMGeo::Extrude(Square, 10.f), { TEXT("M_Surface"), 1.f });
}
}

int32 UPMGenerateCommandlet::Main(const FString& Params)
{
	FString Only;
	FParse::Value(*Params, TEXT("Only="), Only, false);
	GErrors = 0;
	if (Only.IsEmpty() || Only.Contains(TEXT("Materials"))) { MakeMaterials(); MakeCosmosMaterials(); }
	if (Only.IsEmpty() || Only.Contains(TEXT("Meshes"))) { MakeMeshes(); }
	if (Only.Contains(TEXT("Cosmos")) || Only.Contains(TEXT("Sky"))) { MakeCosmosMaterials(); }
	if (Only.Contains(TEXT("Land"))) { MakeLandMeshes(); }
	if (Only.IsEmpty() || Only.Contains(TEXT("Materials")) || Only.Contains(TEXT("City"))) { MakeCityMaterials(); }
	if (Only.IsEmpty() || Only.Contains(TEXT("Meshes")) || Only.Contains(TEXT("City"))) { MakeCityMeshes(); }
	if (Only.IsEmpty() || Only.Contains(TEXT("Collapse"))) { MakeCollapse(true); } else if (Only.Contains(TEXT("Dust"))) { MakeCollapse(false); }
	if (Only.IsEmpty() || Only.Contains(TEXT("Meshes")) || Only.Contains(TEXT("Cosmos"))) { MakeCosmosMeshes(); }
	const bool bFleet = Only.IsEmpty() || Only.Contains(TEXT("Beyond"));
	if (bFleet || Only.Contains(TEXT("Hyper"))) { MakeBeyondMaterials(); }
	if (bFleet) { MakeBeyondMeshes(); }
	const bool bLast = Only.IsEmpty() || Only.Contains(TEXT("Return"));
	if (bLast || Only.Contains(TEXT("Light"))) { MakeReturnMaterials(); }
	if (bLast) { MakeReturnMeshes(); }
	const bool bForge = Only.IsEmpty() || Only.Contains(TEXT("Forge"));
	if (bForge || Only.Contains(TEXT("Anvil"))) { MakeForgeMaterials(); }
	if (bForge) { MakeForgeMeshes(); }
	UE_LOG(LogPMGenerate, Display, TEXT("PMGenerate: finished with %d errors"), GErrors);
	return GErrors ? 1 : 0;
}
