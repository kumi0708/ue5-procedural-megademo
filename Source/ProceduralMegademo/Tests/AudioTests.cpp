#include "Misc/AutomationTest.h"
#include "Audio/PMAudio.h"
#include "Audio/PMScore.h"

#if WITH_DEV_AUTOMATION_TESTS
#define PM_TEST(Class, Name) IMPLEMENT_SIMPLE_AUTOMATION_TEST(Class, "Megademo." Name, EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

PM_TEST(FPMAudioSyncTest, "Audio.Sync")
bool FPMAudioSyncTest::RunTest(const FString&)
{
	const TSharedRef<FPMAudio, ESPMode::ThreadSafe> A = MakeShared<FPMAudio, ESPMode::ThreadSafe>();
	TArray<int16> Ramp;
	Ramp.Init(8000, FPMScore::SampleRate * 180 * 2);
	A->SetScore(MoveTemp(Ramp));
	int16 Block[960];
	double T = 0.0; int32 Last = 0, MaxStep = 0;
	auto Run = [&](double Seconds, double Rate, bool bPlay)
	{
		for (int32 I = 0; I < int32(Seconds * 100); ++I)
		{
			A->Sync(T, Rate, bPlay);
			A->Fill(Block, 480);
			for (int32 K = 0; K < 480; ++K) { MaxStep = FMath::Max(MaxStep, FMath::Abs(Block[K * 2] - Last)); Last = Block[K * 2]; }
			if (bPlay) { T += 0.01 * Rate; }
		}
	};
	auto InSync = [&](const TCHAR* What) { TestTrue(FString::Printf(TEXT("%s: %.3f s apart"), What, FMath::Abs(A->GetPlayhead() - T)), FMath::Abs(A->GetPlayhead() - T) <= FPMAudio::MaxDrift); };
	Run(3, 1, true); InSync(TEXT("play")); TestTrue(TEXT("audible"), Last > 7000);
	Run(1, 1, false); InSync(TEXT("pause")); TestEqual(TEXT("silent while paused"), Last, 0);
	Run(1, 1, true); InSync(TEXT("resume")); TestTrue(TEXT("audible again"), Last > 7000);
	T = 120.0; Run(0.5, 1, true); InSync(TEXT("seek forward"));
	T = 10.0; Run(0.5, 1, true); InSync(TEXT("seek back"));
	Run(4, 0.25, true); InSync(TEXT("slow motion"));
	T = 179.5; Run(2, 1, true);
	TestTrue(FString::Printf(TEXT("no clicks: largest step %d"), MaxStep), MaxStep < 400);
	return true;
}

PM_TEST(FPMScoreTest, "Audio.Score")
bool FPMScoreTest::RunTest(const FString&)
{
	const TArray<float> S = FPMScore::Render();
	TestEqual(TEXT("length"), S.Num(), 180 * FPMScore::SampleRate * 2);
	float Peak = 0.f; bool bFinite = true;
	for (float V : S) { bFinite &= FMath::IsFinite(V); Peak = FMath::Max(Peak, FMath::Abs(V)); }
	TestTrue(TEXT("finite"), bFinite);
	TestTrue(TEXT("no clipping"), Peak <= 0.9f && Peak > 0.8f);
	static const float Cuts[] = { 0, 20, 50, 80, 110, 140, 170, 178 };
	for (int32 C = 0; C < 7; ++C)
	{
		double E = 0.0; const int32 A = int32(Cuts[C] * FPMScore::SampleRate) * 2, B = int32(Cuts[C + 1] * FPMScore::SampleRate) * 2;
		for (int32 I = A; I < B; ++I) { E += double(S[I]) * S[I]; }
		TestTrue(FString::Printf(TEXT("chapter %d is audible"), C + 1), FMath::Sqrt(E / (B - A)) > 0.01);
	}
	return true;
}
#endif
