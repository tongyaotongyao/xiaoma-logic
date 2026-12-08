#include "XiaomaHUDWidget.h"

#include "XiaomaGameMode.h"
#include "XiaomaPalette.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Kismet/KismetSystemLibrary.h"

namespace
{
const FLinearColor Paper(FColor(255, 249, 233));
const FLinearColor Ink(FColor(55, 52, 42));
const FLinearColor Muted(FColor(103, 96, 75));
const FLinearColor Green(FColor(37, 83, 64));
const FLinearColor CreamLine(FColor(226, 210, 176));
const FLinearColor Gold(FColor(175, 97, 42));
const FLinearColor WoodFrame(FColor(145, 92, 48));
const FLinearColor WoodTrim(FColor(186, 128, 72));
const FLinearColor RopeBrown(FColor(194, 150, 92));
const FLinearColor KnotDark(FColor(92, 62, 34));

void StyleButton(UButton& Button, bool bPrimary)
{
    FButtonStyle Style;
    Style.SetNormal(FSlateRoundedBoxBrush(
        bPrimary ? Green : FLinearColor(FColor(245, 235, 211)), 12.f));
    Style.SetHovered(FSlateRoundedBoxBrush(
        bPrimary ? FLinearColor(FColor(48, 107, 79)) : FLinearColor(FColor(236, 221, 187)), 12.f));
    Style.SetPressed(FSlateRoundedBoxBrush(
        bPrimary ? FLinearColor(FColor(27, 62, 50)) : CreamLine, 12.f));
    Style.SetDisabled(FSlateRoundedBoxBrush(FLinearColor(FColor(233, 227, 211)), 12.f));
    Style.SetNormalPadding(FMargin(11.f, 9.f));
    Style.SetPressedPadding(FMargin(11.f, 10.f, 11.f, 8.f));
    Button.SetStyle(Style);
}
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
    FSlateFontInfo Font = Label->GetFont();
    Font.Size = FontSize;
    if (FontSize >= 24)
    {
        Font.TypefaceFontName = TEXT("Bold");
    }
    Label->SetFont(Font);
    Label->SetColorAndOpacity(FSlateColor(Colour));
    Label->SetAutoWrapText(true);
    UVerticalBoxSlot* BoxSlot = Parent->AddChildToVerticalBox(Label);
    BoxSlot->SetPadding(FMargin(0.f, 4.f));
    return Label;
}

UButton* UXiaomaHUDWidget::AddButton(UVerticalBox* Parent, const FString& Text, bool bPrimary)
{
    UButton* Button = WidgetTree->ConstructWidget<UButton>();
    StyleButton(*Button, bPrimary);
    UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>();
    Label->SetText(FText::FromString(Text));
    Label->SetJustification(ETextJustify::Center);
    FSlateFontInfo Font = Label->GetFont();
    Font.Size = bPrimary ? 21 : 18;
    Label->SetFont(Font);
    Label->SetColorAndOpacity(FSlateColor(bPrimary ? Paper : Ink));
    Button->AddChild(Label);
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
    NameLbl->SetColorAndOpacity(FSlateColor(Ink));
    UHorizontalBoxSlot* NameSlot = Row->AddChildToHorizontalBox(NameLbl);
    NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    NameSlot->SetVerticalAlignment(VAlign_Center);

    USlider* Slider = WidgetTree->ConstructWidget<USlider>();
    Slider->SetMinValue(0.0f);
    Slider->SetMaxValue(1.0f);
    Slider->SetStepSize(0.05f);
    Slider->SetValue(FMath::Clamp(Value, 0.0f, 1.0f));
    Slider->SetSliderBarColor(CreamLine);
    Slider->SetSliderHandleColor(Green);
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
    UBorder* Shadow = WidgetTree->ConstructWidget<UBorder>();
    Shadow->SetBrush(FSlateRoundedBoxBrush(FLinearColor(FColor(35, 30, 20, 45)), 21.f));
    Shadow->SetVisibility(ESlateVisibility::HitTestInvisible);
    UCanvasPanelSlot* ShadowSlot = Root->AddChildToCanvas(Shadow);
    ShadowSlot->SetAnchors(FAnchors(Anchor.X, Anchor.Y));
    ShadowSlot->SetAlignment(Alignment);
    ShadowSlot->SetPosition(Position + FVector2D(0.f, 6.f));
    ShadowSlot->SetSize(Size);

    UBorder* Border = WidgetTree->ConstructWidget<UBorder>();
    Border->SetBrush(FSlateRoundedBoxBrush(Paper, 21.f, CreamLine, 1.f));
    Border->SetPadding(FMargin(24.f, 19.f));
    Border->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    UCanvasPanelSlot* CanvasSlot = Root->AddChildToCanvas(Border);
    CanvasSlot->SetAnchors(FAnchors(Anchor.X, Anchor.Y));
    CanvasSlot->SetAlignment(Alignment);
    CanvasSlot->SetPosition(Position);
    CanvasSlot->SetSize(Size);
    UVerticalBox* Panel = WidgetTree->ConstructWidget<UVerticalBox>();
    Border->AddChild(Panel);
    return Panel;
}

UVerticalBox* UXiaomaHUDWidget::MakeWoodBoardPanel(UCanvasPanel* Root,
    const FVector2D& Position, const FVector2D& Size,
    const FVector2D& Anchor, const FVector2D& Alignment)
{
    // 顶部两根麻绳吊带与木板挂孔铆钉（位置紧随木板顶部左右对称）
    const float TopY = Position.Y - Size.Y * Alignment.Y;
    const float CenterX = Position.X + Size.X * (0.5f - Alignment.X);
    const float StrapDX = Size.X * 0.26f;

    for (float Sign : { -1.f, 1.f })
    {
        UBorder* Rope = WidgetTree->ConstructWidget<UBorder>();
        Rope->SetBrush(FSlateRoundedBoxBrush(RopeBrown, 5.f, KnotDark, 1.5f));
        Rope->SetVisibility(ESlateVisibility::HitTestInvisible);
        UCanvasPanelSlot* RSlot = Root->AddChildToCanvas(Rope);
        RSlot->SetAnchors(FAnchors(Anchor.X, Anchor.Y));
        RSlot->SetAlignment(FVector2D(0.5f, 1.f));
        RSlot->SetPosition(FVector2D(CenterX + Sign * StrapDX, TopY + 10.f));
        RSlot->SetSize(FVector2D(14.f, 52.f));

        UBorder* Knot = WidgetTree->ConstructWidget<UBorder>();
        Knot->SetBrush(FSlateRoundedBoxBrush(KnotDark, 9.f, WoodTrim, 2.f));
        Knot->SetVisibility(ESlateVisibility::HitTestInvisible);
        UCanvasPanelSlot* KSlot = Root->AddChildToCanvas(Knot);
        KSlot->SetAnchors(FAnchors(Anchor.X, Anchor.Y));
        KSlot->SetAlignment(FVector2D(0.5f, 0.5f));
        KSlot->SetPosition(FVector2D(CenterX + Sign * StrapDX, TopY + 14.f));
        KSlot->SetSize(FVector2D(18.f, 18.f));
    }

    // 柔和木板投影
    UBorder* Shadow = WidgetTree->ConstructWidget<UBorder>();
    Shadow->SetBrush(FSlateRoundedBoxBrush(FLinearColor(FColor(38, 25, 14, 70)), 24.f));
    Shadow->SetVisibility(ESlateVisibility::HitTestInvisible);
    UCanvasPanelSlot* ShadowSlot = Root->AddChildToCanvas(Shadow);
    ShadowSlot->SetAnchors(FAnchors(Anchor.X, Anchor.Y));
    ShadowSlot->SetAlignment(Alignment);
    ShadowSlot->SetPosition(Position + FVector2D(0.f, 9.f));
    ShadowSlot->SetSize(Size);

    // 温暖木框外板 + 高对比羊皮纸内衬
    UBorder* WoodOuter = WidgetTree->ConstructWidget<UBorder>();
    WoodOuter->SetBrush(FSlateRoundedBoxBrush(WoodFrame, 24.f, WoodTrim, 3.f));
    WoodOuter->SetPadding(FMargin(10.f));
    WoodOuter->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    UCanvasPanelSlot* OuterSlot = Root->AddChildToCanvas(WoodOuter);
    OuterSlot->SetAnchors(FAnchors(Anchor.X, Anchor.Y));
    OuterSlot->SetAlignment(Alignment);
    OuterSlot->SetPosition(Position);
    OuterSlot->SetSize(Size);

    UBorder* InnerPaper = WidgetTree->ConstructWidget<UBorder>();
    InnerPaper->SetBrush(FSlateRoundedBoxBrush(Paper, 17.f, CreamLine, 1.5f));
    InnerPaper->SetPadding(FMargin(22.f, 18.f));
    InnerPaper->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    WoodOuter->AddChild(InnerPaper);

    UVerticalBox* Panel = WidgetTree->ConstructWidget<UVerticalBox>();
    InnerPaper->AddChild(Panel);
    return Panel;
}

void UXiaomaHUDWidget::BuildMenu(UCanvasPanel* Root)
{
    UVerticalBox* Panel = MakeWoodBoardPanel(Root, FVector2D(92.f, 0.f), FVector2D(466.f, 460.f),
        FVector2D(0.f, 0.5f), FVector2D(0.f, 0.5f));
    AddText(Panel, TEXT("小马逻辑"), 50, Green);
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
    UVerticalBox* Panel = MakeWoodBoardPanel(Root, FVector2D::ZeroVector, FVector2D(540.f, 470.f),
        FVector2D(0.5f), FVector2D(0.5f));
    AddText(Panel, TEXT("选择关卡"), 32, Green);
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
        Label->SetColorAndOpacity(FSlateColor(bUnlocked ? Paper : Muted));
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
    UVerticalBox* Panel = MakeWoodBoardPanel(Root, FVector2D::ZeroVector, FVector2D(560.f, 690.f),
        FVector2D(0.5f), FVector2D(0.5f));
    AddText(Panel, TEXT("设置"), 30, Green);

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
        Txt->SetColorAndOpacity(FSlateColor(bPrimary ? Paper : Ink));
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
        Txt->SetColorAndOpacity(FSlateColor(Ink));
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
    UVerticalBox* Panel = MakePanel(Root, FVector2D(22.f, 24.f), FVector2D(250.f, 520.f),
        FVector2D::ZeroVector, FVector2D::ZeroVector);
    AddText(Panel, FString::Printf(TEXT("第 %02d 关"), Game->GetLevelNumber()), 28, Green);
    // 生命不带分母：各关初始生命不同（1~10 关 3、11 关起 2），吃苹果最高到 5，
    // 原先恒写 "/5" 会让满血看起来像掉过血。
    StepsLabel = AddText(Panel, FString::Printf(TEXT("生命 %d  ·  步数 %d/%d"),
        Game->GetLives(), Game->GetStepCount(), Game->GetParSteps()), 16, Gold);
    // 宝箱数写在这里：三星的第三颗星就是「集齐本关宝箱」，目标得让玩家看得见。
    // 第 1、2 关没有宝箱，写 "0/0" 会让人以为漏了一个，干脆显示成横杠。
    const int32 ChestTotal = Game->GetChestCount();
    const FString ChestText = ChestTotal > 0
        ? FString::Printf(TEXT("%d/%d"), Game->GetOpenedChestCount(), ChestTotal)
        : FString(TEXT("—"));
    AddText(Panel, FString::Printf(TEXT("提示星 %d  ·  宝箱 %s"),
        Game->GetHintTokens(), *ChestText), 16, Gold);
    StreakLabel = AddText(Panel, FString::Printf(TEXT("四叶草 %s  ·  好感 %d  ·  连胜 %d"),
        Game->HasClover() ? TEXT("有") : TEXT("无"), Game->GetAffection(), Game->GetWinStreak()), 15, Muted);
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
    const FString KInteract = Game->GetKeyForAction(EXiaomaBindAction::Interact).GetDisplayName().ToString();
    const FString KMark = Game->GetKeyForAction(EXiaomaBindAction::Mark).GetDisplayName().ToString();
    const FString KOverview = Game->GetKeyForAction(EXiaomaBindAction::Overview).GetDisplayName().ToString();
    const FString KHint = Game->GetKeyForAction(EXiaomaBindAction::Hint).GetDisplayName().ToString();
    const FString KUndo = Game->GetKeyForAction(EXiaomaBindAction::Undo).GetDisplayName().ToString();

    UButton* UndoButton = AddButton(Panel, FString::Printf(TEXT("撤销  %s"), *KUndo));
    UndoButton->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnUndo);
    if (!Game->CanUndo())
    {
        // 历史为空时按钮点了也没反应，干脆置灰并把字压暗，别让玩家以为按键坏了
        UndoButton->SetIsEnabled(false);
        if (UTextBlock* UndoLabel = Cast<UTextBlock>(UndoButton->GetChildAt(0)))
        {
            UndoLabel->SetColorAndOpacity(FSlateColor(Muted));
        }
    }
    AddButton(Panel, TEXT("重开  R"))->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnRestart);
    AddButton(Panel, FString::Printf(TEXT("提示星 (%d)  %s"), Game->GetHintTokens(), *KHint))
        ->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnHint);
    AddButton(Panel, TEXT("提交答案"), true)->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnSubmit);
    AddButton(Panel, TEXT("暂停  Esc"))->OnClicked.AddDynamic(this, &UXiaomaHUDWidget::OnPause);

    UVerticalBox* Legend = MakePanel(Root, FVector2D(-22.f, 24.f),
        FVector2D(234.f, 415.f), FVector2D(1.f, 0.f), FVector2D(1.f, 0.f));
    AddText(Legend, TEXT("六色小马"), 24, Green);
    const TCHAR* Names[6] = {
        TEXT("蓝色"), TEXT("棕色"), TEXT("粉色"),
        TEXT("红色"), TEXT("黄色"), TEXT("薄荷色")
    };
    for (int32 Colour = 0; Colour < 6; ++Colour)
    {
        AddText(Legend, FString::Printf(TEXT("●  %s"), Names[Colour]), 16,
            FMath::Lerp(XiaomaPalette::Regions[Colour], Ink, 0.45f));
    }
    AddText(Legend, FString::Printf(TEXT("WASD 移动 · %s 召唤/开箱\n%s 标记 · %s 全局视角\n左键轻抚小马"),
        *KInteract, *KMark, *KOverview), 14, Muted);

    UVerticalBox* Status = MakePanel(Root, FVector2D(0.f, -14.f), FVector2D(690.f, 74.f),
        FVector2D(0.5f, 1.f), FVector2D(0.5f, 1.f));
    AddText(Status, Game->GetStatusMessage(), 15, Green)->SetJustification(ETextJustify::Center);
}

void UXiaomaHUDWidget::BuildOverlay(UCanvasPanel* Root,
    const FString& Title, const FString& Detail)
{
    const bool bWon = Game.IsValid() && Game->GetScreen() == EXiaomaScreen::Won;
    UVerticalBox* Panel = MakeWoodBoardPanel(Root, FVector2D::ZeroVector,
        FVector2D(448.f, bWon ? 410.f : 350.f),
        FVector2D(0.5f), FVector2D(0.5f));
    AddText(Panel, Title, 34, Green)->SetJustification(ETextJustify::Center);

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
