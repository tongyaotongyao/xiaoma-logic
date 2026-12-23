#include "XiaomaHUDWidget.h"

#include "XiaomaGameMode.h"
#include "XiaomaPalette.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/BackgroundBlur.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/NativeWidgetHost.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/Slider.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WrapBox.h"
#include "Fonts/CompositeFont.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

namespace
{
const FLinearColor Paper(FColor(255, 243, 210));
const FLinearColor Ink(FColor(43, 49, 28));
const FLinearColor Muted(FColor(230, 223, 190));
const FLinearColor Gold(FColor(255, 223, 156));
const FLinearColor GlassTint(FColor(40, 51, 29, 196));
const FLinearColor GlassRim(FColor(242, 220, 170, 213));
const FLinearColor TextShadow(FColor(20, 26, 14, 216));

class SGoldDivider : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SGoldDivider) {}
    SLATE_END_ARGS()

    void Construct(const FArguments&) {}

private:
    FVector2D ComputeDesiredSize(float) const override { return FVector2D(0.f, 2.f); }

    int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const override
    {
        const float Width = Geometry.GetLocalSize().X;
        FSlateDrawElement::MakeGradient(Elements, Layer, Geometry.ToPaintGeometry(), {
            FSlateGradientStop(FVector2f(0.f, 0.f), FLinearColor(Gold.R, Gold.G, Gold.B, 0.f)),
            FSlateGradientStop(FVector2f(Width * 0.35f, 0.f), Gold),
            FSlateGradientStop(FVector2f(Width, 0.f), FLinearColor(Gold.R, Gold.G, Gold.B, 0.f))
        }, Orient_Vertical);
        return Layer;
    }
};

void StyleLabel(UTextBlock& Label, int32 Size, const FLinearColor& Colour, bool bLightText = true)
{
    Label.SetFont(XiaomaHudFont(Label.GetFont(), Size));
    Label.SetColorAndOpacity(FSlateColor(Colour));
    if (bLightText)
    {
        Label.SetShadowOffset(FVector2D(0.f, 1.f));
        Label.SetShadowColorAndOpacity(TextShadow);
    }
}

UBorder* MakeKeycap(UWidgetTree& Tree, const FString& Key, float MaxLabelWidth)
{
    UBorder* Cap = Tree.ConstructWidget<UBorder>();
    Cap->SetBrush(FSlateRoundedBoxBrush(FLinearColor(FColor(245, 230, 183)), 5.f,
        FLinearColor(FColor(255, 248, 222)), 1.f));
    Cap->SetPadding(FMargin(6.f, 3.f));
    UTextBlock* Label = Tree.ConstructWidget<UTextBlock>();
    Label->SetText(FText::FromString(Key));
    Label->SetJustification(ETextJustify::Center);
    Label->SetWrapTextAt(MaxLabelWidth);
    Label->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
    StyleLabel(*Label, 14, Ink, false);
    Cap->AddChild(Label);
    return Cap;
}

void StyleButton(UButton& Button, bool bPrimary, bool bSelected = false)
{
    const FLinearColor Normal = bPrimary ? Paper :
        (bSelected ? FLinearColor(FColor(94, 101, 50)) : FLinearColor(FColor(63, 77, 42, 247)));
    const FLinearColor Hover = bPrimary ? FLinearColor(FColor(255, 251, 230)) : FLinearColor(FColor(83, 99, 51));
    const FLinearColor Pressed = bPrimary ? FLinearColor(FColor(235, 211, 152)) : FLinearColor(FColor(48, 61, 30));
    FButtonStyle Style;
    Style.SetNormal(FSlateRoundedBoxBrush(Normal, 11.f, bPrimary || bSelected ? Gold : GlassRim,
        bPrimary || bSelected ? 1.5f : 1.f));
    Style.SetHovered(FSlateRoundedBoxBrush(Hover, 11.f, Paper, 2.f));
    Style.SetPressed(FSlateRoundedBoxBrush(Pressed, 11.f, Gold, 1.5f));
    Style.SetDisabled(FSlateRoundedBoxBrush(FLinearColor(FColor(54, 66, 36)), 11.f,
        FLinearColor(FColor(156, 152, 109)), 1.f));
    Style.SetNormalPadding(FMargin(10.f, 7.f));
    Style.SetPressedPadding(FMargin(10.f, 8.f, 10.f, 6.f));
    Button.SetStyle(Style);
}
}

FSlateFontInfo XiaomaHudFont(const FSlateFontInfo& DefaultFont, int32 Size)
{
#if PLATFORM_WINDOWS
    static const TSharedPtr<const FCompositeFont> SerifFont = [&DefaultFont]() -> TSharedPtr<const FCompositeFont>
    {
        const FString Path = FPlatformMisc::GetEnvironmentVariable(TEXT("WINDIR")) / TEXT("Fonts/simsun.ttc");
        if (!FPaths::FileExists(Path))
        {
            return nullptr;
        }
        auto Font = MakeShared<FCompositeFont>(NAME_None, Path, EFontHinting::Default, EFontLoadingPolicy::Stream);
        if (const FCompositeFont* Fallback = DefaultFont.GetCompositeFont())
        {
            Font->FallbackTypeface.Typeface = Fallback->DefaultTypeface;
        }
        return Font;
    }();
    if (SerifFont.IsValid())
    {
        return FSlateFontInfo(SerifFont, Size);
    }
#endif
    FSlateFontInfo Font = DefaultFont;
    Font.Size = Size;
    if (Size >= 24)
    {
        Font.TypefaceFontName = TEXT("Bold");
    }
    return Font;
}

void UXiaomaHUDWidget::SetGame(AXiaomaGameMode* InGame)
{
    Game = InGame;
}

void UXiaomaLevelButton::BindLevel()
{
    OnClicked.AddDynamic(this, &UXiaomaLevelButton::OnLevelClicked);
}

void UXiaomaLevelButton::OnLevelClicked()
{
    if (OwnerWidget.IsValid())
    {
        OwnerWidget->SelectLevel(LevelNumber);
    }
}

void UXiaomaHUDWidget::NativeConstruct()
{
    Super::NativeConstruct();
    Refresh();
}

void UXiaomaHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);

    // 按钮悬停/按压弹性缩放
    for (const TWeakObjectPtr<UButton>& BtnPtr : AnimatedButtons)
    {
        UButton* Btn = BtnPtr.Get();
        if (!Btn) continue;
        const float Target = Btn->IsPressed() ? 0.95f : (Btn->IsHovered() ? 1.045f : 1.0f);
        const float Cur = Btn->GetRenderTransform().Scale.X;
        const float Next = FMath::FInterpTo(Cur, Target, InDeltaTime, 16.f);
        Btn->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
        Btn->SetRenderScale(FVector2D(Next, Next));
    }

    // 局内步数/连胜/好感数值跳动
    if (StatsPulseTime > 0.f)
    {
        StatsPulseTime = FMath::Max(0.f, StatsPulseTime - InDeltaTime);
        const float S = 1.f + 0.16f * FMath::Sin((StatsPulseTime / 0.28f) * PI);
        if (StepsLabel.IsValid())
        {
            StepsLabel->SetRenderTransformPivot(FVector2D(0.f, 0.5f));
            StepsLabel->SetRenderScale(FVector2D(S, S));
        }
        if (StreakLabel.IsValid())
        {
            StreakLabel->SetRenderTransformPivot(FVector2D(0.f, 0.5f));
            StreakLabel->SetRenderScale(FVector2D(S, S));
        }
    }

    // 过关星级逐颗弹性弹出 + 音效
    if (WonStarTexts.Num() == 3 && !bWonStarsInstant)
    {
        WonStarElapsed += InDeltaTime;
        for (int32 i = 0; i < 3; ++i)
        {
            UTextBlock* Star = WonStarTexts[i].Get();
            if (!Star) continue;
            const float StartT = 0.15f + i * 0.28f;
            const float T = FMath::Clamp((WonStarElapsed - StartT) / 0.26f, 0.f, 1.f);
            if (T > 0.f && i >= WonPoppedStars)
            {
                WonPoppedStars = i + 1;
                if (i < WonEarnedStars && Game.IsValid())
                {
                    Game->PlaySFX(TEXT("SFX_StarPop"), false);
                }
            }
            const float Overshoot = T <= 0.f ? 0.01f : (1.f + 0.26f * FMath::Sin(T * PI) * (1.f - T * 0.5f)) * FMath::InterpEaseOut(0.f, 1.f, T, 2.f);
            Star->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
            Star->SetRenderScale(FVector2D(Overshoot, Overshoot));
        }
    }
}

UTextBlock* UXiaomaHUDWidget::AddText(UVerticalBox* Parent, const FString& Text,
    int32 FontSize, FLinearColor Colour)
{
    UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>();
    Label->SetText(FText::FromString(Text));
    StyleLabel(*Label, FontSize, Colour);
    Label->SetAutoWrapText(true);
    UVerticalBoxSlot* BoxSlot = Parent->AddChildToVerticalBox(Label);
    BoxSlot->SetPadding(FMargin(0.f, 4.f));
    return Label;
}

UButton* UXiaomaHUDWidget::AddButton(UVerticalBox* Parent, const FString& Text, bool bPrimary,
    const FString& Key, bool bSelected)
{
    UButton* Button = WidgetTree->ConstructWidget<UButton>();
    StyleButton(*Button, bPrimary, bSelected);
    UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>();
    Label->SetText(FText::FromString(Text));
    Label->SetJustification(ETextJustify::Center);
    StyleLabel(*Label, bPrimary ? 22 : 18, bPrimary ? Ink : Paper, !bPrimary);
    if (Key.IsEmpty())
    {
        Button->AddChild(Label);
    }
    else
    {
        UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
        Row->SetVisibility(ESlateVisibility::HitTestInvisible);
        UHorizontalBoxSlot* CapSlot = Row->AddChildToHorizontalBox(MakeKeycap(*WidgetTree, Key, 52.f));
        CapSlot->SetPadding(FMargin(0.f, 0.f, 7.f, 0.f));
        CapSlot->SetVerticalAlignment(VAlign_Center);
        Label->SetAutoWrapText(true);
        UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(Label);
        LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        LabelSlot->SetVerticalAlignment(VAlign_Center);
        Button->AddChild(Row);
    }
    UVerticalBoxSlot* BoxSlot = Parent->AddChildToVerticalBox(Button);
    BoxSlot->SetPadding(FMargin(0.f, 3.f));
    Button->OnHovered.AddDynamic(this, &UXiaomaHUDWidget::OnUIHoverAudio);
    Button->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnUIClickAudio);
    AnimatedButtons.Add(Button);
    return Button;
}

void UXiaomaHUDWidget::AddVolumeRow(UVerticalBox* Parent, const FString& Title, float Value, int32 ChannelIndex)
{
    UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
    UTextBlock* NameLbl = WidgetTree->ConstructWidget<UTextBlock>();
    NameLbl->SetText(FText::FromString(Title));
    FSlateFontInfo F = NameLbl->GetFont();
    F.Size = 15;
    NameLbl->SetFont(F);
    NameLbl->SetColorAndOpacity(FSlateColor(Paper));
    UHorizontalBoxSlot* NameSlot = Row->AddChildToHorizontalBox(NameLbl);
    NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    NameSlot->SetVerticalAlignment(VAlign_Center);

    USlider* Slider = WidgetTree->ConstructWidget<USlider>();
    Slider->SetMinValue(0.0f);
    Slider->SetMaxValue(1.0f);
    Slider->SetStepSize(0.05f);
    Slider->SetValue(FMath::Clamp(Value, 0.0f, 1.0f));
    Slider->SetSliderBarColor(FLinearColor(FColor(104, 120, 73)));
    Slider->SetSliderHandleColor(Paper);
    UHorizontalBoxSlot* SliderSlot = Row->AddChildToHorizontalBox(Slider);
    SliderSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    SliderSlot->SetPadding(FMargin(8.f, 0.f));
    SliderSlot->SetVerticalAlignment(VAlign_Center);

    UTextBlock* PctLbl = WidgetTree->ConstructWidget<UTextBlock>();
    PctLbl->SetText(FText::FromString(FString::Printf(TEXT("%3d%%"), FMath::RoundToInt(Value * 100.f))));
    PctLbl->SetFont(F);
    PctLbl->SetColorAndOpacity(FSlateColor(Muted));
    UHorizontalBoxSlot* PctSlot = Row->AddChildToHorizontalBox(PctLbl);
    PctSlot->SetVerticalAlignment(VAlign_Center);

    if (ChannelIndex == 0)
    {
        MasterVolLabel = PctLbl;
        Slider->OnValueChanged.AddDynamic(this, &UXiaomaHUDWidget::OnMasterVolChanged);
    }
    else if (ChannelIndex == 1)
    {
        MusicVolLabel = PctLbl;
        Slider->OnValueChanged.AddDynamic(this, &UXiaomaHUDWidget::OnMusicVolChanged);
    }
    else if (ChannelIndex == 2)
    {
        SfxVolLabel = PctLbl;
        Slider->OnValueChanged.AddDynamic(this, &UXiaomaHUDWidget::OnSfxVolChanged);
    }
    else
    {
        AmbientVolLabel = PctLbl;
        Slider->OnValueChanged.AddDynamic(this, &UXiaomaHUDWidget::OnAmbientVolChanged);
    }
    Slider->OnMouseCaptureEnd.AddDynamic(this, &UXiaomaHUDWidget::OnVolumeSliderReleased);

    UVerticalBoxSlot* RowSlot = Parent->AddChildToVerticalBox(Row);
    RowSlot->SetPadding(FMargin(2.f, 3.f));
}

UVerticalBox* UXiaomaHUDWidget::MakePanel(UCanvasPanel* Root,
    const FVector2D& Position, const FVector2D& Size,
    const FVector2D& Anchor, const FVector2D& Alignment)
{
    UOverlay* Glass = WidgetTree->ConstructWidget<UOverlay>();
    Glass->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    auto AddGlassLayer = [Glass](UWidget* Layer)
    {
        UOverlaySlot* Slot = Glass->AddChildToOverlay(Layer);
        Slot->SetHorizontalAlignment(HAlign_Fill);
        Slot->SetVerticalAlignment(VAlign_Fill);
        return Slot;
    };
    auto AddFrame = [&](const FSlateRoundedBoxBrush& Brush, float Inset)
    {
        UBorder* Frame = WidgetTree->ConstructWidget<UBorder>();
        Frame->SetBrush(Brush);
        Frame->SetVisibility(ESlateVisibility::HitTestInvisible);
        AddGlassLayer(Frame)->SetPadding(FMargin(Inset));
        return Frame;
    };
    AddFrame(FSlateRoundedBoxBrush(FLinearColor(FColor(19, 22, 12, 68)), 19.f), 0.f)
        ->SetRenderTranslation(FVector2D(0.f, 4.f));
    AddFrame(FSlateRoundedBoxBrush(FLinearColor::Transparent, 22.f,
        FLinearColor(FColor(255, 221, 149, 22)), 2.f), -4.f);
    AddFrame(FSlateRoundedBoxBrush(FLinearColor::Transparent, 20.f,
        FLinearColor(FColor(255, 225, 163, 49)), 2.f), -2.f);

    // Limit live blur to the larger panels. Compact HUD controls use the tint and rim.
    if (Size.Y >= 160.f && Game.IsValid() && Game->GetActiveQualityPreset() > 0)
    {
        UBackgroundBlur* Blur = WidgetTree->ConstructWidget<UBackgroundBlur>();
        Blur->SetCornerRadius(FVector4(18.f, 18.f, 18.f, 18.f));
        Blur->SetBlurStrength(5.f);
        Blur->SetVisibility(ESlateVisibility::HitTestInvisible);
        AddGlassLayer(Blur);
    }

    UBorder* Border = WidgetTree->ConstructWidget<UBorder>();
    Border->SetBrush(FSlateRoundedBoxBrush(GlassTint, 18.f, GlassRim, 1.25f));
    Border->SetPadding(FMargin(17.f, 12.f));
    Border->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    USizeBox* FrameSize = WidgetTree->ConstructWidget<USizeBox>();
    FrameSize->SetWidthOverride(Size.X);
    FrameSize->SetMinDesiredHeight(Size.Y);
    FrameSize->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    AddGlassLayer(Border);
    AddFrame(FSlateRoundedBoxBrush(FLinearColor::Transparent, 15.f,
        FLinearColor(FColor(255, 242, 199, 43)), 1.f), 3.f);
    FrameSize->AddChild(Glass);
    UCanvasPanelSlot* CanvasSlot = Root->AddChildToCanvas(FrameSize);
    CanvasSlot->SetAnchors(FAnchors(Anchor.X, Anchor.Y));
    CanvasSlot->SetAlignment(Alignment);
    CanvasSlot->SetPosition(Position);
    CanvasSlot->SetAutoSize(true);
    UVerticalBox* Panel = WidgetTree->ConstructWidget<UVerticalBox>();
    Border->AddChild(Panel);
    return Panel;
}

void UXiaomaHUDWidget::BuildMenu(UCanvasPanel* Root)
{
    UVerticalBox* Panel = MakePanel(Root, FVector2D(46.f, 0.f), FVector2D(380.f, 365.f),
        FVector2D(0.f, 0.5f), FVector2D(0.f, 0.5f));
    AddText(Panel, TEXT("小马逻辑"), 44, Paper);
    AddText(Panel, TEXT("在六色棋盘上找出全部小马"), 19, Muted);
    if (Game.IsValid())
    {
        AddText(Panel, FString::Printf(TEXT("已解锁第 %d 关 · 好感度 %d"),
            Game->GetUnlockedLevel(), Game->GetAffection()), 16, Gold);
    }
    // 按钮直接写出要进哪一关：既省掉玩家的猜测，也让「继续到哪」这个行为本身可核对
    const FString PlayLabel = Game.IsValid()
        ? FString::Printf(TEXT("继续游戏（第 %d 关）"), Game->GetContinueLevel())
        : FString(TEXT("继续游戏"));
    AddButton(Panel, PlayLabel, true)->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnPlay);
    AddButton(Panel, TEXT("选择关卡"))->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnLevels);
    AddButton(Panel, TEXT("设置"))->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnSettings);
    AddButton(Panel, TEXT("退出游戏"))->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnQuit);
}

void UXiaomaHUDWidget::BuildLevelSelect(UCanvasPanel* Root)
{
    UVerticalBox* Panel = MakePanel(Root, FVector2D::ZeroVector, FVector2D(540.f, 470.f),
        FVector2D(0.5f), FVector2D(0.5f));
    AddText(Panel, TEXT("选择关卡"), 32, Paper);
    UUniformGridPanel* Grid = WidgetTree->ConstructWidget<UUniformGridPanel>();
    Grid->SetSlotPadding(FMargin(4.f));
    Grid->SetMinDesiredSlotWidth(86.f);
    Grid->SetMinDesiredSlotHeight(48.f);
    UVerticalBoxSlot* GridSlot = Panel->AddChildToVerticalBox(Grid);
    GridSlot->SetPadding(FMargin(0.f, 10.f));
    for (int32 Number = 1; Number <= 25; ++Number)
    {
        UXiaomaLevelButton* Button = WidgetTree->ConstructWidget<UXiaomaLevelButton>();
        Button->LevelNumber = Number;
        Button->OwnerWidget = this;
        Button->SetIsEnabled(Game.IsValid() && Number <= Game->GetUnlockedLevel());
        const bool bUnlocked = Button->GetIsEnabled();
        StyleButton(*Button, bUnlocked);
        const int32 Stars = Game.IsValid() ? Game->GetLevelStars(Number) : 0;
        FString StarStr;
        if (Stars > 0)
        {
            for (int32 s = 0; s < 3; ++s)
            {
                StarStr += (s < Stars) ? TEXT("★") : TEXT("☆");
            }
        }
        UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>();
        Label->SetJustification(ETextJustify::Center);
        FSlateFontInfo F = Label->GetFont();
        F.Size = 15;
        Label->SetFont(F);
        Label->SetText(FText::FromString(StarStr.IsEmpty()
            ? FString::Printf(TEXT("%02d"), Number)
            : FString::Printf(TEXT("%02d %s"), Number, *StarStr)));
        Label->SetColorAndOpacity(FSlateColor(bUnlocked ? Ink : Muted));
        Button->AddChild(Label);
        Button->OnHovered.AddDynamic(this, &UXiaomaHUDWidget::OnUIHoverAudio);
        Button->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnUIClickAudio);
        AnimatedButtons.Add(Button);
        Button->BindLevel();
        Grid->AddChildToUniformGrid(Button, (Number - 1) / 5, (Number - 1) % 5);
    }
    AddButton(Panel, TEXT("返回主菜单"))->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnMenu);
}

void UXiaomaHUDWidget::BuildSettings(UCanvasPanel* Root)
{
    UVerticalBox* Panel = MakePanel(Root, FVector2D::ZeroVector, FVector2D(560.f, 690.f),
        FVector2D(0.5f), FVector2D(0.5f));
    AddText(Panel, TEXT("设置"), 30, Paper);

    const bool bFull = Game.IsValid() && Game->IsFullscreen();
    UHorizontalBox* TopRow = WidgetTree->ConstructWidget<UHorizontalBox>();
    auto AddHalfBtn = [&](const FString& Label, bool bPrimary = false) -> UButton*
    {
        UButton* Btn = WidgetTree->ConstructWidget<UButton>();
        StyleButton(*Btn, bPrimary);
        UTextBlock* Txt = WidgetTree->ConstructWidget<UTextBlock>();
        Txt->SetText(FText::FromString(Label));
        Txt->SetJustification(ETextJustify::Center);
        FSlateFontInfo F = Txt->GetFont();
        F.Size = 16;
        Txt->SetFont(F);
        Txt->SetColorAndOpacity(FSlateColor(bPrimary ? Ink : Paper));
        Btn->AddChild(Txt);
        Btn->OnHovered.AddDynamic(this, &UXiaomaHUDWidget::OnUIHoverAudio);
        Btn->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnUIClickAudio);
        AnimatedButtons.Add(Btn);
        UHorizontalBoxSlot* HSlot = TopRow->AddChildToHorizontalBox(Btn);
        HSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        HSlot->SetPadding(FMargin(4.f, 0.f));
        return Btn;
    };
    AddHalfBtn(bFull ? TEXT("显示：全屏") : TEXT("显示：窗口"))
        ->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnToggleFullscreen);
    AddHalfBtn(Game.IsValid() && Game->IsSoundEnabled() ? TEXT("声音：开") : TEXT("声音：关"))
        ->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnSound);
    const int32 QPreset = Game.IsValid() ? Game->GetQualityPreset() : 2;
    const TCHAR* QLabel = QPreset == 0 ? TEXT("画质：低") : (QPreset == 1 ? TEXT("画质：中") : TEXT("画质：高"));
    AddHalfBtn(QLabel)->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnCycleQualityPreset);
    UVerticalBoxSlot* TopSlot = Panel->AddChildToVerticalBox(TopRow);
    TopSlot->SetPadding(FMargin(0.f, 3.f));

    AddVolumeRow(Panel, TEXT("主音量"), Game.IsValid() ? Game->GetMasterVolume() : 1.0f, 0);
    AddVolumeRow(Panel, TEXT("音乐音量"), Game.IsValid() ? Game->GetMusicVolume() : 0.72f, 1);
    AddVolumeRow(Panel, TEXT("音效音量"), Game.IsValid() ? Game->GetSfxVolume() : 1.0f, 2);
    AddVolumeRow(Panel, TEXT("环境音量"), Game.IsValid() ? Game->GetAmbientVolume() : 0.60f, 3);

    const EXiaomaSummonMode SMode = Game.IsValid() ? Game->GetSummonMode() : EXiaomaSummonMode::HoldWheel;
    const TCHAR* SText = SMode == EXiaomaSummonMode::HoldWheel ? TEXT("召唤方式：长按轮盘（松手确认）")
        : (SMode == EXiaomaSummonMode::ToggleWheel ? TEXT("召唤方式：点击切换轮盘") : TEXT("召唤方式：直接放当前色"));
    AddButton(Panel, SText)->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnCycleSummonMode);

    AddText(Panel, TEXT("键位设置（点击后按键盘修改）"), 15, Gold);
    const EXiaomaBindAction Pending = Game.IsValid() ? Game->GetPendingRebind() : EXiaomaBindAction::None;
    auto KeyLabel = [&](const TCHAR* Label, EXiaomaBindAction Act)
    {
        if (Pending == Act)
        {
            return FString::Printf(TEXT("%s：请按新按键..."), Label);
        }
        const FString KeyStr = Game.IsValid() ? Game->GetKeyForAction(Act).GetDisplayName().ToString() : TEXT("-");
        return FString::Printf(TEXT("%s：%s"), Label, *KeyStr);
    };

    UUniformGridPanel* KeyGrid = WidgetTree->ConstructWidget<UUniformGridPanel>();
    KeyGrid->SetSlotPadding(FMargin(4.f, 3.f));
    auto AddGridBtn = [&](const FString& Label, int32 Row, int32 Col) -> UButton*
    {
        UButton* Btn = WidgetTree->ConstructWidget<UButton>();
        StyleButton(*Btn, false);
        UTextBlock* Txt = WidgetTree->ConstructWidget<UTextBlock>();
        Txt->SetText(FText::FromString(Label));
        Txt->SetJustification(ETextJustify::Center);
        FSlateFontInfo F = Txt->GetFont();
        F.Size = 15;
        Txt->SetFont(F);
        Txt->SetColorAndOpacity(FSlateColor(Paper));
        Btn->AddChild(Txt);
        Btn->OnHovered.AddDynamic(this, &UXiaomaHUDWidget::OnUIHoverAudio);
        Btn->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnUIClickAudio);
        AnimatedButtons.Add(Btn);
        KeyGrid->AddChildToUniformGrid(Btn, Row, Col);
        return Btn;
    };
    AddGridBtn(KeyLabel(TEXT("召唤/交互"), EXiaomaBindAction::Interact), 0, 0)
        ->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnRebindInteract);
    AddGridBtn(KeyLabel(TEXT("排除标记"), EXiaomaBindAction::Mark), 0, 1)
        ->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnRebindMark);
    AddGridBtn(KeyLabel(TEXT("全局视角"), EXiaomaBindAction::Overview), 1, 0)
        ->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnRebindOverview);
    AddGridBtn(KeyLabel(TEXT("提示星"), EXiaomaBindAction::Hint), 1, 1)
        ->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnRebindHint);
    AddGridBtn(KeyLabel(TEXT("撤销一步"), EXiaomaBindAction::Undo), 2, 0)
        ->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnRebindUndo);
    AddGridBtn(TEXT("恢复默认按键"), 2, 1)
        ->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnResetKeys);

    UVerticalBoxSlot* KeySlot = Panel->AddChildToVerticalBox(KeyGrid);
    KeySlot->SetPadding(FMargin(0.f, 2.f, 0.f, 4.f));
    AddButton(Panel, TEXT("返回"), true)->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnCloseSettings);
}

void UXiaomaHUDWidget::BuildGameHUD(UCanvasPanel* Root)
{
    if (!Game.IsValid())
    {
        return;
    }
    const int32 ChestTotal = Game->GetChestCount();
    UVerticalBox* Panel = MakePanel(Root, FVector2D(22.f, 21.f), FVector2D(290.f, ChestTotal > 0 ? 193.f : 166.f),
        FVector2D::ZeroVector, FVector2D::ZeroVector);
    AddText(Panel, FString::Printf(TEXT("第 %02d 关"), Game->GetLevelNumber()), 16, Gold);
    AddText(Panel, TEXT("午后牧场"), 32, Paper);
    UNativeWidgetHost* Divider = WidgetTree->ConstructWidget<UNativeWidgetHost>();
    Divider->SetContent(SNew(SGoldDivider));
    Divider->SetVisibility(ESlateVisibility::HitTestInvisible);
    Panel->AddChildToVerticalBox(Divider)->SetPadding(FMargin(0.f, 1.f, 0.f, 3.f));
    FString Hearts;
    for (int32 Life = 0; Life < Game->GetLives(); ++Life)
    {
        Hearts += TEXT("♥");
    }
    UHorizontalBox* Progress = WidgetTree->ConstructWidget<UHorizontalBox>();
    Panel->AddChildToVerticalBox(Progress)->SetPadding(FMargin(0.f, 2.f));
    UTextBlock* LifeLabel = WidgetTree->ConstructWidget<UTextBlock>();
    LifeLabel->SetText(FText::FromString(Hearts));
    FSlateFontInfo LifeFont = LifeLabel->GetFont();
    LifeFont.Size = 17;
    LifeLabel->SetFont(LifeFont);
    LifeLabel->SetColorAndOpacity(FSlateColor(FLinearColor(FColor(255, 188, 160))));
    LifeLabel->SetShadowOffset(FVector2D(0.f, 1.f));
    LifeLabel->SetShadowColorAndOpacity(TextShadow);
    Progress->AddChildToHorizontalBox(LifeLabel)->SetVerticalAlignment(VAlign_Center);
    UTextBlock* StepText = WidgetTree->ConstructWidget<UTextBlock>();
    StepText->SetText(FText::FromString(FString::Printf(TEXT("步数 %d / %d"), Game->GetStepCount(), Game->GetParSteps())));
    StyleLabel(*StepText, 17, Paper);
    UHorizontalBoxSlot* StepSlot = Progress->AddChildToHorizontalBox(StepText);
    StepSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    StepSlot->SetHorizontalAlignment(HAlign_Right);
    StepSlot->SetVerticalAlignment(VAlign_Center);
    StepsLabel = StepText;
    AddText(Panel, FString::Printf(TEXT("召唤 %d / %d"), Game->GetSummonsRemaining(),
        Game->GetSummonLimit()), 16, Gold);
    UHorizontalBox* Counters = WidgetTree->ConstructWidget<UHorizontalBox>();
    Panel->AddChildToVerticalBox(Counters)->SetPadding(FMargin(0.f, 3.f));
    auto AddCounter = [&](const TCHAR* Name, int32 Value)
    {
        UBorder* Chip = WidgetTree->ConstructWidget<UBorder>();
        Chip->SetBrush(FSlateRoundedBoxBrush(FLinearColor(FColor(69, 82, 45, 224)), 7.f,
            FLinearColor(FColor(244, 225, 176, 110)), 1.f));
        Chip->SetPadding(FMargin(3.f, 0.f));
        UHorizontalBoxSlot* Slot = Counters->AddChildToHorizontalBox(Chip);
        Slot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        Slot->SetPadding(FMargin(2.f, 0.f));
        UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>();
        Chip->AddChild(Content);
        UTextBlock* Counter = AddText(Content, FString::Printf(TEXT("%s %d"), Name, Value), 14, Paper);
        Counter->SetJustification(ETextJustify::Center);
        return Counter;
    };
    AddCounter(TEXT("四叶草"), Game->HasClover() ? 1 : 0);
    AddCounter(TEXT("好感"), Game->GetAffection());
    StreakLabel = AddCounter(TEXT("连胜"), Game->GetWinStreak());
    if (ChestTotal > 0)
    {
        AddText(Panel, FString::Printf(TEXT("宝箱 %d / %d"),
            Game->GetOpenedChestCount(), ChestTotal), 15, Gold);
    }
    if (LastAnimSteps != Game->GetStepCount() || LastAnimAffection != Game->GetAffection() || LastAnimStreak != Game->GetWinStreak())
    {
        if (LastAnimSteps >= 0)
        {
            StatsPulseTime = 0.28f;
        }
        LastAnimSteps = Game->GetStepCount();
        LastAnimAffection = Game->GetAffection();
        LastAnimStreak = Game->GetWinStreak();
    }
    const FString KInteract = Game->GetKeyForAction(EXiaomaBindAction::Interact).GetDisplayName(false).ToString();
    const FString KMark = Game->GetKeyForAction(EXiaomaBindAction::Mark).GetDisplayName(false).ToString();
    const FString KOverview = Game->GetKeyForAction(EXiaomaBindAction::Overview).GetDisplayName(false).ToString();
    const FString KHint = Game->GetKeyForAction(EXiaomaBindAction::Hint).GetDisplayName(false).ToString();
    const FString KUndo = Game->GetKeyForAction(EXiaomaBindAction::Undo).GetDisplayName(false).ToString();

    const FVector2D BottomLeft(0.f, 1.f);
    const FVector2D BottomRight(1.f, 1.f);
    const FVector2D TopRight(1.f, 0.f);
    UVerticalBox* Actions = MakePanel(Root, FVector2D(22.f, -20.f), FVector2D(186.f, 151.f),
        BottomLeft, BottomLeft);
    UButton* UndoButton = AddButton(Actions, TEXT("撤销"), false, KUndo);
    UndoButton->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnUndo);
    UndoButton->SetIsEnabled(Game->CanUndo());
    AddButton(Actions, TEXT("重开"), false, TEXT("R"))->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnRestart);
    AddButton(Actions, FString::Printf(TEXT("提示 × %d"), Game->GetHintTokens()), false, KHint)
        ->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnHint);

    UVerticalBox* Submit = MakePanel(Root, FVector2D(-22.f, -20.f), FVector2D(193.f, 69.f),
        BottomRight, BottomRight);
    AddButton(Submit, TEXT("提交答案"), true)->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnSubmit);

    UVerticalBox* TopActions = MakePanel(Root, FVector2D(-22.f, 21.f), FVector2D(163.f, 110.f),
        TopRight, TopRight);
    AddButton(TopActions, TEXT("暂停"), false, TEXT("Esc"))->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnPause);
    AddButton(TopActions, bShowLegend ? TEXT("收起图鉴") : TEXT("六色图鉴"), false, FString(), bShowLegend)
        ->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnToggleLegend);
    if (bShowLegend)
    {
        const TCHAR* Names[] = {TEXT("蓝色"), TEXT("棕色"), TEXT("粉色"), TEXT("红色"), TEXT("黄色"), TEXT("薄荷色")};
        for (int32 Colour = 0; Colour < UE_ARRAY_COUNT(Names); ++Colour)
        {
            UHorizontalBox* Entry = WidgetTree->ConstructWidget<UHorizontalBox>();
            UBorder* Swatch = WidgetTree->ConstructWidget<UBorder>();
            Swatch->SetBrush(FSlateRoundedBoxBrush(XiaomaPalette::Regions[Colour], 6.f, GlassRim, 1.f));
            Swatch->SetPadding(FMargin(6.f));
            UHorizontalBoxSlot* SwatchSlot = Entry->AddChildToHorizontalBox(Swatch);
            SwatchSlot->SetVerticalAlignment(VAlign_Center);
            SwatchSlot->SetPadding(FMargin(8.f, 0.f, 9.f, 0.f));
            UTextBlock* Name = WidgetTree->ConstructWidget<UTextBlock>();
            Name->SetText(FText::FromString(Names[Colour]));
            StyleLabel(*Name, 16, Paper);
            Entry->AddChildToHorizontalBox(Name)->SetVerticalAlignment(VAlign_Center);
            TopActions->AddChildToVerticalBox(Entry)->SetPadding(FMargin(0.f, 3.f));
        }
    }

    const FVector2D BottomCenter(0.5f, 1.f);
    UVerticalBox* Controls = MakePanel(Root, FVector2D(0.f, -20.f), FVector2D(614.f, 50.f),
        BottomCenter, BottomCenter);
    const FString& Message = Game->GetStatusMessage();
    if (!Message.IsEmpty() && !Message.StartsWith(TEXT("WASD 移动，")))
    {
        AddText(Controls, Message, 15, Gold)->SetJustification(ETextJustify::Center);
    }
    UWrapBox* KeyRow = WidgetTree->ConstructWidget<UWrapBox>();
    KeyRow->SetExplicitWrapSize(true);
    KeyRow->SetWrapSize(580.f);
    KeyRow->SetInnerSlotPadding(FVector2D(16.f, 6.f));
    KeyRow->SetHorizontalAlignment(HAlign_Center);
    KeyRow->SetVisibility(ESlateVisibility::HitTestInvisible);
    Controls->AddChildToVerticalBox(KeyRow);
    auto AddControl = [&](const FString& Key, const TCHAR* Action)
    {
        UHorizontalBox* Group = WidgetTree->ConstructWidget<UHorizontalBox>();
        UHorizontalBoxSlot* CapSlot = Group->AddChildToHorizontalBox(MakeKeycap(*WidgetTree, Key, 140.f));
        CapSlot->SetPadding(FMargin(0.f, 0.f, 6.f, 0.f));
        CapSlot->SetVerticalAlignment(VAlign_Center);
        UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>();
        Label->SetText(FText::FromString(Action));
        StyleLabel(*Label, 16, Paper);
        Group->AddChildToHorizontalBox(Label)->SetVerticalAlignment(VAlign_Center);
        KeyRow->AddChildToWrapBox(Group);
    };
    AddControl(TEXT("WASD"), TEXT("移动"));
    AddControl(KInteract, Game->GetSummonMode() == EXiaomaSummonMode::HoldWheel
        ? TEXT("交互 / 长按召唤") : TEXT("交互 / 召唤"));
    AddControl(KMark, TEXT("标记"));
    AddControl(KOverview, TEXT("全局视角"));
}

void UXiaomaHUDWidget::BuildOverlay(UCanvasPanel* Root,
    const FString& Title, const FString& Detail)
{
    const bool bWon = Game.IsValid() && Game->GetScreen() == EXiaomaScreen::Won;
    UVerticalBox* Panel = MakePanel(Root, FVector2D::ZeroVector,
        FVector2D(448.f, bWon ? 410.f : 350.f),
        FVector2D(0.5f), FVector2D(0.5f));
    AddText(Panel, Title, 34, Paper)->SetJustification(ETextJustify::Center);

    if (bWon)
    {
        WonEarnedStars = Game->GetLastEarnedStars();
        WonPoppedStars = 0;
        WonStarElapsed = 0.f;
        FString ShotOutArg;
        bWonStarsInstant = FParse::Value(FCommandLine::Get(), TEXT("ShotOut="), ShotOutArg) && !ShotOutArg.IsEmpty();
        UHorizontalBox* StarRow = WidgetTree->ConstructWidget<UHorizontalBox>();
        for (int32 i = 0; i < 3; ++i)
        {
            const bool bEarned = (i < WonEarnedStars);
            UTextBlock* Star = WidgetTree->ConstructWidget<UTextBlock>();
            Star->SetText(FText::FromString(bEarned ? TEXT("★") : TEXT("☆")));
            FSlateFontInfo F = Star->GetFont();
            F.Size = 40;
            Star->SetFont(F);
            Star->SetColorAndOpacity(FSlateColor(bEarned ? Gold : Muted));
            Star->SetJustification(ETextJustify::Center);
            if (!bWonStarsInstant)
            {
                Star->SetRenderScale(FVector2D(0.01f, 0.01f));
            }
            UHorizontalBoxSlot* SSlot = StarRow->AddChildToHorizontalBox(Star);
            SSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
            SSlot->SetHorizontalAlignment(HAlign_Center);
            WonStarTexts.Add(Star);
        }
        UVerticalBoxSlot* RowSlot = Panel->AddChildToVerticalBox(StarRow);
        RowSlot->SetPadding(FMargin(24.f, 4.f, 24.f, 8.f));
    }

    AddText(Panel, Detail, 18, Muted)->SetJustification(ETextJustify::Center);
    if (!Game.IsValid())
    {
        return;
    }
    if (Game->GetScreen() == EXiaomaScreen::Paused)
    {
        AddButton(Panel, TEXT("继续"), true)->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnResume);
        AddButton(Panel, TEXT("设置"))->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnSettings);
    }
    if (Game->GetScreen() == EXiaomaScreen::Won)
    {
        AddButton(Panel, TEXT("下一关"), true)->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnNext);
    }
    if (Game->GetScreen() == EXiaomaScreen::Lost)
    {
        AddButton(Panel, TEXT("再试一次"), true)->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnRestart);
    }
    AddButton(Panel, TEXT("选择关卡"))->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnLevels);
    AddButton(Panel, TEXT("主菜单"))->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnMenu);
}

void UXiaomaHUDWidget::Refresh()
{
    if (!WidgetTree || !Game.IsValid())
    {
        return;
    }
    UCanvasPanel* Root = Cast<UCanvasPanel>(WidgetTree->RootWidget);
    if (!Root)
    {
        Root = WidgetTree->ConstructWidget<UCanvasPanel>();
        WidgetTree->RootWidget = Root;
    }
    Root->ClearChildren();
    AnimatedButtons.Reset();
    WonStarTexts.Reset();
    StepsLabel.Reset();
    StreakLabel.Reset();
    switch (Game->GetScreen())
    {
    case EXiaomaScreen::Menu: BuildMenu(Root); break;
    case EXiaomaScreen::LevelSelect: BuildLevelSelect(Root); break;
    case EXiaomaScreen::Settings: BuildSettings(Root); break;
    case EXiaomaScreen::Playing: BuildGameHUD(Root); break;
    case EXiaomaScreen::Paused: BuildOverlay(Root, TEXT("已暂停"), TEXT("休息一下，随时继续。")); break;
    case EXiaomaScreen::Won: BuildOverlay(Root, TEXT("通关！"), Game->GetStatusMessage()); break;
    case EXiaomaScreen::Lost: BuildOverlay(Root, TEXT("再试一次"), Game->GetStatusMessage()); break;
    }
}

void UXiaomaHUDWidget::SelectLevel(int32 Number) { if (Game.IsValid()) Game->StartLevel(Number); }
void UXiaomaHUDWidget::OnPlay() { if (Game.IsValid()) Game->StartLevel(Game->GetContinueLevel()); }
void UXiaomaHUDWidget::OnLevels() { if (Game.IsValid()) Game->ShowLevelSelect(); }
void UXiaomaHUDWidget::OnMenu() { if (Game.IsValid()) Game->ShowMenu(); }
void UXiaomaHUDWidget::OnResume() { if (Game.IsValid()) Game->ResumeGame(); }
void UXiaomaHUDWidget::OnPause() { if (Game.IsValid()) Game->PauseGame(); }
void UXiaomaHUDWidget::OnToggleLegend()
{
    bShowLegend = !bShowLegend;
    Refresh();
}
void UXiaomaHUDWidget::OnUndo() { if (Game.IsValid()) Game->Undo(); }
void UXiaomaHUDWidget::OnRestart() { if (Game.IsValid()) Game->RestartLevel(); }
void UXiaomaHUDWidget::OnHint() { if (Game.IsValid()) Game->UseHint(); }
void UXiaomaHUDWidget::OnSubmit() { if (Game.IsValid()) Game->SubmitAnswer(); }
void UXiaomaHUDWidget::OnNext() { if (Game.IsValid()) Game->NextLevel(); }
void UXiaomaHUDWidget::OnSettings() { if (Game.IsValid()) Game->ShowSettings(); }
void UXiaomaHUDWidget::OnCloseSettings() { if (Game.IsValid()) Game->CloseSettings(); }
void UXiaomaHUDWidget::OnToggleFullscreen() { if (Game.IsValid()) Game->ToggleFullscreen(); }
void UXiaomaHUDWidget::OnCycleSummonMode() { if (Game.IsValid()) Game->CycleSummonMode(); }
void UXiaomaHUDWidget::OnCycleQualityPreset() { if (Game.IsValid()) Game->CycleQualityPreset(); }
void UXiaomaHUDWidget::OnRebindInteract() { if (Game.IsValid()) Game->StartRebind(EXiaomaBindAction::Interact); }
void UXiaomaHUDWidget::OnRebindMark() { if (Game.IsValid()) Game->StartRebind(EXiaomaBindAction::Mark); }
void UXiaomaHUDWidget::OnRebindOverview() { if (Game.IsValid()) Game->StartRebind(EXiaomaBindAction::Overview); }
void UXiaomaHUDWidget::OnRebindHint() { if (Game.IsValid()) Game->StartRebind(EXiaomaBindAction::Hint); }
void UXiaomaHUDWidget::OnRebindUndo() { if (Game.IsValid()) Game->StartRebind(EXiaomaBindAction::Undo); }
void UXiaomaHUDWidget::OnResetKeys() { if (Game.IsValid()) Game->ResetDefaultKeys(); }
void UXiaomaHUDWidget::OnSound() { if (Game.IsValid()) Game->ToggleSound(); }
void UXiaomaHUDWidget::OnUIHoverAudio() { if (Game.IsValid()) Game->PlaySFX(TEXT("SFX_UIHover"), true); }
void UXiaomaHUDWidget::OnUIClickAudio() { if (Game.IsValid()) Game->PlaySFX(TEXT("SFX_UIClick"), true); }
void UXiaomaHUDWidget::OnMasterVolChanged(float Value)
{
    if (Game.IsValid()) Game->SetMasterVolume(Value);
    if (MasterVolLabel.IsValid()) MasterVolLabel->SetText(FText::FromString(FString::Printf(TEXT("%3d%%"), FMath::RoundToInt(Value * 100.f))));
}
void UXiaomaHUDWidget::OnMusicVolChanged(float Value)
{
    if (Game.IsValid()) Game->SetMusicVolume(Value);
    if (MusicVolLabel.IsValid()) MusicVolLabel->SetText(FText::FromString(FString::Printf(TEXT("%3d%%"), FMath::RoundToInt(Value * 100.f))));
}
void UXiaomaHUDWidget::OnSfxVolChanged(float Value)
{
    if (Game.IsValid()) Game->SetSfxVolume(Value);
    if (SfxVolLabel.IsValid()) SfxVolLabel->SetText(FText::FromString(FString::Printf(TEXT("%3d%%"), FMath::RoundToInt(Value * 100.f))));
}
void UXiaomaHUDWidget::OnAmbientVolChanged(float Value)
{
    if (Game.IsValid()) Game->SetAmbientVolume(Value);
    if (AmbientVolLabel.IsValid()) AmbientVolLabel->SetText(FText::FromString(FString::Printf(TEXT("%3d%%"), FMath::RoundToInt(Value * 100.f))));
}
void UXiaomaHUDWidget::OnVolumeSliderReleased()
{
    if (Game.IsValid()) Game->SaveSettingsNow();
}
void UXiaomaHUDWidget::OnQuit()
{
    if (APlayerController* Controller = GetOwningPlayer())
    {
        UKismetSystemLibrary::QuitGame(this, Controller, EQuitPreference::Quit, false);
    }
}
