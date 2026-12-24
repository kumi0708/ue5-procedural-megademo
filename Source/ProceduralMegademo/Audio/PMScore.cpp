#include "Audio/PMScore.h"
#include "Async/ParallelFor.h"

namespace
{
constexpr float Tau = 6.2831853f;
float Hz(float Midi) { return 440.f * FMath::Pow(2.f, (Midi - 69.f) / 12.f); }
/** Phase is wrapped in double precision so late notes stay clean. */
float Osc(float F, float T) { const double P = double(F) * T; return FMath::Sin(float((P - int64(P))) * Tau); }
float Env(float T, float Length, float A, float R) { return FMath::SmoothStep(0.f, A, T) * (1.f - FMath::SmoothStep(Length - R, Length, T)); }
float Hash(int32 I) { uint32 H = uint32(I) * 747796405u + 2891336453u; H = ((H >> ((H >> 28) + 4)) ^ H) * 277803737u; return float((H >> 22) ^ H) / 4294967295.f * 2.f - 1.f; }

/** One chord per two bars, voiced as bass, then four upper notes (MIDI). */
struct FChord { int32 N[5]; };
const FChord Progression[] = {
	{ { 38, 57, 62, 65, 69 } },   // Dm
	{ { 34, 58, 62, 65, 69 } },   // Bbmaj7
	{ { 41, 57, 60, 65, 67 } },   // Fadd9
	{ { 36, 55, 60, 64, 67 } },   // C
	{ { 38, 57, 62, 64, 69 } },   // Dsus2
	{ { 31, 58, 62, 67, 69 } },   // Gm9
	{ { 34, 57, 62, 65, 70 } },   // Bb
	{ { 33, 57, 61, 64, 67 } },   // A7
};
}

void FPMScore::Note(float Start, float Length, float Gain, float Pan, float Send, FVoice Voice, bool bStateful)
{
	const int32 First = FMath::Max(0, int32(Start * SampleRate)), Last = FMath::Min(int32(Seconds * SampleRate), int32((Start + Length) * SampleRate));
	const float L = Gain * FMath::Cos((Pan + 1.f) * Tau / 8.f), R = Gain * FMath::Sin((Pan + 1.f) * Tau / 8.f);
	// Oscillators that integrate must run from their first sample even if it lies in an earlier slice.
	for (int32 I = bStateful ? First : FMath::Max(First, W0); I < FMath::Min(Last, W1); ++I)
	{
		const float V = Voice(float(I - First) / SampleRate);
		if (I < W0) { continue; }
		Dry[I * 2] += V * L; Dry[I * 2 + 1] += V * R;
		Wet[I * 2] += V * L * Send; Wet[I * 2 + 1] += V * R * Send;
	}
}

void FPMScore::Compose()
{
	auto Section = [](int32 B) { return B < 8 ? 0 : B < 20 ? 1 : B < 32 ? 2 : B < 44 ? 3 : B < 56 ? 4 : B < 68 ? 5 : 6; };
	static const float PadGain[] = { .050f, .062f, .068f, .050f, .046f, .072f, .070f };

	for (int32 B = 0; B < 72; B += 2)
	{
		const int32 S = Section(B);
		const FChord& C = Progression[(B / 2) % 8];
		const float T0 = B * Bar, Len = Bar * 2.f + 1.8f;
		for (int32 K = 1; K < 5; ++K)
		{
			// Pad: a few detuned partials whose brightness breathes across the chord.
			const float F = Hz(C.N[K]);
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const float D = F * (Side ? 1.0028f : 0.9974f);
				Note(T0, Len, PadGain[S], Side ? .7f : -.7f, .55f, [=](float T)
				{
					const float Open = 0.35f + 0.35f * FMath::Sin(T * 0.62f + K);
					return Env(T, Len, 1.5f, 1.8f) * (Osc(D, T) + Open * 0.42f * Osc(D * 2.f, T) + Open * 0.26f * Osc(D * 3.f, T) + Open * 0.11f * Osc(D * 5.f, T));
				});
			}
		}
		const float BF = Hz(C.N[0]);
		if (S != 0 || B >= 4) { Note(T0, Len, .15f, 0.f, .12f, [=](float T) { return Env(T, Len, .7f, 1.6f) * (Osc(BF, T) + .34f * Osc(BF * 2.f, T) + .10f * Osc(BF * 3.f, T)); }); }
	}

	// Bells: an arpeggio that thins out under water and thickens in the city and in space.
	static const int32 Order[] = { 1, 3, 2, 4, 3, 1, 4, 2 };
	for (int32 B = 2; B < 71; ++B)
	{
		const int32 S = Section(B), Step = (S == 3 || S == 5) ? 8 : 4;
		if (S == 4 && B < 50) { continue; }
		const FChord& C = Progression[(B / 2) % 8];
		for (int32 I = 0; I < Step; ++I)
		{
			const int32 Id = B * 16 + I;
			if ((S == 2 || S == 0) && Hash(Id) > 0.35f) { continue; }
			const float F = Hz(C.N[Order[(I + B) % 8]] + 12 + (Hash(Id + 7) > .55f ? 12 : 0));
			Note(B * Bar + I * Bar / Step, 2.6f, (S == 3 ? .040f : .048f) * (.75f + .25f * Hash(Id + 3)), .8f * Hash(Id + 11), .8f, [=](float T)
			{
				return FMath::Min(T * 400.f, 1.f) * (FMath::Exp(-T * 2.2f) * Osc(F, T) + .5f * FMath::Exp(-T * 5.f) * Osc(F * 2.756f, T) + .22f * FMath::Exp(-T * 9.f) * Osc(F * 5.404f, T)) * (1.f - FMath::SmoothStep(2.2f, 2.6f, T));
			});
		}
	}

	// Whale song: slow glides with a throat resonance, answered from far away.
	struct FCall { float At, Len, From, Peak, To, Gain, Pan; };
	static const FCall Calls[] = { {52.5f,3.4f,98,196,130,.17f,-.2f},{57.0f,2.6f,147,247,110,.09f,.7f},{61.2f,4.2f,82,220,147,.18f,.1f},{66.6f,2.4f,196,330,220,.08f,-.8f},{69.8f,4.6f,73,165,98,.18f,.2f},{75.4f,4.0f,110,294,440,.14f,0.f},{174.0f,3.6f,110,220,294,.08f,.1f} };
	for (const FCall& C : Calls)
	{
		double Phase = 0.0;
		Note(C.At, C.Len, C.Gain, C.Pan, 1.1f, [&](float T)
		{
			const float U = T / C.Len, F = FMath::Lerp(FMath::Lerp(C.From, C.Peak, FMath::SmoothStep(0.f, .45f, U)), C.To, FMath::SmoothStep(.5f, 1.f, U)) * (1.f + .012f * FMath::Sin(T * 27.f));
			Phase += double(F) / SampleRate;
			const float P = float(Phase - int64(Phase)) * Tau;
			return Env(T, C.Len, .35f, .9f) * (FMath::Sin(P) + .45f * FMath::Sin(2.f * P + .4f) + .24f * FMath::Sin(3.f * P) * (0.5f + 0.5f * FMath::Sin(T * 5.f)) + .10f * FMath::Sin(5.f * P));
		}, true);
	}

	// Pulse: city and fleet share a drum language; the collapse breaks it into isolated hits.
	for (int32 B = 32; B < 68; ++B)
	{
		const int32 S = Section(B);
		for (int32 Q = 0; Q < 16; ++Q)
		{
			const float At = B * Bar + Q * Bar / 16.f;
			const bool bKick = S == 4 ? (Q == 0 && B % 2 == 0) || (Q == 11 && B % 4 == 1) : Q % 4 == 0 && B >= 34;
			if (bKick) { Note(At, .55f, S == 4 ? .42f : .26f, 0.f, S == 4 ? .5f : .06f, [](float T) { return FMath::Exp(-T * 8.f) * FMath::Sin(Tau * (46.f * T + 5.2f * (1.f - FMath::Exp(-T * 32.f)))) * FMath::Min(T * 900.f, 1.f) * (1.f - FMath::SmoothStep(.45f, .55f, T)); }); }
			if (S != 4 && B >= 36 && (Q % 4 == 2 || Hash(B * 31 + Q) > .5f))
			{
				const int32 Seed = B * 100000 + Q * 5000;
				Note(At, .07f, .035f, Q % 2 ? .4f : -.4f, .15f, [=](float T) { const int32 N = int32(T * SampleRate); return (Hash(Seed + N) - Hash(Seed + N - 1)) * FMath::Exp(-T * 75.f); });
			}
			if (S != 4 && B >= 36 && (Q == 4 || Q == 12))
			{
				const int32 Seed = B * 7777 + Q;
				Note(At, .3f, .085f, .05f, .4f, [=](float T) { return Hash(Seed + int32(T * SampleRate)) * FMath::Exp(-T * 20.f) + .6f * FMath::Exp(-T * 28.f) * Osc(186.f, T); });
			}
		}
	}

	// The collapse: a roar that swells as the front arrives, holds its breath in the slow motion, returns with the landing towers.
	{
		float A = 0.f, C = 0.f; const float At = 110.f, Len = 24.f;
		Note(At, Len, .30f, 0.f, .35f, [&](float T)
		{
			const float Swell = .25f + .75f * FMath::SmoothStep(1.5f, 5.2f, T), Hush = 1.f - .82f * (FMath::SmoothStep(7.f, 7.7f, T) - FMath::SmoothStep(9.4f, 10.f, T)), Fade = 1.f - FMath::SmoothStep(13.f, 23.5f, T);
			const float Cut = .010f + .030f * Swell * Hush;
			A += Cut * (Hash(77000000 + int32(T * SampleRate)) - A); C += Cut * (A - C);
			return C * 7.f * Swell * Hush * Fade * (.75f + .25f * Hash(int32(T * 9.f) + 4100)) * FMath::Min(T * 8.f, 1.f);
		}, true);
		// Slabs hitting the ground, and glass.
		for (int32 I = 0; I < 90; ++I)
		{
			const float U = .5f + .5f * Hash(I * 13 + 5), When = I < 26 ? 5.f + 2.2f * U : 10.f + 7.f * U * U, Size = .5f + .5f * Hash(I * 17 + 9); const int32 Seed = 90000000 + I * 40000;
			if (I % 3) { Note(At + When, .9f, .11f * (.4f + Size), Hash(I * 7) * .8f, .5f, [=](float T) { const float F = 38.f + 50.f * (1.f - Size); return FMath::Exp(-T * 6.f) * (FMath::Sin(Tau * F * T) + .7f * Hash(Seed + int32(T * SampleRate * .18f)) * FMath::Exp(-T * 9.f)) * (1.f - FMath::SmoothStep(.75f, .9f, T)); }); }
			else { Note(At + When, .5f, .022f * (.4f + Size), Hash(I * 7), .7f, [=](float T) { const float F = 2300.f + 3600.f * Size; return FMath::Exp(-T * 11.f) * (Osc(F, T) + .7f * Osc(F * 1.483f, T) + .5f * Osc(F * 2.117f, T)); }); }
		}
	}

	// Beyond: hulls sliding past, the gate that rings when it is crossed, and a choir of pure tones that opens towards the end.
	{
		static const FVector4f Pass[] = { FVector4f(143.6f, 3.2f, -.8f, .10f), FVector4f(147.2f, 4.2f, .5f, .13f), FVector4f(151.0f, 3.0f, -.5f, .08f) };
		for (const FVector4f& P : Pass)
		{
			float A = 0.f, C = 0.f; const float Len = P.Y; const int32 Seed = 120000000 + int32(P.X * 1000);
			Note(P.X, Len, P.W, P.Z, .5f, [&](float T) { const float U = T / Len, Cut = .012f + .05f * FMath::Square(FMath::Sin(U * PI)); A += Cut * (Hash(Seed + int32(T * SampleRate)) - A); C += Cut * (A - C); return C * 6.f * FMath::Square(FMath::Sin(U * PI)) + .25f * FMath::Sin(U * PI) * Osc(52.f, T); }, true);
		}
		static const float Ring[] = { 1.f, 2.76f, 5.40f, 8.93f };
		for (int32 K = 0; K < 4; ++K) { const float F = 73.4f * Ring[K], Fade = .55f + .5f * K; Note(157.6f, 6.f, .13f / (1 + K), K % 2 ? .4f : -.4f, 1.f, [=](float T) { return FMath::Min(T * 200.f, 1.f) * FMath::Exp(-T * Fade) * Osc(F, T) * (1.f - FMath::SmoothStep(5.f, 6.f, T)); }); }
		static const int32 Choir[] = { 62, 69, 74, 78, 81 };
		for (int32 K = 0; K < 5; ++K) { const float F = Hz(Choir[K]); Note(161.f + K * 1.4f, 10.5f - K * 1.2f, .030f, K * .4f - .8f, 1.f, [=](float T) { const float Len = 10.5f - K * 1.2f; return Env(T, Len, 3.f, 1.5f) * (Osc(F * 1.002f, T) + Osc(F * .998f, T) + .3f * Osc(F * 2.f, T)); }); }
	}

	// Return: one bell for each memory as it lets go, the whale once more from far away, everything drawn upwards into a single tone.
	{
		static const int32 Bell[] = { 62, 65, 69, 74, 77, 81 };
		for (int32 K = 0; K < 6; ++K) { const float F = Hz(Bell[K]); Note(171.2f + K * .62f, 5.f, .075f, K * .32f - .8f, 1.f, [=](float T) { return FMath::Min(T * 400.f, 1.f) * FMath::Exp(-T * 1.1f) * (Osc(F, T) + .5f * Osc(F * 2.01f, T) * FMath::Exp(-T * 2.f) + .3f * Osc(F * 3.98f, T) * FMath::Exp(-T * 4.f)) * (1.f - FMath::SmoothStep(4.f, 5.f, T)); }); }
		double Turn = 0.0;
		Note(173.4f, 3.4f, .09f, .3f, 1.f, [&](float T) { const float U = T / 3.4f; Turn += double(FMath::Lerp(98.f, 196.f, FMath::SmoothStep(0.f, .5f, U)) - 60.f * FMath::SmoothStep(.6f, 1.f, U)) / SampleRate; const float P = float(Turn - int64(Turn)) * Tau; return Env(T, 3.4f, .8f, 1.2f) * (FMath::Sin(P) + .4f * FMath::Sin(2.f * P + .4f)); }, true);
		double Rise = 0.0;
		Note(172.5f, 4.9f, .050f, 0.f, 1.f, [&](float T) { const float U = T / 4.9f; Rise += double(146.8f * FMath::Pow(2.f, 2.f * U * U)) / SampleRate; const float P = float(Rise - int64(Rise)) * Tau; return U * U * (1.f - FMath::SmoothStep(.97f, 1.f, U)) * (FMath::Sin(P) + .4f * FMath::Sin(2.f * P) + .2f * FMath::Sin(3.f * P)); }, true);
		Note(177.4f, 2.6f, .30f, 0.f, 1.f, [](float T) { return FMath::Min(T * 250.f, 1.f) * FMath::Exp(-T * .9f) * (Osc(73.4f, T) + .5f * Osc(293.7f, T) + .35f * Osc(587.3f, T) * FMath::Exp(-T)) * (1.f - FMath::SmoothStep(1.8f, 2.6f, T)); });
	}

	// Chapter turns: a rising breath of filtered noise, then a deep impact exactly on the cut.
	static const float Cuts[] = { 20, 50, 80, 110, 140, 170 };
	for (float Cut : Cuts)
	{
		float Low = 0.f, Band = 0.f;
		Note(Cut - 4.f, 4.f, .16f, 0.f, .5f, [&](float T)
		{
			const float U = T / 4.f, F = .012f + .22f * U * U * U;
			Low += F * Band; Band += F * (Hash(int32(Cut * 9973) + int32(T * SampleRate)) - Low - .45f * Band);
			return Band * U * U * (1.f - FMath::SmoothStep(.985f, 1.f, U));
		}, true);
		const float Big = Cut == 110 ? 1.5f : 1.f;
		Note(Cut, 4.5f, .34f * Big, 0.f, .6f, [](float T) { return FMath::Min(T * 300.f, 1.f) * FMath::Exp(-T * 1.25f) * FMath::Sin(Tau * (34.f * T + 3.f * (1.f - FMath::Exp(-T * 9.f)))) * (1.f - FMath::SmoothStep(3.8f, 4.5f, T)); });
	}
}

void FPMScore::Reverb()
{
	// Eight-line feedback delay network with a Hadamard mix and damping.
	static const int32 Size[8] = { 1933, 2411, 2903, 3389, 3967, 4513, 5147, 5821 };
	TArray<float> Line[8]; int32 At[8] = {}; float Damp[8] = {};
	for (int32 I = 0; I < 8; ++I) { Line[I].SetNumZeroed(Size[I]); }
	const int32 N = Wet.Num() / 2;
	for (int32 S = 0; S < N; ++S)
	{
		float V[8];
		for (int32 I = 0; I < 8; ++I) { Damp[I] += .42f * (Line[I][At[I]] - Damp[I]); V[I] = Damp[I]; }
		Dry[S * 2] += .30f * (V[0] + V[2] - V[4] + V[6]);
		Dry[S * 2 + 1] += .30f * (V[1] + V[3] - V[5] + V[7]);
		for (int32 Step = 1; Step < 8; Step *= 2)
		{
			for (int32 I = 0; I < 8; ++I) { if (!(I & Step)) { const float A = V[I], B = V[I | Step]; V[I] = (A + B) * .70710678f; V[I | Step] = (A - B) * .70710678f; } }
		}
		for (int32 I = 0; I < 8; ++I)
		{
			Line[I][At[I]] = V[I] * FMath::Pow(.001f, Size[I] / (4.2f * SampleRate)) + Wet[S * 2 + (I & 1)] * .5f;
			if (++At[I] == Size[I]) { At[I] = 0; }
		}
	}
}

TArray<float> FPMScore::Render()
{
	TArray<float> DryBuffer, WetBuffer;
	const int32 Frames = int32(Seconds * SampleRate);
	DryBuffer.SetNumZeroed(Frames * 2);
	WetBuffer.SetNumZeroed(Frames * 2);
	constexpr int32 Slices = 24;
	ParallelFor(Slices, [&](int32 I) { FPMScore(DryBuffer, WetBuffer, Frames / Slices * I, Frames / Slices * (I + 1)).Compose(); });
	FPMScore S(DryBuffer, WetBuffer, 0, Frames);
	S.Reverb();
	const int32 N = S.Dry.Num() / 2;
	float Peak = 1e-6f, X1[2] = {}, Y1[2] = {};
	for (int32 I = 0; I < N; ++I)
	{
		const float T = float(I) / SampleRate, Fade = FMath::SmoothStep(0.f, 1.5f, T) * (1.f - FMath::SmoothStep(Seconds - 3.5f, Seconds - .05f, T));
		for (int32 C = 0; C < 2; ++C)
		{
			float& V = S.Dry[I * 2 + C];
			const float Y = V - X1[C] + .9985f * Y1[C];   // remove DC and rumble
			X1[C] = V; Y1[C] = Y;
			V = Y * 1.5f / (1.f + FMath::Abs(Y * .9f)) * Fade;   // gentle saturation glues the mix
			Peak = FMath::Max(Peak, FMath::Abs(V));
		}
	}
	for (float& V : S.Dry) { V *= .89f / Peak; }
	return DryBuffer;
}
