#pragma once
#include "CoreMinimal.h"

/** The whole soundtrack, synthesised from formulas: 72 bars at 96 BPM = 180 s. No samples, fixed seed. */
class PROCEDURALMEGADEMO_API FPMScore
{
public:
	static constexpr int32 SampleRate = 48000;
	static constexpr float Seconds = 180.f;
	static constexpr float Bar = 2.5f;
	static constexpr float Beat = Bar / 4.f;

	/** Interleaved stereo, normalised to a peak of 0.89. */
	static TArray<float> Render();

private:
	/** Composes into samples [W0, W1) only, so slices can run in parallel on the same buffers. */
	FPMScore(TArray<float>& InDry, TArray<float>& InWet, int32 InW0, int32 InW1) : Dry(InDry), Wet(InWet), W0(InW0), W1(InW1) {}
	typedef TFunctionRef<float(float)> FVoice;
	void Note(float Start, float Length, float Gain, float Pan, float Send, FVoice Voice, bool bStateful = false);
	void Compose();
	void Reverb();
	TArray<float>& Dry;
	TArray<float>& Wet;
	int32 W0, W1;
};
