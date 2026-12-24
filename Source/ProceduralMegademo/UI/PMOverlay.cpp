#include "UI/PMOverlay.h"
#include "HAL/FileManager.h"
#include "Core/PMDirector.h"
#include "Scenes/Generation.h"
#include "Audio/PMAudio.h"
#include "DynamicRHI.h"
#include "DynamicResolutionState.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformMisc.h"
#include "Misc/App.h"
#include "Misc/EngineVersion.h"
#include "RHI.h"
#include "RHIStats.h"
#include "RHIStrings.h"
#include "UnrealClient.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "RenderTimer.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
const FLinearColor Ink(0.90f, 0.97f, 1.f);
const FLinearColor Soft(0.55f, 0.72f, 0.80f);
const FLinearColor Accent(0.16f, 0.72f, 0.86f);
const FLinearColor Panel(0.004f, 0.018f, 0.028f, 0.80f);

FSlateFontInfo Face(const ANSICHAR* Style, int32 Size) { return FCoreStyle::GetDefaultFontStyle(Style, Size); }
const FSlateBrush* White() { return FCoreStyle::Get().GetBrush("WhiteBrush"); }

const TCHAR* ChapterName(EPMChapter C)
{
	static const TCHAR* Names[] = { TEXT("起源"), TEXT("創生"), TEXT("生命"), TEXT("文明"), TEXT("崩壊"), TEXT("超越"), TEXT("帰還") };
	return Names[int32(C)];
}

/** The whole demo as a strip: click or drag to seek. Unfinished chapters are visibly closed. */
class SPMTimeline : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPMTimeline) {}
		SLATE_ARGUMENT(TWeakObjectPtr<APMDirector>, Director)
		SLATE_ARGUMENT(TFunction<void()>, OnTouched)
	SLATE_END_ARGS()
	void Construct(const FArguments& Args) { Director = Args._Director; OnTouched = Args._OnTouched; SetCursor(EMouseCursor::Hand); }
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(600, 40); }

	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool) const override
	{
		const float W = G.GetLocalSize().X, Y = 27.f;
		const float Alpha = Style.GetColorAndOpacityTint().A;
		const double Now = Director.IsValid() ? Director->Clock.GetTime() : 0.0;
		auto Box = [&](float X, float Top, float Width, float Height, FLinearColor C, int32 L)
		{
			C.A *= Alpha;
			FSlateDrawElement::MakeBox(Out, Layer + L, G.ToPaintGeometry(FVector2f(Width, Height), FSlateLayoutTransform(FVector2f(X, Top))), White(), ESlateDrawEffect::None, C);
		};
		if (Director.IsValid() && Director->bGeneration)
		{
			static const TCHAR* Names[] = { TEXT("断面曲線"), TEXT("ワイヤーフレーム"), TEXT("メッシュ"), TEXT("マテリアル"), TEXT("アニメーション") };
			const double T = Director->GetGenerationTime(); const float K = W / FPMGeneration::Length;
			for (int32 I = 0; I < FPMGeneration::Stages; ++I)
			{
				const float X0 = K * FPMGeneration::Starts()[I] + 1.f, X1 = K * FPMGeneration::Starts()[I + 1] - 1.f, Fill = FMath::Clamp<float>(K * T, X0, X1) - X0; const bool bNow = FPMGeneration::StageAt(T) == I;
				Box(X0, Y, X1 - X0, 5.f, FLinearColor(0.30f, 0.50f, 0.58f, 0.75f), 0);
				if (Fill > 0.f) { Box(X0, Y, Fill, 5.f, FLinearColor(0.95f, 0.55f, 0.20f), 1); }
				FLinearColor Text = bNow ? Ink : Soft; Text.A *= Alpha;
				FSlateDrawElement::MakeText(Out, Layer + 1, G.ToPaintGeometry(FVector2f(X1 - X0, 18.f), FSlateLayoutTransform(FVector2f(X0, 3.f))), FString(Names[I]), Face(bNow ? "Bold" : "Regular", 11), ESlateDrawEffect::None, Text);
			}
			Box(K * T - 2.f, Y - 5.f, 4.f, 15.f, Ink, 2);
			return Layer + 3;
		}
		for (const FPMChapterInfo& C : FDemoClock::Chapters())
		{
			const float X0 = W * C.Start / FDemoClock::Duration + 1.f, X1 = W * C.End / FDemoClock::Duration - 1.f;
			const bool bOpen = APMDirector::IsAvailable(C.Id), bNow = FDemoClock::ChapterAt(Now) == C.Id;
			Box(X0, Y, X1 - X0, 5.f, bOpen ? FLinearColor(0.30f, 0.50f, 0.58f, 0.75f) : FLinearColor(0.2f, 0.25f, 0.28f, 0.30f), 0);
			const float Fill = FMath::Clamp<float>(W * Now / FDemoClock::Duration, X0, X1) - X0;
			if (bOpen && Fill > 0.f) { Box(X0, Y, Fill, 5.f, Accent, 1); }
			FLinearColor Text = bNow ? Ink : Soft;
			Text.A *= Alpha * (bOpen ? 1.f : 0.45f);
			FSlateDrawElement::MakeText(Out, Layer + 1, G.ToPaintGeometry(FVector2f(X1 - X0, 18.f), FSlateLayoutTransform(FVector2f(X0, 3.f))),
				FString(ChapterName(C.Id)), Face(bNow ? "Bold" : "Regular", 11), ESlateDrawEffect::None, Text);
		}
		Box(W * Now / FDemoClock::Duration - 2.f, Y - 5.f, 4.f, 15.f, Ink, 2);
		return Layer + 3;
	}
	virtual FReply OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E) override
	{
		if (E.GetEffectingButton() != EKeys::LeftMouseButton) { return FReply::Unhandled(); }
		SeekTo(G, E);
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	virtual FReply OnMouseMove(const FGeometry& G, const FPointerEvent& E) override
	{
		if (!HasMouseCapture()) { return FReply::Unhandled(); }
		SeekTo(G, E);
		return FReply::Handled();
	}
	virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override
	{
		return HasMouseCapture() ? FReply::Handled().ReleaseMouseCapture() : FReply::Unhandled();
	}
private:
	void SeekTo(const FGeometry& G, const FPointerEvent& E)
	{
		if (OnTouched) { OnTouched(); }
		if (Director.IsValid() && Director->bGeneration) { Director->SeekGeneration(FMath::Clamp(G.AbsoluteToLocal(E.GetScreenSpacePosition()).X / G.GetLocalSize().X, 0.0, 1.0) * FPMGeneration::Length); return; }
		const double T = FMath::Clamp(G.AbsoluteToLocal(E.GetScreenSpacePosition()).X / G.GetLocalSize().X, 0.0, 1.0) * FDemoClock::Duration;
		if (Director.IsValid() && APMDirector::IsAvailable(FDemoClock::ChapterAt(T))) { Director->Clock.Seek(T); }
	}
	TWeakObjectPtr<APMDirector> Director;
	TFunction<void()> OnTouched;
};
}

TSharedRef<SWidget> SPMOverlay::Button(const TCHAR* Id, TAttribute<FText> Label, TFunction<void()> Click, TAttribute<bool> Selected, float Pad, int32 Size)
{
	// Not focusable: Space and the arrow keys must always reach the demo, whatever was clicked last.
	TSharedPtr<SButton> B;
	SAssignNew(B, SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).IsFocusable(false).Cursor(EMouseCursor::Hand)
		.ContentPadding(0).OnClicked_Lambda([this, Click]() { LastActivity = FSlateApplication::Get().GetCurrentTime(); Click(); return FReply::Handled(); });
	const TWeakPtr<SButton> Weak = B;
	B->SetContent(SNew(SBorder).BorderImage(White()).Padding(FMargin(Pad, Pad * 0.55f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
		.BorderBackgroundColor_Lambda([Weak, Selected]()
		{
			const bool bHover = Weak.IsValid() && Weak.Pin()->IsHovered();
			if (Selected.Get()) { return FSlateColor(FLinearColor(0.05f, 0.36f, 0.46f, bHover ? 1.f : 0.9f)); }
			return FSlateColor(bHover ? FLinearColor(0.10f, 0.22f, 0.28f, 0.95f) : FLinearColor(0.02f, 0.06f, 0.085f, 0.85f));
		})
		[ SNew(STextBlock).Text(Label).Font(Face("Regular", Size)).ColorAndOpacity(Ink) ]);
	Named.Add(Id, B);
	return B.ToSharedRef();
}

TSharedRef<SWidget> SPMOverlay::TitleCard()
{
	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor(0, 0.008f, 0.014f, 0.42f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
		.Visibility_Lambda([this]() { return TitleShown > 0.01f ? (bTitle ? EVisibility::SelfHitTestInvisible : EVisibility::HitTestInvisible) : EVisibility::Collapsed; })
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ SNew(STextBlock).Text(FText::FromString(TEXT("BEYOND THE EDITOR"))).Font(Face("Light", 46)).ColorAndOpacity(Ink) ]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 10, 0, 34)[ SNew(STextBlock).Text(FText::FromString(TEXT("すべてコードから生まれた世界"))).Font(Face("Regular", 16)).ColorAndOpacity(Soft) ]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(8)[ Button(TEXT("watch"), FText::FromString(TEXT("映像を観る")), [this]() { bTitle = false; if (Director.IsValid()) { Director->SetGeneration(false); Director->ReturnToDirector(); Director->Clock.Seek(0.0); Director->Clock.SetPaused(false); } }, true, 30.f, 17) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(8)[ Button(TEXT("swim"), FText::FromString(TEXT("自由に泳ぐ")), [this]() { bTitle = false; bHelp = true; if (Director.IsValid()) { Director->EnterFreeCamera(); } }, false, 30.f, 17) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(8)[ Button(TEXT("make"), FText::FromString(TEXT("生成過程を見る")), [this]() { bTitle = false; if (Director.IsValid()) { Director->SetGeneration(true); } }, false, 30.f, 17) ]
			]
		];
}

TSharedRef<SWidget> SPMOverlay::LoadingCard()
{
	auto Warming = [this]() { return Director.IsValid() && Director->IsWarming(); };
	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor(0.0015f, 0.004f, 0.007f, 1.f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
		.Visibility_Lambda([Warming]() { return Warming() ? EVisibility::Visible : EVisibility::Collapsed; })
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ SNew(STextBlock).Text(FText::FromString(TEXT("BEYOND THE EDITOR"))).Font(Face("Light", 46)).ColorAndOpacity(Ink) ]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 10, 0, 40)[ SNew(STextBlock).Text(FText::FromString(TEXT("世界を準備しています"))).Font(Face("Regular", 16)).ColorAndOpacity(Soft) ]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(SBox).WidthOverride(420).HeightOverride(3)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()[ SNew(SImage).Image(White()).ColorAndOpacity(FLinearColor(0.10f, 0.18f, 0.22f)) ]
					+ SOverlay::Slot().HAlign(HAlign_Left)[ SNew(SBox).WidthOverride_Lambda([this]() { return FOptionalSize(420.f * (Director.IsValid() ? Director->GetWarmth() : 0.f)); })[ SNew(SImage).Image(White()).ColorAndOpacity(Accent) ] ]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 28, 0, 0)[ SNew(STextBlock).Text(FText::FromString(TEXT("初回の起動だけ、数分かかることがあります"))).Font(Face("Regular", 12)).ColorAndOpacity(Soft) ]
		];
}

TSharedRef<SWidget> SPMOverlay::GenerationPanel()
{
	static const TCHAR* const Names[] = { TEXT("クジラ"), TEXT("高層ビル"), TEXT("旗艦"), TEXT("門") };
	static const TCHAR* const Ids[] = { TEXT("gen0"), TEXT("gen1"), TEXT("gen2"), TEXT("gen3") };
	auto Part = [this](bool bTitleLine)
	{
		FString Head, Body;
		if (Director.IsValid() && Director->GetActiveScene()) { Director->GetActiveScene()->Caption().Split(TEXT("\n"), &Head, &Body); }
		return FText::FromString(bTitleLine ? Head : Body);
	};
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	for (int32 I = 0; I < FPMGeneration::Kinds; ++I)
	{
		Row->AddSlot().AutoWidth().Padding(0, 0, 4, 0)[ Button(Ids[I], FText::FromString(Names[I]), [this, I]() { if (Director.IsValid()) { Director->SetGenerationKind(I); } }, TAttribute<bool>::CreateLambda([this, I]() { return Director.IsValid() && Director->GetGenerationKind() == I; }), 11.f, 12) ];
	}
	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor(0.004f, 0.018f, 0.028f, 0.62f)).Padding(FMargin(24, 18))
		.Visibility_Lambda([this]() { return Director.IsValid() && Director->bGeneration && Director->bShowHud && !Director->bTechnical && !Director->IsWarming() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Font(Face("Bold", 11)).ColorAndOpacity(FLinearColor(0.95f, 0.55f, 0.20f)).Text_Lambda([this]() { return FText::FromString(FString::Printf(TEXT("生成過程  %d / %d"), FPMGeneration::StageAt(Director.IsValid() ? Director->GetGenerationTime() : 0.0) + 1, int32(FPMGeneration::Stages))); }) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 8)[ SNew(STextBlock).Font(Face("Regular", 28)).ColorAndOpacity(Ink).Text_Lambda([Part]() { return Part(true); }) ]
			+ SVerticalBox::Slot().AutoHeight()[ SNew(SBox).MinDesiredHeight(68)[ SNew(STextBlock).Font(Face("Regular", 13)).ColorAndOpacity(Soft).LineHeightPercentage(1.25f).Text_Lambda([Part]() { return Part(false); }) ] ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 0)[ Row ]
		];
}

TSharedRef<SWidget> SPMOverlay::HelpPanel()
{
	static const TCHAR* const Rows[][2] = {
		{ TEXT("W A S D"), TEXT("移動") }, { TEXT("Q / E"), TEXT("下降 / 上昇") }, { TEXT("右ドラッグ"), TEXT("見回す") },
		{ TEXT("ホイール"), TEXT("移動の速さ") }, { TEXT("Shift"), TEXT("加速") }, { TEXT("C / R"), TEXT("視点の切り替え / 自動カメラへ戻る") },
		{ TEXT("Space"), TEXT("停止・再生") }, { TEXT("F"), TEXT("スロー") }, { TEXT("← →"), TEXT("5秒移動") }, { TEXT("1 - 7"), TEXT("章(生成過程では段階)を選ぶ") }, { TEXT("G"), TEXT("生成過程 / 映像へ戻る") },
		{ TEXT("H"), TEXT("画面表示を隠す") }, { TEXT("T"), TEXT("環境・構成") }, { TEXT("M"), TEXT("音の入 / 切") }, { TEXT("F11"), TEXT("全画面の切り替え") }, { TEXT("Esc"), TEXT("終了") } };
	TSharedRef<SGridPanel> Grid = SNew(SGridPanel);
	for (int32 I = 0; I < UE_ARRAY_COUNT(Rows); ++I)
	{
		Grid->AddSlot(0, I).Padding(0, 4, 26, 4)[ SNew(STextBlock).Text(FText::FromString(Rows[I][0])).Font(Face("Bold", 12)).ColorAndOpacity(Ink) ];
		Grid->AddSlot(1, I).Padding(0, 4)[ SNew(STextBlock).Text(FText::FromString(Rows[I][1])).Font(Face("Regular", 12)).ColorAndOpacity(Soft) ];
	}
	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Panel).Padding(FMargin(26, 20))
		.Visibility_Lambda([this]() { return bHelp ? EVisibility::Visible : EVisibility::Collapsed; })
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[ SNew(STextBlock).Text(FText::FromString(TEXT("操作"))).Font(Face("Bold", 15)).ColorAndOpacity(Ink) ]
			+ SVerticalBox::Slot().AutoHeight()[ Grid ]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, 14, 0, 0)[ Button(TEXT("closehelp"), FText::FromString(TEXT("閉じる")), [this]() { bHelp = false; }) ]
		];
}

namespace
{
int32 CVar(const TCHAR* Name) { const IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name); return V ? V->GetInt() : 0; }
const TCHAR* OnOff(bool b) { return b ? TEXT("入") : TEXT("切"); }

/** Facts that cannot change while the app runs. */
const FString& BuildText()
{
	static const FString Text = []()
	{
		FString Os, OsSub;
		FPlatformMisc::GetOSVersions(Os, OsSub);
		FTextureMemoryStats Vram; RHIGetTextureMemoryStats(Vram);
		const FPlatformMemoryConstants& Ram = FPlatformMemory::GetConstants();
		return FString::Printf(TEXT("エンジン\tUnreal Engine %s\nビルド\t%s / Win64 / %s\nコンパイラ\tMSVC %d.%d\nOS\t%s %s\nCPU\t%s (%d コア / %d スレッド)\nメモリ\t%.1f GB\nGPU\t%s (%.1f GB)\nドライバー\t%s\n描画API\t%s / %s"),
			*FEngineVersion::Current().ToString(EVersionComponent::Patch), LexToString(FApp::GetBuildConfiguration()), *(IFileManager::Get().GetTimeStamp(FPlatformProcess::ExecutablePath()) + (FDateTime::Now() - FDateTime::UtcNow())).ToString(TEXT("%Y-%m-%d %H:%M")), _MSC_VER / 100, _MSC_VER % 100, *Os, *OsSub,
			*FPlatformMisc::GetCPUBrand().TrimStartAndEnd(), FPlatformMisc::NumberOfCores(), FPlatformMisc::NumberOfCoresIncludingHyperthreads(), Ram.TotalPhysical / 1073741824.0,
			*GRHIAdapterName, FMath::Max<int64>(Vram.DedicatedVideoMemory, 0) / 1073741824.0, *GRHIAdapterUserDriverVersion, GDynamicRHI ? GDynamicRHI->GetName() : TEXT("-"), *LexToString(GMaxRHIFeatureLevel));
	}();
	return Text;
}
}

FString SPMOverlay::AppText() const
{
	if (!Director.IsValid()) { return FString(); }
	static const TCHAR* Qualities[] = { TEXT("低"), TEXT("中"), TEXT("高"), TEXT("最高") };
	const FIntPoint Size = GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport ? GEngine->GameViewport->Viewport->GetSizeXY() : FIntPoint::ZeroValue;
	float Fraction = CVar(TEXT("r.ScreenPercentage")) / 100.f;
	const bool bAuto = CVar(TEXT("r.DynamicRes.OperationMode")) == 2;
	if (bAuto && GEngine)
	{
		FDynamicResolutionStateInfos Info;
		GEngine->GetDynamicResolutionCurrentStateInfos(Info);
		const float Now = Info.ResolutionFractionApproximations[GDynamicPrimaryResolutionFraction];
		if (Now > 0.f) { Fraction = Now; }
	}
	return FString::Printf(TEXT("画質\t%s\n出力\t%d x %d\n内部解像度\t%d x %d (%.0f%%、自動調整 %s)\n拡大・AA\tTSR\n間接光\tLumen %s\n影\tVirtual Shadow Maps %s\n形状\tNanite %s\n音楽\tリアルタイム合成 48 kHz %s\nシーン\t%s"),
		Qualities[int32(Director->GetQuality())], Size.X, Size.Y, FMath::RoundToInt(Size.X * Fraction), FMath::RoundToInt(Size.Y * Fraction), Fraction * 100.f, OnOff(bAuto),
		OnOff(CVar(TEXT("r.DynamicGlobalIlluminationMethod")) == 1), OnOff(CVar(TEXT("r.Shadow.Virtual.Enable")) != 0), OnOff(CVar(TEXT("r.Nanite")) != 0),
		OnOff(Director->Audio && !Director->Audio->IsMuted()), Director->GetActiveScene() ? *Director->GetActiveScene()->Stats() : TEXT("-"));
}
FString SPMOverlay::InfoText() const { return BuildText() + TEXT("\n") + AppText(); }

TSharedRef<SWidget> SPMOverlay::FpsBadge()
{
	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor(0.004f, 0.018f, 0.028f, 0.55f)).Padding(FMargin(12, 5)).HAlign(HAlign_Left)
		.Visibility_Lambda([this]() { return Director.IsValid() && Director->bShowHud ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ SNew(STextBlock).Font(Face("Bold", 18)).Text_Lambda([this]() { return FText::FromString(FString::Printf(TEXT("%.0f FPS"), Fps)); })
				.ColorAndOpacity_Lambda([this]() { return FSlateColor(Fps >= 55.f ? FLinearColor(0.35f, 0.95f, 0.55f) : Fps >= 30.f ? FLinearColor(1.f, 0.78f, 0.25f) : FLinearColor(1.f, 0.36f, 0.28f)); }) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 2, 0, 0)[ SNew(STextBlock).Font(Face("Regular", 11)).ColorAndOpacity(Soft)
				.Text_Lambda([this]() { return FText::FromString(FString::Printf(TEXT("%.1f ms   下位1%% %.0f"), 1000.f / FMath::Max(Fps, 0.1f), LowFps)); }) ]
		];
}

TSharedRef<SWidget> SPMOverlay::TechnicalPanel()
{
	auto Head = [](const TCHAR* S) { return SNew(STextBlock).Font(Face("Bold", 12)).ColorAndOpacity(Accent).Text(FText::FromString(S)); };
	auto Body = [](TAttribute<FText> T) { return SNew(STextBlock).Font(Face("Mono", 10)).ColorAndOpacity(Ink).LineHeightPercentage(1.25f).Text(T); };
	// The engine font is proportional across scripts, so keys and values need real columns to line up.
	auto Table = [Body](TFunction<FString()> Source)
	{
		auto Column = [Source](bool bValue)
		{
			TArray<FString> Lines; Source().ParseIntoArrayLines(Lines);
			FString Out;
			for (const FString& L : Lines) { FString K, V; L.Split(TEXT("\t"), &K, &V); Out += (Out.IsEmpty() ? TEXT("") : TEXT("\n")) + (bValue ? V : K); }
			return FText::FromString(Out);
		};
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 18, 0)[ Body(TAttribute<FText>::CreateLambda([Column]() { return Column(false); })) ]
			+ SHorizontalBox::Slot().AutoWidth()[ Body(TAttribute<FText>::CreateLambda([Column]() { return Column(true); })) ];
	};
	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Panel).Padding(FMargin(18, 12))
		.Visibility_Lambda([this]() { return Director.IsValid() && Director->bTechnical && Director->bShowHud ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Head(TEXT("負荷")) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 10)[ Body(TAttribute<FText>::CreateLambda([]()
			{
				return FText::FromString(FString::Printf(TEXT("GPU %.1f ms   描画 %.1f ms   処理 %.1f ms   使用メモリ %.1f GB"), FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()),
					FPlatformTime::ToMilliseconds(GRenderThreadTime), FPlatformTime::ToMilliseconds(GGameThreadTime), FPlatformMemory::GetStats().UsedPhysical / 1073741824.0));
			})) ]
			+ SVerticalBox::Slot().AutoHeight()[ Head(TEXT("ビルド環境")) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 10)[ Table([]() { return BuildText(); }) ]
			+ SVerticalBox::Slot().AutoHeight()[ Head(TEXT("アプリの構成")) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[ Table([this]() { return AppText(); }) ]
		];
}

TSharedRef<SWidget> SPMOverlay::Transport()
{
	auto Free = [this]() { return Director.IsValid() && Director->bFreeCamera; };
	auto Text = [](const TCHAR* S) { return FText::FromString(S); };
	TSharedPtr<SPMTimeline> Line;
	TSharedRef<SWidget> Bar = SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Panel).Padding(FMargin(28, 12, 28, 16))
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ SAssignNew(Line, SPMTimeline).Director(Director).OnTouched([this]() { Touch(); }) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).MinDesiredWidth(84)[ Button(TEXT("play"), TAttribute<FText>::CreateLambda([this, Text]() { return Text(Director.IsValid() && Director->Clock.IsPaused() ? TEXT("再生") : TEXT("停止")); }),
				[this]() { if (Director.IsValid()) { Director->Clock.SetPaused(!Director->Clock.IsPaused()); } }) ] ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0)[ Button(TEXT("slow"), Text(TEXT("スロー")), [this]() { if (Director.IsValid()) { Director->Clock.SetRate(Director->Clock.GetRate() < 1.0 ? 1.0 : 0.25); } },
				TAttribute<bool>::CreateLambda([this]() { return Director.IsValid() && Director->Clock.GetRate() < 1.0; })) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0)[ SNew(STextBlock).Font(Face("Regular", 13)).ColorAndOpacity(Soft).Text_Lambda([this]()
			{
				if (Director.IsValid() && Director->bGeneration) { return FText::FromString(FString::Printf(TEXT("0:%02d / 0:30"), int32(Director->GetGenerationTime()))); }
				const int32 T = Director.IsValid() ? int32(Director->Clock.GetTime()) : 0;
				return FText::FromString(FString::Printf(TEXT("%d:%02d / 3:00"), T / 60, T % 60));
			}) ]
			+ SHorizontalBox::Slot().FillWidth(1)[ SNew(SBox) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0)[ SNew(STextBlock).Font(Face("Regular", 12)).ColorAndOpacity(Soft)
				.Text_Lambda([this, Free]() { return Free() ? FText::FromString(FString::Printf(TEXT("移動速度 %.1f m/s"), Director->GetFlySpeed() / 100.f)) : FText::GetEmpty(); }) ]
			+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("director"), Text(TEXT("自動カメラ")), [this]() { if (Director.IsValid()) { Director->ReturnToDirector(); } }, TAttribute<bool>::CreateLambda([Free]() { return !Free(); })) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2, 0, 14, 0)[ Button(TEXT("free"), Text(TEXT("自由視点")), [this]() { if (Director.IsValid()) { Director->EnterFreeCamera(); } }, TAttribute<bool>::CreateLambda(Free)) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 14, 0)[ Button(TEXT("generation"), Text(TEXT("生成過程")), [this]() { if (Director.IsValid()) { Director->SetGeneration(!Director->bGeneration); } }, TAttribute<bool>::CreateLambda([this]() { return Director.IsValid() && Director->bGeneration; })) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[ Button(TEXT("sound"), TAttribute<FText>::CreateLambda([this]()
			{
				const bool bOff = !Director.IsValid() || !Director->Audio || Director->Audio->IsMuted();
				return FText::FromString(bOff ? TEXT("音: 切") : TEXT("音: 入"));
			}), [this]() { if (Director.IsValid() && Director->Audio) { Director->Audio->SetMuted(!Director->Audio->IsMuted()); } }) ]
			+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("quality"), TAttribute<FText>::CreateLambda([this]()
			{
				static const TCHAR* Names[] = { TEXT("画質: 低"), TEXT("画質: 中"), TEXT("画質: 高"), TEXT("画質: 最高") };
				return FText::FromString(Names[Director.IsValid() ? int32(Director->GetQuality()) : 2]);
			}), [this]() { if (Director.IsValid()) { Director->SetQuality(EPMQuality((int32(Director->GetQuality()) + 1) % 4)); } }) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0)[ Button(TEXT("technical"), Text(TEXT("環境・構成")), [this]() { if (Director.IsValid()) { Director->bTechnical = !Director->bTechnical; } }, TAttribute<bool>::CreateLambda([this]() { return Director.IsValid() && Director->bTechnical; })) ]
			+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("help"), Text(TEXT("操作")), [this]() { bHelp = !bHelp; }, TAttribute<bool>::CreateLambda([this]() { return bHelp; })) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(14, 0, 6, 0)[ Button(TEXT("fullscreen"), Text(TEXT("全画面")), []() { APMDirector::ToggleFullscreen(); }) ]
			+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("quit"), Text(TEXT("終了")), []() { FPlatformMisc::RequestExit(false); }) ]
		]
	];
	Named.Add(TEXT("timeline"), Line);
	return Bar;
}

void SPMOverlay::Touch() { LastActivity = FSlateApplication::Get().GetCurrentTime(); }

void SPMOverlay::Construct(const FArguments& Args)
{
	Director = Args._Director;
	LastActivity = FSlateApplication::Get().GetCurrentTime();
	SetVisibility(EVisibility::SelfHitTestInvisible);
	const auto Fade = [this]() { return FLinearColor(1, 1, 1, Shown); };
	const auto Vis = [this]() { return Shown > 0.02f && Director.IsValid() && Director->bShowHud ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; };
	ChildSlot
	[
		SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot()[ SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("NoBorder")).Padding(0).Visibility(EVisibility::SelfHitTestInvisible).ColorAndOpacity_Lambda([this]() { return FLinearColor(1, 1, 1, TitleShown); })[ TitleCard() ] ]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(20, 0)[ GenerationPanel() ]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(28)[ HelpPanel() ]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(20)
		[
			SNew(SVerticalBox).Visibility(EVisibility::HitTestInvisible)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[ FpsBadge() ]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 8, 0, 0)[ TechnicalPanel() ]
		]
		+ SOverlay::Slot().VAlign(VAlign_Bottom)[ SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("NoBorder")).Padding(0).ColorAndOpacity_Lambda(Fade).Visibility_Lambda(Vis)[ Transport() ] ]
		+ SOverlay::Slot()[ LoadingCard() ]
	];
}

void SPMOverlay::Tick(const FGeometry& Geometry, const double Now, const float DeltaSeconds)
{
	SCompoundWidget::Tick(Geometry, Now, DeltaSeconds);
	const double Real = FPlatformTime::Seconds();
	if (LastFrame > 0.0) { Frames.Add(float(Real - LastFrame)); }
	LastFrame = Real;
	if (Real - LastFps > 0.5 && Frames.Num())
	{
		// Average of the last half second; the 1% low covers the last 300 frames.
		float Sum = 0.f; int32 N = 0;
		for (int32 I = Frames.Num() - 1; I >= 0 && Sum < 0.5f; --I, ++N) { Sum += Frames[I]; }
		Fps = N / Sum;
		if (Frames.Num() > 300) { Frames.RemoveAt(0, Frames.Num() - 300); }
		TArray<float> Sorted = Frames; Sorted.Sort(TGreater<float>());
		const int32 Worst = FMath::Max(1, Sorted.Num() / 100);
		float Slow = 0.f; for (int32 I = 0; I < Worst; ++I) { Slow += Sorted[I]; }
		LowFps = Worst / Slow;
		LastFps = Real;
	}
	const FVector2f Cursor(FSlateApplication::Get().GetCursorPos());
	if ((Cursor - LastCursor).Size() > 2.f) { LastCursor = Cursor; LastActivity = Now; }
	const bool bBusy = Now - LastActivity < 3.0 || (Director.IsValid() && Director->Clock.IsPaused());
	Shown = FMath::FInterpConstantTo(Shown, bBusy && !bTitle ? 1.f : 0.f, DeltaSeconds, 4.f);
	TitleShown = FMath::FInterpConstantTo(TitleShown, bTitle ? 1.f : 0.f, DeltaSeconds, 2.f);
}
