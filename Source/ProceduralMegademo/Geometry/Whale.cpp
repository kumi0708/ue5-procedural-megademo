#include "Geometry/Whale.h"

FPMWhale::FSection FPMWhale::Section(float S)
{
	// Humpback: flat broad rostrum, deep expandable throat, greatest girth just behind the flippers, laterally thin tail stock.
	static const FVector2f Width[]  = { {0,.000f},{.012f,.024f},{.04f,.043f},{.09f,.060f},{.16f,.076f},{.24f,.090f},{.33f,.099f},{.43f,.096f},{.55f,.079f},{.67f,.056f},{.79f,.033f},{.89f,.017f},{.96f,.011f},{.985f,.007f},{1,.0f} };
	static const FVector2f Top[]    = { {0,.000f},{.012f,.010f},{.04f,.018f},{.09f,.028f},{.16f,.044f},{.24f,.063f},{.33f,.078f},{.43f,.082f},{.55f,.073f},{.67f,.056f},{.79f,.037f},{.89f,.024f},{.96f,.013f},{.985f,.008f},{1,.0f} };
	static const FVector2f Bottom[] = { {0,.000f},{.012f,.020f},{.04f,.040f},{.09f,.062f},{.16f,.083f},{.24f,.097f},{.33f,.101f},{.43f,.094f},{.55f,.075f},{.67f,.052f},{.79f,.034f},{.89f,.023f},{.96f,.012f},{.985f,.007f},{1,.0f} };
	static const FVector2f Center[] = { {0,-.012f},{.1f,-.006f},{.3f,0},{.6f,.004f},{.85f,.012f},{1,.014f} };
	const float Girth = 1.f + 0.13f * FMath::Exp(-FMath::Square((S - 0.36f) / 0.24f));
	return { PMGeo::Spline(Width, S) * Girth, PMGeo::Spline(Top, S) * Girth, PMGeo::Spline(Bottom, S) * Girth, PMGeo::Spline(Center, S) };
}

static float Bell(float X, float Center, float Width) { const float D = (X - Center) / Width; return FMath::Exp(-D * D); }

FVector3f FPMWhale::BodyPoint(float S, float Theta) const
{
	const FSection C = Section(S);
	const float Cs = FMath::Cos(Theta), Sn = FMath::Sin(Theta);
	// Superellipse: the rostrum is boxier than the torso.
	const float Pow = FMath::Lerp(0.78f, 1.f, FMath::SmoothStep(0.06f, 0.35f, S));
	float Y = C.HalfWidth * FMath::Sign(Cs) * FMath::Pow(FMath::Abs(Cs), Pow);
	float Z = (Sn > 0 ? C.Top : C.Bottom) * FMath::Sign(Sn) * FMath::Pow(FMath::Abs(Sn), Pow);

	// Mouth: a crease that runs back from the snout, then drops below the eye. The lower jaw bows outward past it.
	const float MouthEnd = 0.235f;
	const float MouthTheta = -0.10f - 0.55f * FMath::Square(FMath::Clamp((S - 0.13f) / 0.11f, 0.f, 1.f));
	const float SideTheta = FMath::Atan2(Sn, FMath::Abs(Cs));
	const float MouthMask = FMath::SmoothStep(0.f, 0.02f, S) * (1.f - FMath::SmoothStep(MouthEnd - 0.03f, MouthEnd, S));
	const float Crease = Bell(SideTheta, MouthTheta, 0.045f) * MouthMask;
	const float Jaw = Bell(SideTheta, MouthTheta - 0.32f, 0.26f) * MouthMask;
	Y *= 1.f - 0.075f * Crease + 0.085f * Jaw;

	// Ventral pleats: parallel grooves from chin to navel.
	const float Belly = FMath::SmoothStep(0.30f, 0.75f, -Sn) * FMath::SmoothStep(0.025f, 0.08f, S) * (1.f - FMath::SmoothStep(0.46f, 0.60f, S));
	const float Groove = FMath::Pow(0.5f + 0.5f * FMath::Cos(Theta * 44.f), 3.f);
	const float Pleat = 1.f - 0.030f * Belly * Groove;
	Y *= Pleat; Z *= Pleat;

	// Dorsal hump under the fin and knuckles along the tail stock.
	if (Sn > 0)
	{
		const float Ridge = FMath::Pow(Sn, 8.f);
		Z += Ridge * (0.010f * Bell(S, 0.64f, 0.05f) + 0.0022f * FMath::SmoothStep(0.70f, 0.76f, S) * (1.f - FMath::SmoothStep(0.90f, 0.95f, S)) * (0.5f + 0.5f * FMath::Cos(S * 210.f)));
	}

	FVector3f Pos(0.5f - S, Y, C.CenterZ + Z);

	// Tubercles: one hair follicle per bump, in rows on the rostrum and along the lower jaw.
	if (S < 0.24f)
	{
		static const TArray<FVector3f> Bumps = []
		{
			TArray<FVector3f> B; // s, theta (right side), radius
			FRandomStream R(7411);
			for (int32 Row = 0; Row < 3; ++Row)
			{
				for (int32 I = 0; I < 8; ++I)
				{
					B.Add(FVector3f(0.022f + I * 0.021f + R.FRandRange(-.003f, .003f), Row == 0 ? PI * .5f : (Row == 1 ? 0.92f : 0.36f) + R.FRandRange(-.06f, .06f), R.FRandRange(.0042f, .0062f)));
				}
			}
			for (int32 I = 0; I < 9; ++I) { B.Add(FVector3f(0.018f + I * 0.019f, -0.42f + R.FRandRange(-.07f, .07f), R.FRandRange(.0038f, .0055f))); }
			return B;
		}();
		float Lift = 0.f;
		for (const FVector3f& B : Bumps)
		{
			const float DS = (S - B.X) / B.Z;
			const float Arc = FMath::Max(C.HalfWidth, 0.02f);
			const float DT = (FMath::Abs(SideTheta) < 1.5707f ? SideTheta - B.Y : 0.f) * Arc / B.Z;
			const float D2 = DS * DS + DT * DT;
			if (D2 < 9.f) { Lift = FMath::Max(Lift, FMath::Exp(-D2) * B.Z * 0.62f); }
		}
		const FVector3f Dir = FVector3f(0, Cs, Sn * 1.1f).GetSafeNormal();
		Pos += Dir * Lift * FMath::SmoothStep(0.004f, 0.02f, S);
	}
	// Eye socket swelling, just above the corner of the mouth.
	Pos.Y += FMath::Sign(Cs) * 0.0045f * Bell(S, 0.222f, 0.016f) * Bell(SideTheta, -0.32f, 0.16f);
	return Pos * P.Length;
}

FPMMesh FPMWhale::BuildBody() const
{
	const int32 NV = P.RingSegments;
	FPMMesh M = PMGeo::Parametric(P.LengthSegments, NV, [&](float U, float V)
	{
		// Denser rings at the head, where the detail is.
		const float S = FMath::Lerp(U, U * U, 0.45f);
		return BodyPoint(S, FMath::Fmod(V, 1.f) * 2.f * PI);
	});
	for (int32 I = 0; I < M.NumVertices(); ++I)
	{
		const float U = M.UVs[I].X, Sn = FMath::Sin(M.UVs[I].Y * 2.f * PI);
		M.UVs[I].X = FMath::Lerp(U, U * U, 0.45f);
		M.Colors[I] = FLinearColor(0.f, 0.f, FMath::SmoothStep(0.05f, 0.65f, -Sn), Sn);
		M.Colors[I].A = M.Positions[I].Y > 0 ? 1.f : 0.f;
	}
	if (M.SignedVolume() < 0) { M.FlipWinding(); }
	M.ComputeNormals();
	M.ComputeTangents();
	return M;
}

FPMMesh FPMWhale::Fin(int32 NU, int32 NV, float PartId, float Side,
	TFunctionRef<void(float, FVector3f&, FVector3f&, FVector3f&, float&, float&)> Frame) const
{
	// Closed aerofoil loop swept along the span; Frame gives leading edge, chord axis, thickness axis, chord, thickness.
	// The extra first ring collapses to a point inside the body and closes the root.
	FPMMesh M = PMGeo::Parametric(NU + 1, NV, [&](float Ring, float V)
	{
		const float U = FMath::Max(0.f, (Ring * (NU + 1) - 1.f) / NU);
		FVector3f Lead, Chord, Thick; float C, T;
		Frame(U, Lead, Chord, Thick, C, T);
		if (Ring <= 0.f) { return (Lead + Chord * (C * 0.5f)) * P.Length; }
		const float A = FMath::Fmod(V, 1.f) * 2.f * PI;
		const float X = 0.5f - 0.5f * FMath::Cos(A);
		// Rounded leading edge, tapered trailing edge.
		const float Foil = 2.6f * (0.2969f * FMath::Sqrt(X) - 0.126f * X - 0.3516f * X * X + 0.2843f * X * X * X - 0.1036f * X * X * X * X);
		// Nicks and scallops of the fluke's trailing edge fade out within the last tenth of the chord.
		const float Nick = PartId > 0.75f ? 0.0030f * PMGeo::Noise(FVector3f(U * 46.f, 0.5f, 0.5f), 91) * FMath::Pow(X, 14.f) * FMath::SmoothStep(0.f, 0.06f, C) : 0.f;
		return (Lead + Chord * (C * X + Nick) + Thick * (T * Foil * FMath::Sign(FMath::Sin(A)))) * P.Length;
	});
	for (int32 I = 0; I < M.NumVertices(); ++I)
	{
		M.UVs[I].X = FMath::Max(0.f, (M.UVs[I].X * (NU + 1) - 1.f) / NU);
	}
	if (M.SignedVolume() < 0) { M.FlipWinding(); }
	M.ComputeNormals();
	M.ComputeTangents();
	for (int32 I = 0; I < M.NumVertices(); ++I)
	{
		// The pale underside follows the real surface direction, so both sides of the animal agree.
		M.Colors[I] = FLinearColor(PartId, M.UVs[I].X, FMath::SmoothStep(-0.15f, 0.35f, -M.Normals[I].Z), Side);
	}
	return M;
}

FPMMesh FPMWhale::BuildPectoral(bool bRight) const
{
	const float Sg = bRight ? 1.f : -1.f;
	return Fin(P.LengthSegments * 2 / 3, FMath::Max(16, P.RingSegments / 2), 0.5f, bRight ? 1.f : 0.f,
		[Sg](float U, FVector3f& Lead, FVector3f& Chord, FVector3f& Thick, float& C, float& T)
	{
		// Nearly a third of the body length, swept back, with the knobbly leading edge that is unique to humpbacks.
		static const FVector2f ChordKeys[] = { {0,.098f},{.08f,.080f},{.22f,.073f},{.45f,.069f},{.68f,.056f},{.86f,.036f},{.96f,.018f},{1,.0f} };
		static const FVector2f ThickKeys[] = { {0,.034f},{.1f,.022f},{.4f,.014f},{.8f,.007f},{1,.0f} };
		const float Span = 0.30f * U;
		C = PMGeo::Spline(ChordKeys, U);
		T = PMGeo::Spline(ThickKeys, U);
		const float Knob = 0.0065f * FMath::Pow(FMath::Abs(FMath::Sin(U * PI * 10.f)), 1.5f) * FMath::SmoothStep(0.05f, 0.2f, U) * (1.f - FMath::SmoothStep(0.9f, 1.f, U));
		const float Sweep = 0.11f * U + 0.09f * U * U;
		Lead = FVector3f(0.215f - Sweep + Knob, Sg * (0.066f + Span * 0.90f), -0.046f - Span * 0.36f + 0.03f * U * U);
		Chord = FVector3f(-1.f, Sg * 0.10f, -0.10f).GetSafeNormal();
		Thick = FVector3f::CrossProduct(Chord, FVector3f(0, Sg * 0.93f, -0.36f)).GetSafeNormal();
		C += Knob;
	});
}

FPMMesh FPMWhale::BuildFlukes() const
{
	return Fin(P.LengthSegments, FMath::Max(16, P.RingSegments / 2), 1.f, 0.5f,
		[](float U, FVector3f& Lead, FVector3f& Chord, FVector3f& Thick, float& C, float& T)
	{
		// One continuous surface from tip to tip so there is no seam at the notch.
		const float Y = U * 2.f - 1.f, A = FMath::Abs(Y);
		static const FVector2f LeadKeys[] = { {0,.0f},{.15f,.012f},{.4f,.040f},{.7f,.082f},{.9f,.120f},{1,.150f} };
		static const FVector2f TrailKeys[] = { {0,.082f},{.05f,.103f},{.14f,.121f},{.35f,.127f},{.6f,.130f},{.85f,.140f},{1,.150f} };
		const float L = PMGeo::Spline(LeadKeys, A);
		C = FMath::Max(0.f, PMGeo::Spline(TrailKeys, A) - L);
		T = 0.019f * FMath::Pow(1.f - A, 1.2f) + 0.0035f * FMath::Sqrt(FMath::Max(0.f, 1.f - A));
		Lead = FVector3f(-0.440f - L, Y * 0.165f, 0.014f + 0.012f * A * A);
		Chord = FVector3f(-1, 0, 0);
		Thick = FVector3f(0, 0, 1);
	});
}

FPMMesh FPMWhale::BuildDorsal() const
{
	return Fin(FMath::Max(12, P.LengthSegments / 4), FMath::Max(16, P.RingSegments / 2), 0.f, 0.5f,
		[](float U, FVector3f& Lead, FVector3f& Chord, FVector3f& Thick, float& C, float& T)
	{
		const float Root = 0.074f;
		C = 0.105f * FMath::Pow(1.f - U, 0.85f) * (1.f - 0.25f * FMath::Sin(U * PI));
		T = 0.016f * (1.f - U) + 0.006f * Bell(U, 0.f, 0.2f);
		Lead = FVector3f(-0.092f - 0.112f * FMath::Pow(U, 0.8f), 0, Root - 0.022f + U * 0.047f - 0.010f * U * U);
		Chord = FVector3f(-1, 0, -0.10f).GetSafeNormal();
		Thick = FVector3f(0, 1, 0);
	});
}

FPMMesh FPMWhale::BuildEye(bool bRight) const
{
	const float Theta = bRight ? -0.32f : PI + 0.32f;
	const FVector3f C = BodyPoint(0.222f, Theta);
	const float R = P.Length * 0.0041f;
	FPMMesh M = PMGeo::Parametric(16, 24, [&](float U, float V)
	{
		const float A = U * PI, B = FMath::Fmod(V, 1.f) * 2.f * PI;
		return C + FVector3f(FMath::Sin(A) * FMath::Cos(B) * 1.25f, FMath::Cos(A) * 0.8f, FMath::Sin(A) * FMath::Sin(B)) * R;
	});
	for (int32 I = 0; I < M.NumVertices(); ++I)
	{
		M.UVs[I] = FVector2f(2.f, 0.f);   // u > 1.5 marks the eye for the skin material
		M.Colors[I] = FLinearColor(0, 0, 0, bRight ? 1.f : 0.f);
	}
	if (M.SignedVolume() < 0) { M.FlipWinding(); }
	M.ComputeNormals();
	M.ComputeTangents();
	return M;
}

FPMMesh FPMWhale::BuildAll() const
{
	FPMMesh M = BuildBody();
	M.Append(BuildPectoral(false));
	M.Append(BuildPectoral(true));
	M.Append(BuildFlukes());
	M.Append(BuildDorsal());
	M.Append(BuildEye(false));
	M.Append(BuildEye(true));
	return M;
}

FVector3f FPMWhale::Deform(const FVector3f& Rest, const FLinearColor& Rig, float Time, float L)
{
	// KEEP IN SYNC with PMWhaleDeform in Shaders/Whale.ush.
	FVector3f Q = Rest / L;
	const float Side = Rig.A > 0.5f ? 1.f : -1.f;
	const float W = 1.45f;   // rad/s: a cruising stroke of about 4.3 s
	if (Rig.R > 0.25f && Rig.R < 0.75f)
	{
		// Flippers: bend grows along the span, each side has its own phase.
		const float Span = Rig.G;
		const float Flap = (0.20f * FMath::Sin(Time * W * 0.5f + Side * 0.35f) - 0.06f) * Span * (0.6f + 0.7f * Span);
		const float Twist = 0.16f * FMath::Sin(Time * W * 0.5f + 1.1f + Side * 0.35f) * Span;
		const FVector3f Root(0.17f, Side * 0.066f, -0.046f);
		FVector3f D = Q - Root;
		const float CF = FMath::Cos(Flap), SF = FMath::Sin(Flap), Y = D.Y * Side;
		D = FVector3f(D.X, Side * (Y * CF - D.Z * SF), Y * SF + D.Z * CF);
		const float CT = FMath::Cos(Twist), ST = FMath::Sin(Twist);
		D = FVector3f(D.X * CT - D.Z * ST, D.Y, D.X * ST + D.Z * CT);
		Q = Root + D;
	}
	// Travelling wave: amplitude grows towards the tail; vertices rotate with the local slope of the spine.
	const float S = 0.5f - Q.X;
	const float Env = 0.006f + 0.105f * S * S * S;
	const float DEnv = 0.315f * S * S;
	const float Phase = Time * W - S * 4.2f;
	float Bend = Env * FMath::Sin(Phase);
	float Slope = -(DEnv * FMath::Sin(Phase) - Env * 4.2f * FMath::Cos(Phase));
	if (Rig.R > 0.75f)
	{
		// Flukes pitch about the tail stock, lagging the stroke.
		const float Pitch = 0.30f * FMath::Cos(Phase + 0.45f);
		const FVector3f Hinge(-0.44f, 0, 0.014f);
		const FVector3f D = Q - Hinge;
		const float C = FMath::Cos(Pitch), Sn = FMath::Sin(Pitch);
		Q = Hinge + FVector3f(D.X * C - D.Z * Sn, D.Y, D.X * Sn + D.Z * C);
		Q.Z += -0.10f * Q.Y * Q.Y * 6.f * FMath::Sin(Phase);
	}
	const float Inv = 1.f / FMath::Sqrt(1.f + Slope * Slope);
	const float Z = Q.Z;
	Q.X -= Z * Slope * Inv;
	Q.Z = Z * Inv + Bend;
	// Slow lateral drift of the head so the body never looks rigid.
	Q.Y += 0.012f * FMath::Sin(Time * 0.31f + S * 1.7f) * (S - 0.35f);
	return Q * L;
}
