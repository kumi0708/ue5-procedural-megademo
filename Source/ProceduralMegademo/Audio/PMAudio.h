#pragma once
#include "CoreMinimal.h"
#include <atomic>

class UAudioComponent;
class USoundWaveProcedural;

/** Plays the rendered score locked to the demo clock. The game thread publishes the clock; the mixer thread pulls samples. */
class PROCEDURALMEGADEMO_API FPMAudio : public TSharedFromThis<FPMAudio, ESPMode::ThreadSafe>
{
public:
	/** Largest tolerated error between picture and sound before the playhead is re-seated. */
	static constexpr double MaxDrift = 0.10;

	void RenderInBackground();
	void SetScore(TArray<int16> InPcm) { Pcm = MoveTemp(InPcm); bReady = true; }
	UAudioComponent* Attach(AActor* Owner);

	void Sync(double Time, double InRate, bool bPlaying) { Clock = Time; Rate = float(InRate); bPlay = bPlaying; }
	void SetMuted(bool b) { bMuted = b; }
	bool IsMuted() const { return bMuted; }
	bool IsReady() const { return bReady; }
	double GetPlayhead() const { return Playhead; }

	/** Mixer side. Writes interleaved stereo; never blocks, never clicks: every jump happens at zero gain. */
	void Fill(int16* Out, int32 Frames);

private:
	TArray<int16> Pcm;
	std::atomic<bool> bReady{ false }, bPlay{ false }, bMuted{ false };
	std::atomic<double> Clock{ 0.0 }, Playhead{ 0.0 };
	std::atomic<float> Rate{ 1.f };
	double Cursor = 0.0;
	float Gain = 0.f;
};
