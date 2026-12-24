#include "Audio/PMAudio.h"
#include "Audio/PMScore.h"
#include "ProceduralMegademo.h"
#include "Async/Async.h"
#include "Components/AudioComponent.h"
#include "GameFramework/Actor.h"
#include "Sound/SoundWaveProcedural.h"

void FPMAudio::RenderInBackground()
{
	TWeakPtr<FPMAudio, ESPMode::ThreadSafe> Weak = AsShared();
	Async(EAsyncExecution::Thread, [Weak]()
	{
		const double Begin = FPlatformTime::Seconds();
		const TArray<float> Score = FPMScore::Render();
		TArray<int16> Out;
		Out.SetNumUninitialized(Score.Num());
		for (int32 I = 0; I < Score.Num(); ++I) { Out[I] = int16(FMath::Clamp(Score[I], -1.f, 1.f) * 32767.f); }
		if (const TSharedPtr<FPMAudio, ESPMode::ThreadSafe> Self = Weak.Pin())
		{
			Self->SetScore(MoveTemp(Out));
			UE_LOG(LogMegademo, Display, TEXT("Score synthesised in %.1f s"), FPlatformTime::Seconds() - Begin);
		}
	});
}

UAudioComponent* FPMAudio::Attach(AActor* Owner)
{
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(Owner);
	Wave->SetSampleRate(FPMScore::SampleRate);
	Wave->NumChannels = 2;
	Wave->Duration = INDEFINITELY_LOOPING_DURATION;
	Wave->SoundGroup = SOUNDGROUP_Default;
	Wave->bLooping = false;
	Wave->OnSoundWaveProceduralUnderflow = FOnSoundWaveProceduralUnderflow::CreateLambda([Self = AsShared()](USoundWaveProcedural* W, int32 Samples)
	{
		TArray<int16> Block;
		Block.SetNumUninitialized(FMath::Max(2, Samples) & ~1);
		Self->Fill(Block.GetData(), Block.Num() / 2);
		W->QueueAudio(reinterpret_cast<const uint8*>(Block.GetData()), Block.Num() * sizeof(int16));
	});
	UAudioComponent* C = NewObject<UAudioComponent>(Owner);
	C->SetSound(Wave);
	C->bAllowSpatialization = false;
	C->bIsUISound = true;       // keeps running while the demo clock is paused
	C->bAutoDestroy = false;
	C->RegisterComponent();
	C->Play();
	return C;
}

void FPMAudio::Fill(int16* Out, int32 Frames)
{
	if (!bReady) { FMemory::Memzero(Out, Frames * 2 * sizeof(int16)); return; }
	const int32 Total = Pcm.Num() / 2;
	const double Target = Clock * FPMScore::SampleRate;
	const float Step = Rate;
	const bool bAway = FMath::Abs(Cursor - Target) > MaxDrift * FPMScore::SampleRate;
	const float Goal = bPlay && !bMuted && !bAway ? 1.f : 0.f;
	constexpr float Ramp = 1.f / (0.012f * FPMScore::SampleRate);
	bool bSeated = !bAway;
	for (int32 I = 0; I < Frames; ++I)
	{
		if (!bSeated && Gain <= 0.f) { Cursor = Target; bSeated = true; }
		const bool bEnding = Cursor > Total - 0.03 * FPMScore::SampleRate;
		const float Aim = bEnding ? 0.f : bSeated && bPlay && !bMuted ? 1.f : Goal;
		Gain = Aim > Gain ? FMath::Min(Aim, Gain + Ramp) : FMath::Max(Aim, Gain - Ramp);
		const int32 A = int32(Cursor);
		for (int32 C = 0; C < 2; ++C)
		{
			float V = 0.f;
			if (A >= 0 && A + 1 < Total) { V = FMath::Lerp(float(Pcm[A * 2 + C]), float(Pcm[A * 2 + 2 + C]), float(Cursor - A)); }
			Out[I * 2 + C] = int16(V * Gain);
		}
		if (bPlay || Gain > 0.f) { Cursor += Step; }
	}
	Playhead = Cursor / FPMScore::SampleRate;
}
