#pragma once
#include "CoreMinimal.h"

enum class EPMChapter : uint8 { Origin, Genesis, Life, Civilization, Collapse, Beyond, Return, Count };

struct FPMChapterInfo
{
	EPMChapter Id;
	const TCHAR* Name;
	double Start;
	double End;
};

/** The single source of time. Everything on screen and in the mix is a function of GetTime(). */
class PROCEDURALMEGADEMO_API FDemoClock
{
public:
	static constexpr double Duration = 180.0;
	static constexpr double BPM = 96.0;
	static constexpr double BeatsPerBar = 4.0;

	static TConstArrayView<FPMChapterInfo> Chapters();
	static EPMChapter ChapterAt(double Time);
	static double SecondsPerBar() { return 60.0 / BPM * BeatsPerBar; }

	void Tick(double DeltaSeconds);
	void Seek(double NewTime);
	void SeekChapter(EPMChapter Chapter);
	void SetPaused(bool bInPaused) { bPaused = bInPaused; }
	void SetRate(double InRate) { Rate = FMath::Clamp(InRate, 0.0, 8.0); }

	double GetTime() const { return Time; }
	double GetRate() const { return Rate; }
	bool IsPaused() const { return bPaused; }
	bool IsFinished() const { return Time >= Duration; }
	EPMChapter GetChapter() const { return ChapterAt(Time); }
	/** Increases on every seek so that stateful systems know they must rebuild. */
	uint32 GetSeekSerial() const { return SeekSerial; }

private:
	double Time = 0.0;
	double Rate = 1.0;
	uint32 SeekSerial = 0;
	bool bPaused = false;
};
