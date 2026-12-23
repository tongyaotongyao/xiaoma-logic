#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "XiaomaHUDWidget.generated.h"

class AXiaomaGameMode;
class UCanvasPanel;
class UTextBlock;
class UVerticalBox;
struct FSlateFontInfo;

FSlateFontInfo XiaomaHudFont(const FSlateFontInfo& DefaultFont, int32 Size);

UCLASS()
class XIAOMALOGIC_API UXiaomaLevelButton : public UButton
{
    GENERATED_BODY()

public:
    int32 LevelNumber = 1;
    TWeakObjectPtr<class UXiaomaHUDWidget> OwnerWidget;
    void BindLevel();

private:
    UFUNCTION()
    void OnLevelClicked();
};

UCLASS()
class XIAOMALOGIC_API UXiaomaHUDWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void SetGame(AXiaomaGameMode* InGame);
    void Refresh();
    void SelectLevel(int32 Number);

protected:
    virtual void NativeConstruct() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
    UTextBlock* AddText(UVerticalBox* Parent, const FString& Text, int32 FontSize, FLinearColor Colour);
    UButton* AddButton(UVerticalBox* Parent, const FString& Text, bool bPrimary = false,
        const FString& Key = FString(), bool bSelected = false);
    UVerticalBox* MakePanel(UCanvasPanel* Root, const FVector2D& Position,
        const FVector2D& Size, const FVector2D& Anchor, const FVector2D& Alignment);
    void BuildMenu(UCanvasPanel* Root);
    void BuildLevelSelect(UCanvasPanel* Root);
    void BuildSettings(UCanvasPanel* Root);
    void AddVolumeRow(UVerticalBox* Parent, const FString& Title, float Value, int32 ChannelIndex);
    void BuildGameHUD(UCanvasPanel* Root);
    void BuildOverlay(UCanvasPanel* Root, const FString& Title, const FString& Detail);

    UFUNCTION() void OnPlay();
    UFUNCTION() void OnLevels();
    UFUNCTION() void OnMenu();
    UFUNCTION() void OnResume();
    UFUNCTION() void OnPause();
    UFUNCTION() void OnToggleLegend();
    UFUNCTION() void OnUndo();
    UFUNCTION() void OnRestart();
    UFUNCTION() void OnHint();
    UFUNCTION() void OnSubmit();
    UFUNCTION() void OnNext();
    UFUNCTION() void OnSettings();
    UFUNCTION() void OnCloseSettings();
    UFUNCTION() void OnToggleFullscreen();
    UFUNCTION() void OnCycleSummonMode();
    UFUNCTION() void OnCycleQualityPreset();
    UFUNCTION() void OnRebindInteract();
    UFUNCTION() void OnRebindMark();
    UFUNCTION() void OnRebindOverview();
    UFUNCTION() void OnRebindHint();
    UFUNCTION() void OnRebindUndo();
    UFUNCTION() void OnResetKeys();
    UFUNCTION() void OnQuit();
    UFUNCTION() void OnSound();
    UFUNCTION() void OnUIHoverAudio();
    UFUNCTION() void OnUIClickAudio();
    UFUNCTION() void OnMasterVolChanged(float Value);
    UFUNCTION() void OnMusicVolChanged(float Value);
    UFUNCTION() void OnSfxVolChanged(float Value);
    UFUNCTION() void OnAmbientVolChanged(float Value);
    UFUNCTION() void OnVolumeSliderReleased();

    TWeakObjectPtr<UTextBlock> MasterVolLabel;
    TWeakObjectPtr<UTextBlock> MusicVolLabel;
    TWeakObjectPtr<UTextBlock> SfxVolLabel;
    TWeakObjectPtr<UTextBlock> AmbientVolLabel;
    TWeakObjectPtr<UTextBlock> StepsLabel;
    TWeakObjectPtr<UTextBlock> StreakLabel;
    TArray<TWeakObjectPtr<UButton>> AnimatedButtons;
    TArray<TWeakObjectPtr<UTextBlock>> WonStarTexts;
    int32 WonEarnedStars = 0;
    int32 WonPoppedStars = 0;
    float WonStarElapsed = 0.f;
    bool bShowLegend = false;
    bool bWonStarsInstant = false;
    int32 LastAnimSteps = -1;
    int32 LastAnimAffection = -1;
    int32 LastAnimStreak = -1;
    float StatsPulseTime = 0.f;
    TWeakObjectPtr<AXiaomaGameMode> Game;
};
