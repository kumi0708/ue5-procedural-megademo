#include "Core/DemoClock.h"

TConstArrayView<FPMChapterInfo> FDemoClock::Chapters()
{
	static const FPMChapterInfo Table[] = {
		{ EPMChapter::Origin,       TEXT("Origin"),         0.0,  20.0 },
		{ EPMChapter::Genesis,      TEXT("Genesis"),       20.0,  50.0 },
		{ EPMChapter::Life,         TEXT("Life"),          50.0,  80.0 },
		{ EPMChapter::Civilization, TEXT("Civilization"),  80.0, 110.0 },
		{ EPMChapter::Collapse,     TEXT("Collapse"),     110.0, 140.0 },
		{ EPMChapter::Beyond,       TEXT("Beyond"),       140.0, 170.0 },
		{ EPMChapter::Return,       TEXT("Return"),       170.0, 180.0 },
	};
	return Table;
}

EPMChapter FDemoClock::ChapterAt(double T)
{
	for (const FPMChapterInfo& C : Chapters())
	{
		if (T < C.End) { return C.Id; }
	}
	return EPMChapter::Return;
}

void FDemoClock::Tick(double DeltaSeconds)
{
	if (!bPaused)
	{
		Time = FMath::Clamp(Time + FMath::Max(0.0, DeltaSeconds) * Rate, 0.0, Duration);
	}
}

void FDemoClock::Seek(double NewTime)
{
	Time = FMath::IsFinite(NewTime) ? FMath::Clamp(NewTime, 0.0, Duration) : 0.0;
	++SeekSerial;
}

void FDemoClock::SeekChapter(EPMChapter Chapter)
{
	Seek(Chapters()[FMath::Clamp(int32(Chapter), 0, int32(EPMChapter::Count) - 1)].Start);
}
