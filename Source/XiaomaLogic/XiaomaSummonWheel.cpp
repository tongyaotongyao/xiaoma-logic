#include "XiaomaSummonWheel.h"
#include "XiaomaHUDWidget.h"
#include "XiaomaPalette.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"

namespace
{
const FLinearColor WheelCream(FColor(255, 244, 211));
const FLinearColor WheelGold(FColor(255, 222, 154));
const FLinearColor WheelInk(FColor(41, 47, 27));
const FLinearColor WheelMuted(FColor(230, 222, 188));

const TCHAR* WheelColourNames[6] = {
    TEXT("蓝色小马"),
    TEXT("棕色小马"),
    TEXT("粉色小马"),
    TEXT("红色小马"),
    TEXT("黄色小马"),
    TEXT("薄荷小马")
};
}

void UXiaomaWheelButton::BindClick()
{
    OnClicked.AddDynamic(this, &UXiaomaWheelButton::OnClickedInternal);
}

void UXiaomaWheelButton::OnClickedInternal()
{
    if (OwnerWheel.IsValid())
    {
        OwnerWheel->HandleButtonClick(ColourIndex);
    }
}

void UXiaomaSummonWheel::OpenWheel(const TArray<int32>& PlacedCellByRegion,
    bool bHasPonyAtCurrentCell, int32 CurrentRegion)
{
    bHasPonyHere = bHasPonyAtCurrentCell;
    if (!WidgetTree)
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
    SectorButtons.Reset();
    CenterButton = nullptr;

    auto AddRing = [&](float Diameter, const FLinearColor& Fill, const FLinearColor& Edge, float Stroke)
    {
        UBorder* Ring = WidgetTree->ConstructWidget<UBorder>();
        Ring->SetBrush(FSlateRoundedBoxBrush(Fill, Diameter * 0.5f, Edge, Stroke));
        Ring->SetVisibility(ESlateVisibility::HitTestInvisible);
        UCanvasPanelSlot* Slot = Root->AddChildToCanvas(Ring);
        Slot->SetAnchors(FAnchors(0.5f, 0.5f));
        Slot->SetAlignment(FVector2D(0.5f, 0.5f));
        Slot->SetSize(FVector2D(Diameter));
    };
    AddRing(402.f, FLinearColor::Transparent, FLinearColor(FColor(255, 218, 153, 20)), 3.f);
    AddRing(396.f, FLinearColor::Transparent, FLinearColor(FColor(255, 228, 169, 54)), 2.f);
    AddRing(390.f, FLinearColor(FColor(38, 51, 30, 211)), WheelGold, 1.5f);
    AddRing(380.f, FLinearColor::Transparent, FLinearColor(FColor(255, 242, 200, 54)), 1.f);

    // 环形排布 6 个色区扇区按钮
    const float Radius = 136.f;
    for (int32 Colour = 0; Colour < 6; ++Colour)
    {
        const float AngleRad = FMath::DegreesToRadians(-90.f + Colour * 60.f);
        const FVector2D Offset(FMath::Cos(AngleRad) * Radius, FMath::Sin(AngleRad) * Radius);
        const int32 PlacedIdx = PlacedCellByRegion.IsValidIndex(Colour) ? PlacedCellByRegion[Colour] : INDEX_NONE;
        const bool bAlreadyPlaced = PlacedIdx != INDEX_NONE;

        UXiaomaWheelButton* Btn = WidgetTree->ConstructWidget<UXiaomaWheelButton>();
        Btn->ColourIndex = Colour;
        Btn->OwnerWheel = this;
        Btn->SetIsEnabled(!bAlreadyPlaced);

        const FLinearColor BaseCol = XiaomaPalette::Regions[Colour];
        const FLinearColor NormalCol = FMath::Lerp(BaseCol, WheelCream, 0.23f);
        const FLinearColor HoverCol = FMath::Lerp(BaseCol, WheelCream, 0.52f);
        const FLinearColor PressCol = FMath::Lerp(BaseCol, WheelCream, 0.1f);
        const FLinearColor DisabledCol = FMath::Lerp(FLinearColor(FColor(46, 54, 36)), BaseCol, 0.10f);
        const bool bCurrentRegion = Colour == CurrentRegion;

        FButtonStyle Style;
        Style.SetNormal(FSlateRoundedBoxBrush(NormalCol, 19.f, bCurrentRegion ? WheelCream : WheelGold,
            bCurrentRegion ? 2.5f : 1.f));
        Style.SetHovered(FSlateRoundedBoxBrush(HoverCol, 19.f, FLinearColor::White, 2.5f));
        Style.SetPressed(FSlateRoundedBoxBrush(PressCol, 19.f, WheelCream, 1.5f));
        Style.SetDisabled(FSlateRoundedBoxBrush(DisabledCol, 19.f,
            bCurrentRegion ? WheelGold : FMath::Lerp(WheelMuted, BaseCol, 0.45f), bCurrentRegion ? 2.f : 1.f));
        Style.SetNormalPadding(FMargin(4.f));
        Style.SetPressedPadding(FMargin(4.f, 5.f, 4.f, 3.f));
        Btn->SetStyle(Style);

        UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>();
        FString Text = WheelColourNames[Colour];
        if (bAlreadyPlaced)
        {
            Text += FString::Printf(TEXT("\n(%d,%d)"), PlacedIdx / 6 + 1, PlacedIdx % 6 + 1);
        }
        Label->SetText(FText::FromString(Text));
        Label->SetJustification(ETextJustify::Center);
        Label->SetFont(XiaomaHudFont(Label->GetFont(), 17));
        Label->SetColorAndOpacity(FSlateColor(bAlreadyPlaced ? WheelCream : WheelInk));
        Btn->AddChild(Label);
        Btn->BindClick();

        UCanvasPanelSlot* BtnSlot = Root->AddChildToCanvas(Btn);
        BtnSlot->SetAnchors(FAnchors(0.5f, 0.5f));
        BtnSlot->SetAlignment(FVector2D(0.5f, 0.5f));
        BtnSlot->SetPosition(Offset);
        BtnSlot->SetSize(FVector2D(104.f, 76.f));
        SectorButtons.Add(Btn);
    }

    // 中央按钮：当前格有小马时显示“请回”，否则显示“取消”
    UButton* CenterBtn = WidgetTree->ConstructWidget<UButton>();
    CenterButton = CenterBtn;
    FButtonStyle CenterStyle;
    const FLinearColor CenterCol = bHasPonyAtCurrentCell ? FLinearColor(FColor(136, 66, 52)) : WheelCream;
    const FLinearColor CenterHover = bHasPonyAtCurrentCell
        ? FLinearColor(FColor(155, 76, 60)) : FLinearColor(FColor(255, 251, 233));
    CenterStyle.SetNormal(FSlateRoundedBoxBrush(CenterCol, 46.f, WheelGold, 1.5f));
    CenterStyle.SetHovered(FSlateRoundedBoxBrush(CenterHover, 46.f, WheelCream, 2.5f));
    CenterStyle.SetPressed(FSlateRoundedBoxBrush(FMath::Lerp(CenterCol, WheelInk, 0.18f), 46.f, WheelGold, 1.5f));
    CenterBtn->SetStyle(CenterStyle);

    UTextBlock* CenterLabel = WidgetTree->ConstructWidget<UTextBlock>();
    CenterLabel->SetText(FText::FromString(bHasPonyAtCurrentCell ? TEXT("请回") : TEXT("取消")));
    CenterLabel->SetJustification(ETextJustify::Center);
    CenterLabel->SetFont(XiaomaHudFont(CenterLabel->GetFont(), 20));
    CenterLabel->SetColorAndOpacity(FSlateColor(bHasPonyAtCurrentCell ? WheelCream : WheelInk));
    CenterBtn->AddChild(CenterLabel);
    CenterBtn->OnClicked.AddDynamic(this, &UXiaomaSummonWheel::OnCenterClicked);

    UCanvasPanelSlot* CenterSlot = Root->AddChildToCanvas(CenterBtn);
    CenterSlot->SetAnchors(FAnchors(0.5f, 0.5f));
    CenterSlot->SetAlignment(FVector2D(0.5f, 0.5f));
    CenterSlot->SetSize(FVector2D(92.f, 92.f));
}

void UXiaomaSummonWheel::HandleButtonClick(int32 ColourIndex)
{
    OnSelectColour.ExecuteIfBound(ColourIndex);
}

void UXiaomaSummonWheel::ConfirmHoveredSelection()
{
    for (UXiaomaWheelButton* Btn : SectorButtons)
    {
        if (Btn && Btn->GetIsEnabled() && Btn->IsHovered())
        {
            OnSelectColour.ExecuteIfBound(Btn->ColourIndex);
            return;
        }
    }
    if (bHasPonyHere && CenterButton && CenterButton->IsHovered())
    {
        OnRecall.ExecuteIfBound();
        return;
    }
    OnClose.ExecuteIfBound();
}

void UXiaomaSummonWheel::OnCenterClicked()
{
    if (bHasPonyHere)
    {
        OnRecall.ExecuteIfBound();
    }
    else
    {
        OnClose.ExecuteIfBound();
    }
}

FReply UXiaomaSummonWheel::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
    if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
    {
        OnClose.ExecuteIfBound();
        return FReply::Handled();
    }
    return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}
