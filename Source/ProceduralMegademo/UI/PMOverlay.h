#pragma once
#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class APMDirector;

/** Player-facing interface: title card, transport bar, camera switch, help and technical panel. */
class SPMOverlay : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPMOverlay) {}
		SLATE_ARGUMENT(TWeakObjectPtr<APMDirector>, Director)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual void Tick(const FGeometry& Geometry, const double Now, const float DeltaSeconds) override;
	void ToggleHelp() { bHelp = !bHelp; }
	void DismissTitle() { bTitle = false; }
	/** Any deliberate input keeps the controls on screen for a few more seconds. */
	void Touch();
	bool IsHelpOpen() const { return bHelp; }
	float GetShown() const { return Shown; }
	float GetFps() const { return Fps; }
	FString InfoText() const;
	/** Named controls, for the self test. */
	TSharedPtr<SWidget> Find(const FString& Id) const { const TWeakPtr<SWidget>* W = Named.Find(Id); return W ? W->Pin() : nullptr; }

private:
	TSharedRef<SWidget> Button(const TCHAR* Id, TAttribute<FText> Label, TFunction<void()> Click, TAttribute<bool> Selected = false, float Pad = 14.f, int32 Size = 13);
	TSharedRef<SWidget> TitleCard();
	TSharedRef<SWidget> HelpPanel();
	TSharedRef<SWidget> LoadingCard();
	TSharedRef<SWidget> GenerationPanel();
	TSharedRef<SWidget> TechnicalPanel();
	TSharedRef<SWidget> FpsBadge();
	FString AppText() const;
	TSharedRef<SWidget> Transport();

	TMap<FString, TWeakPtr<SWidget>> Named;
	TWeakObjectPtr<APMDirector> Director;
	FVector2f LastCursor = FVector2f::ZeroVector;
	double LastActivity = 0.0, LastFrame = 0.0, LastFps = 0.0;
	TArray<float> Frames;
	float Fps = 0.f, LowFps = 0.f;
	float Shown = 1.f;
	float TitleShown = 1.f;
	bool bTitle = true;
	bool bHelp = false;
};
