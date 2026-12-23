#include "XiaomaGameMode.h"

#include "XiaomaBoardActor.h"
#include "XiaomaBridge.h"
#include "XiaomaFX.h"
#include "XiaomaGate.h"
#include "XiaomaHerdsman.h"
#include "XiaomaHUDWidget.h"
#include "XiaomaIceField.h"
#include "XiaomaMeadowDresser.h"
#include "XiaomaMechanism.h"
#include "XiaomaPatroller.h"
#include "XiaomaPickup.h"
#include "XiaomaPlayerController.h"
#include "XiaomaSaveGame.h"
#include "XiaomaStele.h"
#include "XiaomaSummonWheel.h"
#include "Audio.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/Engine.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "EngineUtils.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/PostProcessVolume.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "AudioDevice.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundWave.h"
#include "Sound/SoundWaveProcedural.h"
#include "TimerManager.h"
#include "UnrealClient.h"

namespace
{
const FString SaveSlot = TEXT("XiaomaLogicProgress");
const FVector TableCamera(280.f, -545.f, 1295.f);
const FVector TableFocus(280.f, 345.f, 0.f);
const FVector OverviewCamPos(280.f, -1350.f, 1780.f);
const FVector OverviewCamFocus(280.f, 640.f, 110.f);
/** 走格子触发的存盘最小间隔：玩家连续跑动时最多每两秒写一次盘 */
constexpr double RoundSaveIntervalSeconds = 2.0;
constexpr float MusicGain = 0.42f;
constexpr float AmbientGain = 0.07f;
constexpr float EffectsGain = 0.68f;
constexpr float MusicCutoffHz = 3400.f;
constexpr float AmbientCutoffHz = 2800.f;
constexpr float EffectsCutoffHz = 2500.f;
constexpr float PastureBloomMedium = 0.46f;
constexpr float PastureBloomHigh = 0.63f;

UAudioComponent* PlaySoftSound2D(const UObject* Context, USoundBase* Sound, float Gain,
    float Pitch, float CutoffHz, bool bAutoDestroy)
{
    UAudioComponent* Audio = UGameplayStatics::CreateSound2D(
        Context, Sound, Gain, Pitch, 0.f, nullptr, false, bAutoDestroy);
    if (Audio)
    {
        // Play copies these settings into the active voice, including its first sample.
        Audio->LowPassFilterFrequency = CutoffHz;
        Audio->bEnableLowPassFilter = true;
        Audio->Play();
    }
    return Audio;
}

/** 注入《史莱姆牧场》风格的明亮午后后处理与柔光远景雾 */
APostProcessVolume* ApplyStylizedAtmosphere(UWorld* World)
{
    if (!World)
    {
        return nullptr;
    }
    ADirectionalLight* Sun = nullptr;
    for (TActorIterator<ADirectionalLight> It(World); It; ++It)
    {
        UDirectionalLightComponent* Light = It->FindComponentByClass<UDirectionalLightComponent>();
        if (Light && Light->CastShadows && (!Sun || Light->Intensity > Sun->FindComponentByClass<UDirectionalLightComponent>()->Intensity))
        {
            Sun = *It;
        }
    }
    if (Sun)
    {
        UDirectionalLightComponent* Light = Sun->FindComponentByClass<UDirectionalLightComponent>();
        if (Light->Mobility != EComponentMobility::Movable)
        {
            Light->SetMobility(EComponentMobility::Movable);
        }
        FRotator Angle = Sun->GetActorRotation();
        Angle.Pitch = -35.f;
        Sun->SetActorRotation(Angle);
        Light->SetUseTemperature(false);
        Light->SetLightColor(FLinearColor(1.0f, 0.76f, 0.43f), true);
        Light->SetIntensity(4.1f);
        UE_LOG(LogTemp, Display, TEXT("PASTURE_SUN: pitch %.1f, lux %.2f, color %s"),
            Sun->GetActorRotation().Pitch, Light->Intensity, *Light->GetLightColor().ToString());
    }
    for (TActorIterator<ASkyLight> It(World); It; ++It)
    {
        if (USkyLightComponent* Fill = It->GetLightComponent())
        {
            if (Fill->Mobility == EComponentMobility::Static)
            {
                Fill->SetMobility(EComponentMobility::Stationary);
            }
            Fill->SetLightColor(FLinearColor(1.0f, 0.93f, 0.77f));
            Fill->SetIntensity(1.34f);
        }
    }

    APostProcessVolume* PPV = World->SpawnActor<APostProcessVolume>(FVector(280.f, 280.f, 200.f), FRotator::ZeroRotator);
    if (PPV)
    {
        PPV->bUnbound = true;
        PPV->Priority = 10.f;
        PPV->Settings.bOverride_BloomIntensity = true;
        PPV->Settings.BloomIntensity = PastureBloomHigh;
        PPV->Settings.bOverride_BloomThreshold = true;
        PPV->Settings.BloomThreshold = 0.83f;
        PPV->Settings.bOverride_ColorSaturation = true;
        PPV->Settings.ColorSaturation = FVector4(1.015f, 1.005f, 0.99f, 1.0f);
        PPV->Settings.bOverride_ColorContrast = true;
        PPV->Settings.ColorContrast = FVector4(0.98f, 0.98f, 0.98f, 1.0f);
        PPV->Settings.bOverride_ColorGainShadows = true;
        PPV->Settings.ColorGainShadows = FVector4(1.06f, 1.048f, 0.98f, 1.0f);
        PPV->Settings.bOverride_ColorGainMidtones = true;
        PPV->Settings.ColorGainMidtones = FVector4(1.075f, 1.04f, 0.93f, 1.0f);
        PPV->Settings.bOverride_ColorGainHighlights = true;
        PPV->Settings.ColorGainHighlights = FVector4(1.085f, 1.035f, 0.90f, 1.0f);
        PPV->Settings.bOverride_VignetteIntensity = true;
        PPV->Settings.VignetteIntensity = 0.22f;
        PPV->Settings.bOverride_DepthOfFieldFocalDistance = true;
        PPV->Settings.DepthOfFieldFocalDistance = 1560.f;
        PPV->Settings.bOverride_DepthOfFieldFstop = true;
        PPV->Settings.DepthOfFieldFstop = 7.1f;
        PPV->Settings.bOverride_AutoExposureMinBrightness = true;
        PPV->Settings.AutoExposureMinBrightness = 0.95f;
        PPV->Settings.bOverride_AutoExposureMaxBrightness = true;
        PPV->Settings.AutoExposureMaxBrightness = 1.12f;
    }
    if (AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(FVector(280.f, 280.f, 120.f), FRotator::ZeroRotator))
    {
        if (UExponentialHeightFogComponent* FogComp = Fog->GetComponent())
        {
            // Ease the haze in behind the near edge and cap its opacity over the board.
            FogComp->SetStartDistance(1700.f);
            FogComp->SetFogDensity(0.0065f);
            FogComp->SetFogMaxOpacity(0.065f);
            FogComp->SetFogHeightFalloff(0.10f);
            FogComp->SetFogInscatteringColor(FLinearColor(0.96f, 0.83f, 0.63f));
        }
    }
    return PPV;
}
}

AXiaomaGameMode::AXiaomaGameMode()
{
    PrimaryActorTick.bCanEverTick = true;
    PlayerControllerClass = AXiaomaPlayerController::StaticClass();
    DefaultPawnClass = nullptr;
    HUDClass = nullptr;
}

void AXiaomaGameMode::BeginPlay()
{
    Super::BeginPlay();
    StylizedPPV = ApplyStylizedAtmosphere(GetWorld());
    if (GetWorld())
    {
        MeadowDresser = GetWorld()->SpawnActor<AXiaomaMeadowDresser>();
    }
    FString LoadError;
    if (!FXiaomaPuzzle::LoadLevels(Levels, LoadError))
    {
        StatusMessage = LoadError;
        UE_LOG(LogTemp, Error, TEXT("%s"), *LoadError);
    }
    Progress = Cast<UXiaomaSaveGame>(UGameplayStatics::LoadGameFromSlot(SaveSlot, 0));
    if (!Progress)
    {
        Progress = Cast<UXiaomaSaveGame>(UGameplayStatics::CreateSaveGameObject(UXiaomaSaveGame::StaticClass()));
    }
    if (Progress && Progress->StarsByLevel.Num() != 25)
    {
        Progress->StarsByLevel.SetNumZeroed(25);
    }
    if (Progress)
    {
        Progress->MigrateLevelRevision();
        // 轮盘里只有当前格颜色放得上去，等于让玩家自己挑错误答案；默认改成直接放当前色
        Progress->MigrateSummonMode();
        // 解锁进度被回退或存档异常时，续局关卡不能越过已经解锁的范围
        Progress->ActiveLevel = FMath::Clamp(Progress->ActiveLevel, 1, FMath::Max(1, Progress->UnlockedLevel));
        // 关卡数据改过（机关、宝箱谜题或道具布局变了）时，旧续局里的机关状态会错位，整局丢弃
        if (Progress->bHasActiveRound
            && (!Levels.IsValidIndex(Progress->ActiveLevel - 1)
                || Progress->ActiveLevelFingerprint
                    != FXiaomaPuzzle::AdventureFingerprint(Levels[Progress->ActiveLevel - 1])))
        {
            UE_LOG(LogTemp, Warning, TEXT("续局与当前关卡布局不一致，已丢弃进行中的对局"));
            Progress->ClearActiveRound();
        }
    }

    Board = GetWorld()->SpawnActor<AXiaomaBoardActor>(AXiaomaBoardActor::StaticClass());
    BoardCamera = GetWorld()->SpawnActor<ACameraActor>(TableCamera,
        (TableFocus - TableCamera).Rotation());
    if (BoardCamera)
    {
        BoardCamera->GetCameraComponent()->SetFieldOfView(55.f);
    }
    OverviewCamera = GetWorld()->SpawnActor<ACameraActor>(OverviewCamPos,
        (OverviewCamFocus - OverviewCamPos).Rotation());
    if (OverviewCamera)
    {
        UCameraComponent* Camera = OverviewCamera->GetCameraComponent();
        Camera->SetFieldOfView(62.f);
        // The overview sits farther back. Focus on the board instead of the normal camera's plane.
        Camera->PostProcessSettings.bOverride_DepthOfFieldFocalDistance = true;
        Camera->PostProcessSettings.DepthOfFieldFocalDistance = FVector::DotProduct(
            FVector(280.f, 280.f, 0.f) - OverviewCamPos, OverviewCamera->GetActorForwardVector());
        Camera->PostProcessBlendWeight = 1.f;
    }

    Herdsman = GetWorld()->SpawnActor<AXiaomaHerdsman>(AXiaomaHerdsman::StaticClass());
    if (Herdsman)
    {
        Herdsman->SetOnCellChanged(FXiaomaHerdsmanCellDelegate::CreateUObject(
            this, &AXiaomaGameMode::OnHerdsmanCellChanged));
        Herdsman->SetOnSlideBegin(FXiaomaHerdsmanSlideDelegate::CreateUObject(
            this, &AXiaomaGameMode::OnHerdsmanSlideBegin));
        Herdsman->SetActorHiddenInGame(true);
        Herdsman->SetMovementEnabled(false);
    }

    APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0);
    if (Controller && BoardCamera)
    {
        Controller->SetViewTarget(BoardCamera);
    }
    ApplyAudioVolumes();
    StartBackgroundAudio();
    int32 DesiredQuality = Progress ? static_cast<int32>(Progress->QualityPreset) : 2;
    int32 CmdQuality = -1;
    if (FParse::Value(FCommandLine::Get(), TEXT("Quality="), CmdQuality) && CmdQuality >= 0 && CmdQuality <= 2)
    {
        DesiredQuality = CmdQuality;
    }
    ApplyQualityPreset(DesiredQuality);

    if (FParse::Value(FCommandLine::Get(), TEXT("BenchOut="), BenchOutPath) && !BenchOutPath.IsEmpty())
    {
        FParse::Value(FCommandLine::Get(), TEXT("BenchFrames="), BenchTargetFrames);
        BenchTargetFrames = FMath::Clamp(BenchTargetFrames, 30, 600);
        BenchWarmupFrames = 150;
        BenchFrameTimes.Reset();
    }
    if (Controller)
    {
        GameWidget = CreateWidget<UXiaomaHUDWidget>(Controller, UXiaomaHUDWidget::StaticClass());
        if (GameWidget)
        {
            GameWidget->SetGame(this);
        }
        SummonWheel = CreateWidget<UXiaomaSummonWheel>(Controller, UXiaomaSummonWheel::StaticClass());
        if (SummonWheel)
        {
            SummonWheel->OnSelectColour.BindUObject(this, &AXiaomaGameMode::OnWheelSelectColour);
            SummonWheel->OnRecall.BindUObject(this, &AXiaomaGameMode::OnWheelRecall);
            SummonWheel->OnClose.BindUObject(this, &AXiaomaGameMode::CloseSummonWheel);
        }
    }
    int32 AutoLevel = 0;
    if (FParse::Value(FCommandLine::Get(), TEXT("AutoLevel="), AutoLevel)
        && AutoLevel >= 1 && AutoLevel <= Levels.Num())
    {
        StartLevel(AutoLevel);
        if (FParse::Param(FCommandLine::Get(), TEXT("Overview")) && Controller && OverviewCamera)
        {
            bOverviewToggleState = true;
            if (Herdsman)
            {
                Herdsman->SetMovementEnabled(false);
            }
            Controller->SetViewTarget(OverviewCamera);
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("DemoEffects")))
        {
            FTimerHandle DemoTimer;
            GetWorldTimerManager().SetTimer(DemoTimer, [this]()
            {
                if (Board)
                {
                    Board->PetPony(1);
                    Board->SetHighlightedCell(14);
                    AXiaomaParticleBurst::SpawnPonySummonFX(GetWorld(), Board->GetCellWorldLocation(FIntPoint(2, 2)) + FVector(0.f, 0.f, 20.f), FLinearColor(0.95f, 0.55f, 0.72f));
                    AXiaomaParticleBurst::SpawnChestSparkleFX(GetWorld(), Board->GetCellWorldLocation(FIntPoint(0, 0)) + FVector(0.f, 0.f, 20.f));
                }
                if (Herdsman)
                {
                    Herdsman->PlaySummonAnim();
                    AXiaomaParticleBurst::SpawnFootstepDust(GetWorld(), Herdsman->GetActorLocation() - FVector(0.f, 0.f, 40.f));
                }
            }, 1.15f, false);
        }
        FString AutoScreen;
        FParse::Value(FCommandLine::Get(), TEXT("AutoScreen="), AutoScreen);
        if (AutoScreen.Equals(TEXT("Won"), ESearchCase::IgnoreCase))
        {
            LastEarnedStars = 3;
            StatusMessage = TEXT("通关！步数 14/30，宝箱 1/1，获得 3 颗星，好感度 +5");
            SetScreen(EXiaomaScreen::Won);
            if (Board)
            {
                Board->Celebrate();
            }
            if (Herdsman)
            {
                Herdsman->PlayCelebrateAnim();
            }
            AXiaomaParticleBurst::SpawnConfettiCelebration(GetWorld(), FVector(280.f, 280.f, 85.f));
        }
        else if (AutoScreen.Equals(TEXT("Settings"), ESearchCase::IgnoreCase))
        {
            ReturnFromSettingsScreen = EXiaomaScreen::Paused;
            SetScreen(EXiaomaScreen::Settings);
        }

        FString ShotOut;
        if (FParse::Value(FCommandLine::Get(), TEXT("ShotOut="), ShotOut) && !ShotOut.IsEmpty())
        {
            float ShotDelay = 1.0f;
            FParse::Value(FCommandLine::Get(), TEXT("ShotDelay="), ShotDelay);
            ShotDelay = FMath::Clamp(ShotDelay, 0.3f, 5.0f);
            FTimerHandle ShotTimer;
            GetWorldTimerManager().SetTimer(ShotTimer, [ShotOut]()
            {
                FScreenshotRequest::RequestScreenshot(ShotOut, true, false);
            }, ShotDelay, false);
            FTimerHandle ExitTimer;
            GetWorldTimerManager().SetTimer(ExitTimer, []()
            {
                FPlatformMisc::RequestExit(false);
            }, ShotDelay + 1.0f, false);
        }
    }
    else
    {
        SetScreen(EXiaomaScreen::Menu);
        FString AutoScreen;
        FParse::Value(FCommandLine::Get(), TEXT("AutoScreen="), AutoScreen);
        if (AutoScreen.Equals(TEXT("Settings"), ESearchCase::IgnoreCase))
        {
            ReturnFromSettingsScreen = EXiaomaScreen::Menu;
            SetScreen(EXiaomaScreen::Settings);
        }
        else if (AutoScreen.Equals(TEXT("LevelSelect"), ESearchCase::IgnoreCase))
        {
            SetScreen(EXiaomaScreen::LevelSelect);
        }
        FString ShotOut;
        if (FParse::Value(FCommandLine::Get(), TEXT("ShotOut="), ShotOut) && !ShotOut.IsEmpty())
        {
            float ShotDelay = 1.0f;
            FParse::Value(FCommandLine::Get(), TEXT("ShotDelay="), ShotDelay);
            ShotDelay = FMath::Clamp(ShotDelay, 0.3f, 5.0f);
            FTimerHandle ShotTimer;
            GetWorldTimerManager().SetTimer(ShotTimer, [ShotOut]()
            {
                FScreenshotRequest::RequestScreenshot(ShotOut, true, false);
            }, ShotDelay, false);
            FTimerHandle ExitTimer;
            GetWorldTimerManager().SetTimer(ExitTimer, []()
            {
                FPlatformMisc::RequestExit(false);
            }, ShotDelay + 1.0f, false);
        }
    }
    if (GameWidget)
    {
        // Present the menu after its board preview and camera are initialized.
        GameWidget->AddToViewport();
    }
}

void AXiaomaGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    RestoreTimeDilation();
    GetWorldTimerManager().ClearTimer(IntroCamTimerHandle);
    if (Board)
    {
        Board->SkipIntroSequence();
    }
    // 直接关窗口时不会有暂停/回菜单，只能在这里补一次落盘；没脏就不重复写
    if (Screen == EXiaomaScreen::Playing && Progress && Progress->bHasActiveRound && bRoundDirty)
    {
        SaveProgress();
    }
    Super::EndPlay(EndPlayReason);
}

const FXiaomaLevel* AXiaomaGameMode::GetCurrentLevel() const
{
    return Levels.IsValidIndex(CurrentLevelIndex) ? &Levels[CurrentLevelIndex] : nullptr;
}

bool AXiaomaGameMode::IsCellBlocked(FIntPoint Cell) const
{
    for (const AXiaomaMechanism* Mech : Mechanisms)
    {
        if (Mech && Mech->BlocksCell(Cell))
        {
            return true;
        }
    }
    return false;
}

bool AXiaomaGameMode::IsIceCell(FIntPoint Cell) const
{
    const FXiaomaLevel* Level = GetCurrentLevel();
    return Level && Level->Adventure.Ice.Contains(Cell);
}

int32 AXiaomaGameMode::GetUnlockedLevel() const { return Progress ? Progress->UnlockedLevel : 1; }
int32 AXiaomaGameMode::GetContinueLevel() const
{
    return Progress ? Progress->GetContinueLevel(Levels.Num()) : 1;
}
int32 AXiaomaGameMode::GetSummonLimitForLevel(int32 LevelNumber)
{
    if (LevelNumber <= 5)
    {
        return 20;
    }
    return LevelNumber <= 10 ? 18 : 16;
}

int32 AXiaomaGameMode::GetParSteps() const
{
    const FXiaomaLevel* Level = GetCurrentLevel();
    return Level ? Level->Adventure.ParSteps : 22;
}
bool AXiaomaGameMode::IsSpeedBoostActive() const
{
    return Herdsman && Herdsman->IsSpeedBoostActive();
}
int32 AXiaomaGameMode::GetAffection() const { return Progress ? Progress->Affection : 0; }
int32 AXiaomaGameMode::GetWinStreak() const { return Progress ? Progress->WinStreak : 0; }
int32 AXiaomaGameMode::GetBestStreak() const { return Progress ? Progress->BestStreak : 0; }
int32 AXiaomaGameMode::GetLevelStars(int32 LevelNumber) const
{
    return Progress && Progress->StarsByLevel.IsValidIndex(LevelNumber - 1)
        ? Progress->StarsByLevel[LevelNumber - 1] : 0;
}
int32 AXiaomaGameMode::GetCurrentStars() const { return GetLevelStars(GetLevelNumber()); }

int32 AXiaomaGameMode::GetChestCount() const
{
    const FXiaomaLevel* Level = GetCurrentLevel();
    return Level ? Level->Adventure.Chests.Num() : 0;
}

int32 AXiaomaGameMode::GetOpenedChestCount() const
{
    // 不另存计数：撤销会把宝箱退回未开，读档也是从机关状态恢复的，
    // 数一遍真实状态永远和画面一致，比维护一个计数器可靠。
    int32 Opened = 0;
    for (const AXiaomaMechanism* Mech : Mechanisms)
    {
        if (const AXiaomaChest* Chest = Cast<AXiaomaChest>(Mech))
        {
            if (Chest->IsClaimed())
            {
                ++Opened;
            }
        }
    }
    return Opened;
}

bool AXiaomaGameMode::IsSoundEnabled() const
{
    return Progress && Progress->bSoundEnabled;
}

void AXiaomaGameMode::ToggleSound()
{
    if (Progress)
    {
        Progress->bSoundEnabled = !Progress->bSoundEnabled;
        ApplyAudioVolumes();
        SaveProgress();
        if (GameWidget)
        {
            GameWidget->Refresh();
        }
    }
}

float AXiaomaGameMode::GetMasterVolume() const
{
    return Progress ? Progress->MasterVolume : 1.0f;
}

void AXiaomaGameMode::SetMasterVolume(float Value)
{
    if (!Progress) return;
    Progress->MasterVolume = FMath::Clamp(Value, 0.0f, 1.0f);
    ApplyAudioVolumes();
}

float AXiaomaGameMode::GetMusicVolume() const
{
    return Progress ? Progress->MusicVolume : 0.72f;
}

void AXiaomaGameMode::SetMusicVolume(float Value)
{
    if (!Progress) return;
    Progress->MusicVolume = FMath::Clamp(Value, 0.0f, 1.0f);
    ApplyAudioVolumes();
}

float AXiaomaGameMode::GetSfxVolume() const
{
    return Progress ? Progress->SfxVolume : 1.0f;
}

void AXiaomaGameMode::SetSfxVolume(float Value)
{
    if (!Progress) return;
    Progress->SfxVolume = FMath::Clamp(Value, 0.0f, 1.0f);
    ApplyAudioVolumes();
}

float AXiaomaGameMode::GetAmbientVolume() const
{
    return Progress ? Progress->AmbientVolume : 0.60f;
}

void AXiaomaGameMode::SetAmbientVolume(float Value)
{
    if (!Progress) return;
    Progress->AmbientVolume = FMath::Clamp(Value, 0.0f, 1.0f);
    ApplyAudioVolumes();
}

void AXiaomaGameMode::SaveSettingsNow()
{
    SaveProgress();
}

void AXiaomaGameMode::StartBackgroundAudio()
{
    UWorld* World = GetWorld();
    if (!World || IsRunningCommandlet() || !GEngine || !GEngine->UseSound())
    {
        return;
    }
    if (!BgmAudioComp)
    {
        if (USoundBase* Bgm = LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/BGM_Pastoral.BGM_Pastoral")))
        {
            BgmAudioComp = PlaySoftSound2D(this, Bgm, MusicGain * GetMusicVolume(), 1.f, MusicCutoffHz, false);
        }
    }
    if (!AmbientAudioComp)
    {
        if (USoundBase* Amb = LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/AMB_MeadowBreeze.AMB_MeadowBreeze")))
        {
            AmbientAudioComp = PlaySoftSound2D(this, Amb, AmbientGain * GetAmbientVolume(), 1.f, AmbientCutoffHz, false);
        }
    }
}

void AXiaomaGameMode::ApplyAudioVolumes()
{
    UWorld* World = GetWorld();
    if (!World || IsRunningCommandlet() || !GEngine || !GEngine->UseSound())
    {
        return;
    }
    if (FAudioDeviceHandle AudioDevice = World->GetAudioDevice())
    {
        AudioDevice->SetTransientPrimaryVolume(IsSoundEnabled() ? GetMasterVolume() : 0.0f);
    }
    if (BgmAudioComp)
    {
        BgmAudioComp->SetVolumeMultiplier(MusicGain * GetMusicVolume());
    }
    if (AmbientAudioComp)
    {
        AmbientAudioComp->SetVolumeMultiplier(AmbientGain * GetAmbientVolume());
    }
}

void AXiaomaGameMode::PlaySFX(const TCHAR* AssetName, bool bRandomPitch)
{
    if (!IsSoundEnabled() || GetWorld() == nullptr || IsRunningCommandlet() || !GEngine || !GEngine->UseSound())
    {
        return;
    }
    if (GetMasterVolume() <= 0.001f || GetSfxVolume() <= 0.001f)
    {
        return;
    }
    const FString Path = FString::Printf(TEXT("/Game/Audio/%s.%s"), AssetName, AssetName);
    if (USoundBase* Sfx = LoadObject<USoundBase>(nullptr, *Path))
    {
        const float Pitch = bRandomPitch ? FMath::FRandRange(0.90f, 0.98f) : 0.96f;
        PlaySoftSound2D(this, Sfx, EffectsGain * GetSfxVolume(), Pitch, EffectsCutoffHz, true);
    }
}

void AXiaomaGameMode::PlayFeedback(const TCHAR* Name)
{
    if (FCString::Strcmp(Name, TEXT("Place")) == 0)
    {
        PlaySFX(TEXT("SFX_SummonPony"), true);
        return;
    }
    if (FCString::Strcmp(Name, TEXT("Error")) == 0)
    {
        PlaySFX(TEXT("SFX_Error"), false);
        return;
    }
    if (FCString::Strcmp(Name, TEXT("Win")) == 0)
    {
        PlaySFX(TEXT("SFX_Win"), false);
        return;
    }
    PlaySFX(Name, false);
}

void AXiaomaGameMode::SaveProgress()
{
    if (!Progress)
    {
        return;
    }
    CaptureActiveRound();
    bRoundDirty = false;
    LastRoundSaveAt = FPlatformTime::Seconds();
    UGameplayStatics::SaveGameToSlot(Progress, SaveSlot, 0);
}

bool AXiaomaGameMode::CanResumeActiveRound(const FXiaomaLevel& Level) const
{
    return Progress && Progress->CanResume(Level);
}

void AXiaomaGameMode::CaptureActiveRound()
{
    if (!Progress || Screen != EXiaomaScreen::Playing || !Levels.IsValidIndex(CurrentLevelIndex))
    {
        return;
    }
    const FXiaomaLevel& Level = Levels[CurrentLevelIndex];
    Progress->bHasActiveRound = true;
    Progress->ActiveLevel = CurrentLevelIndex + 1;
    Progress->ActiveCells = Cells;
    Progress->ActiveStepCount = StepCount;
    Progress->ActiveHintsUsed = HintsUsed;
    Progress->ActiveSummonsUsed = SummonsUsed;
    Progress->ActiveWrongAttempts = WrongAttempts;
    Progress->ActiveHintTokens = HintTokens;
    Progress->ActivePettedMask = PettedMask;
    Progress->ActiveHasClover = bHasClover;
    Progress->ActiveHerdsmanCell = Herdsman ? Herdsman->GetCurrentCell() : Level.Adventure.StartCell;
    Progress->ActiveLevelFingerprint = FXiaomaPuzzle::AdventureFingerprint(Level);
    Progress->Lives = CurrentLives;

    Progress->ActivePickupCollected.Reset();
    for (const AXiaomaPickup* Pickup : Pickups)
    {
        Progress->ActivePickupCollected.Add(Pickup && Pickup->IsCollected());
    }

    TArray<TArray<uint8>> States;
    States.Reserve(Mechanisms.Num());
    for (const AXiaomaMechanism* Mech : Mechanisms)
    {
        TArray<uint8> State;
        if (Mech)
        {
            Mech->SaveState(State);
        }
        States.Add(MoveTemp(State));
    }
    FXiaomaMechanismStateCodec::Encode(States, Progress->ActiveMechanismStates);
}

void AXiaomaGameMode::RestoreActiveRound(const FXiaomaLevel& Level)
{
    if (!Progress)
    {
        return;
    }
    StepCount = FMath::Max(0, Progress->ActiveStepCount);
    SummonsUsed = FMath::Clamp(Progress->ActiveSummonsUsed, 0, GetSummonLimit());
    HintTokens = FMath::Max(0, Progress->ActiveHintTokens);
    PettedMask = Progress->ActivePettedMask;
    bHasClover = Progress->ActiveHasClover;

    TArray<TArray<uint8>> States;
    if (!FXiaomaMechanismStateCodec::Decode(Progress->ActiveMechanismStates, States))
    {
        // 状态流损坏：整关按新开局处理，不要恢复出一半正常一半诡异的机关
        UE_LOG(LogTemp, Warning, TEXT("机关状态数据损坏，本关按新开局处理"));
        Progress->ClearActiveRound();
        ResetBoard();
        StepCount = 0;
        SummonsUsed = 0;
        HintTokens = 0;
        PettedMask = 0;
        bHasClover = false;
        CurrentLives = Level.Adventure.StartLives;
        Progress->Lives = CurrentLives;
        for (AXiaomaPickup* Pickup : Pickups)
        {
            if (Pickup) Pickup->SetCollected(false);
        }
        if (Herdsman)
        {
            Herdsman->TeleportToCell(Level.Adventure.StartCell);
        }
        // 棋盘刚被清空，让规则宝箱跟着回到未解锁状态
        NotifyMechanismsBoardChanged();
        return;
    }

    for (int32 Index = 0; Index < Pickups.Num() && Index < Progress->ActivePickupCollected.Num(); ++Index)
    {
        if (Pickups[Index])
        {
            Pickups[Index]->SetCollected(Progress->ActivePickupCollected[Index]);
        }
    }
    for (int32 Index = 0; Index < Mechanisms.Num() && Index < States.Num(); ++Index)
    {
        if (Mechanisms[Index])
        {
            Mechanisms[Index]->LoadState(States[Index]);
        }
    }
    // 木箱位置是从存档读回来的，压力板视觉按它重算一遍
    RefreshPushPlates(false);
}

void AXiaomaGameMode::RestoreTimeDilation()
{
    GetWorldTimerManager().ClearTimer(SlowMoTimerHandle);
    if (UWorld* World = GetWorld())
    {
        UGameplayStatics::SetGlobalTimeDilation(World, 1.0f);
    }
}

bool AXiaomaGameMode::IsIntroPlaying() const
{
    return Board && Board->IsIntroPlaying();
}

void AXiaomaGameMode::SkipIntroSequence()
{
    GetWorldTimerManager().ClearTimer(IntroCamTimerHandle);
    if (Board)
    {
        Board->SkipIntroSequence();
    }
    if (BoardCamera && Screen == EXiaomaScreen::Playing)
    {
        BoardCamera->SetActorLocationAndRotation(TableCamera, (TableFocus - TableCamera).Rotation());
    }
}

void AXiaomaGameMode::SetScreen(EXiaomaScreen NewScreen)
{
    if (NewScreen != EXiaomaScreen::Won)
    {
        RestoreTimeDilation();
    }
    if (NewScreen != EXiaomaScreen::Playing)
    {
        SkipIntroSequence();
    }
    // 离开进行中状态（暂停、通关、失败、回菜单）之前先落盘，避免最近几格移动丢掉。
    // 通关/失败时 bHasActiveRound 已被置为 false，这里不会把已结束的对局又写回去。
    if (Screen == EXiaomaScreen::Playing && NewScreen != EXiaomaScreen::Playing
        && Progress && Progress->bHasActiveRound)
    {
        SaveProgress();
    }
    Screen = NewScreen;
    if (AXiaomaPlayerController* PC = Cast<AXiaomaPlayerController>(UGameplayStatics::GetPlayerController(this, 0)))
    {
        PC->ClearHeldInputState();
    }
    if (bWheelOpen)
    {
        CloseSummonWheel();
    }
    const bool bMenu = NewScreen == EXiaomaScreen::Menu;
    const bool bPlaying = NewScreen == EXiaomaScreen::Playing;
    ResetOverviewCamera(!bPlaying);

    if (Herdsman)
    {
        Herdsman->SetActorHiddenInGame(!bPlaying && NewScreen != EXiaomaScreen::Paused
            && NewScreen != EXiaomaScreen::Won && NewScreen != EXiaomaScreen::Lost);
        Herdsman->SetMovementEnabled(bPlaying);
    }

    // 暂停、菜单、结算时捣蛋鬼也停住，否则会在暂停界面里继续走动甚至撞人
    for (AXiaomaMechanism* Mech : Mechanisms)
    {
        if (AXiaomaPatroller* Patroller = Cast<AXiaomaPatroller>(Mech))
        {
            Patroller->SetPatrolEnabled(bPlaying);
        }
    }

    APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0);
    if (Controller && BoardCamera)
    {
        const FVector Framing = bMenu ? FVector(235.f, 0.f, 0.f) : FVector::ZeroVector;
        BoardCamera->SetActorLocationAndRotation(TableCamera + Framing, (TableFocus - TableCamera).Rotation());
        Controller->SetViewTargetWithBlend(BoardCamera, 0.25f);
    }

    if (Board && bMenu && !Levels.IsEmpty())
    {
        const FXiaomaLevel& Preview = Levels[0];
        TArray<uint8> PreviewCells;
        PreviewCells.Init(0, FXiaomaPuzzle::CellCount);
        Board->BuildBoard(Preview);
        Board->RefreshBoard(Preview, PreviewCells);
        Board->SetHighlightedCell(INDEX_NONE);
        float SurfaceZ = 0.f;
        int32 ReadyCells = 0;
        for (int32 Cell = 0; Cell < FXiaomaPuzzle::CellCount; ++Cell)
        {
            ReadyCells += Board->TryGetSettledCellSurfaceZ(Cell, SurfaceZ) ? 1 : 0;
        }
        UE_LOG(LogTemp, Display, TEXT("Menu board ready: %d/%d cells"), ReadyCells, FXiaomaPuzzle::CellCount);
    }
    if (GameWidget)
    {
        GameWidget->Refresh();
    }
}

EXiaomaSummonMode AXiaomaGameMode::GetSummonMode() const
{
    const uint8 Val = Progress ? Progress->SummonMode : 0;
    return Val <= 2 ? static_cast<EXiaomaSummonMode>(Val) : EXiaomaSummonMode::HoldWheel;
}

void AXiaomaGameMode::CycleSummonMode()
{
    if (Progress)
    {
        Progress->SummonMode = (Progress->SummonMode + 1) % 3;
        SaveProgress();
        if (GameWidget) GameWidget->Refresh();
    }
}

EXiaomaTabCameraMode AXiaomaGameMode::GetTabCameraMode() const
{
    const uint8 Val = Progress ? Progress->TabCameraMode : 0;
    return Val == 1 ? EXiaomaTabCameraMode::Hold : EXiaomaTabCameraMode::Toggle;
}

void AXiaomaGameMode::CycleTabCameraMode()
{
    if (Progress)
    {
        Progress->TabCameraMode = (Progress->TabCameraMode + 1) % 2;
        bOverviewToggleState = false;
        SaveProgress();
        if (GameWidget) GameWidget->Refresh();
    }
}

int32 AXiaomaGameMode::GetQualityPreset() const
{
    return Progress ? FMath::Clamp(static_cast<int32>(Progress->QualityPreset), 0, 2) : 2;
}

void AXiaomaGameMode::CycleQualityPreset()
{
    const int32 Next = (GetQualityPreset() + 1) % 3;
    if (Progress)
    {
        Progress->QualityPreset = static_cast<uint8>(Next);
        SaveProgress();
    }
    ApplyQualityPreset(Next);
    if (GameWidget) GameWidget->Refresh();
}

void AXiaomaGameMode::ApplyQualityPreset(int32 Preset)
{
    const int32 Clamped = FMath::Clamp(Preset, 0, 2);
    ActiveQualityPreset = Clamped;
    if (StylizedPPV)
    {
        const bool bLow = (Clamped == 0);
        StylizedPPV->Settings.bOverride_BloomIntensity = !bLow;
        StylizedPPV->Settings.BloomIntensity = bLow ? 0.f
            : (Clamped == 1 ? PastureBloomMedium : PastureBloomHigh);
        StylizedPPV->Settings.bOverride_DepthOfFieldFstop = !bLow;
    }
    if (UWorld* World = GetWorld())
    {
        if (GEngine && !IsRunningCommandlet())
        {
            if (Clamped == 0)
            {
                GEngine->Exec(World, TEXT("sg.ShadowQuality 0"));
                GEngine->Exec(World, TEXT("sg.PostProcessQuality 0"));
                GEngine->Exec(World, TEXT("sg.EffectsQuality 0"));
                GEngine->Exec(World, TEXT("sg.AntiAliasingQuality 0"));
                GEngine->Exec(World, TEXT("r.AntiAliasingMethod 2"));
                GEngine->Exec(World, TEXT("r.BloomQuality 0"));
                GEngine->Exec(World, TEXT("r.DepthOfFieldQuality 0"));
                GEngine->Exec(World, TEXT("r.ScreenPercentage 75"));
            }
            else if (Clamped == 1)
            {
                GEngine->Exec(World, TEXT("sg.ShadowQuality 1"));
                GEngine->Exec(World, TEXT("sg.PostProcessQuality 1"));
                GEngine->Exec(World, TEXT("sg.EffectsQuality 1"));
                GEngine->Exec(World, TEXT("sg.AntiAliasingQuality 1"));
                GEngine->Exec(World, TEXT("r.AntiAliasingMethod 2"));
                GEngine->Exec(World, TEXT("r.BloomQuality 3"));
                GEngine->Exec(World, TEXT("r.DepthOfFieldQuality 1"));
                GEngine->Exec(World, TEXT("r.ScreenPercentage 100"));
            }
            else
            {
                GEngine->Exec(World, TEXT("sg.ShadowQuality 3"));
                GEngine->Exec(World, TEXT("sg.PostProcessQuality 3"));
                GEngine->Exec(World, TEXT("sg.EffectsQuality 2"));
                GEngine->Exec(World, TEXT("sg.AntiAliasingQuality 2"));
                GEngine->Exec(World, TEXT("r.AntiAliasingMethod 4"));
                GEngine->Exec(World, TEXT("r.BloomQuality 5"));
                GEngine->Exec(World, TEXT("r.DepthOfFieldQuality 2"));
                GEngine->Exec(World, TEXT("r.ScreenPercentage 100"));
            }
        }
    }
}

void AXiaomaGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (BenchOutPath.IsEmpty())
    {
        return;
    }
    if (BenchWarmupFrames > 0)
    {
        --BenchWarmupFrames;
        return;
    }
    BenchFrameTimes.Add(DeltaSeconds);
    if (BenchFrameTimes.Num() >= BenchTargetFrames)
    {
        double Sum = 0.0;
        for (float Dt : BenchFrameTimes)
        {
            Sum += Dt;
        }
        const double AvgMs = (Sum / BenchFrameTimes.Num()) * 1000.0;
        const double AvgFps = AvgMs > 0.001 ? 1000.0 / AvgMs : 0.0;
        TArray<float> Sorted = BenchFrameTimes;
        Sorted.Sort();
        const int32 P99Idx = FMath::Clamp(FMath::FloorToInt(Sorted.Num() * 0.99f), 0, Sorted.Num() - 1);
        const double P99Ms = Sorted[P99Idx] * 1000.0;
        const FIntPoint ViewportSize = GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport
            ? GEngine->GameViewport->Viewport->GetSizeXY() : FIntPoint::ZeroValue;
        const FString Summary = FString::Printf(
            TEXT("Quality=%d Viewport=%dx%d Frames=%d AvgFPS=%.2f AvgFrameMs=%.2f P99FrameMs=%.2f\n"),
            ActiveQualityPreset, ViewportSize.X, ViewportSize.Y, BenchFrameTimes.Num(), AvgFps, AvgMs, P99Ms);
        FFileHelper::SaveStringToFile(Summary, *BenchOutPath);
        BenchOutPath.Empty();
        FPlatformMisc::RequestExit(false);
    }
}

void AXiaomaGameMode::StartRebind(EXiaomaBindAction Action)
{
    PendingRebind = Action;
    if (GameWidget) GameWidget->Refresh();
}

void AXiaomaGameMode::CancelRebind()
{
    PendingRebind = EXiaomaBindAction::None;
    if (GameWidget) GameWidget->Refresh();
}

void AXiaomaGameMode::FinishRebind(const FKey& NewKey)
{
    if (!Progress || PendingRebind == EXiaomaBindAction::None || !NewKey.IsValid())
    {
        PendingRebind = EXiaomaBindAction::None;
        return;
    }
    const FName KeyName = NewKey.GetFName();
    switch (PendingRebind)
    {
    case EXiaomaBindAction::Interact: Progress->KeyInteract = KeyName; break;
    case EXiaomaBindAction::Mark:     Progress->KeyMark = KeyName; break;
    case EXiaomaBindAction::Overview: Progress->KeyOverview = KeyName; break;
    case EXiaomaBindAction::Hint:     Progress->KeyHint = KeyName; break;
    case EXiaomaBindAction::Undo:     Progress->KeyUndo = KeyName; break;
    default: break;
    }
    PendingRebind = EXiaomaBindAction::None;
    SaveProgress();
    if (GameWidget) GameWidget->Refresh();
}

void AXiaomaGameMode::ResetDefaultKeys()
{
    if (Progress)
    {
        Progress->KeyInteract = EKeys::E.GetFName();
        Progress->KeyMark = EKeys::F.GetFName();
        Progress->KeyOverview = EKeys::Tab.GetFName();
        Progress->KeyHint = EKeys::H.GetFName();
        Progress->KeyUndo = EKeys::Z.GetFName();
        PendingRebind = EXiaomaBindAction::None;
        SaveProgress();
        if (GameWidget) GameWidget->Refresh();
    }
}

FKey AXiaomaGameMode::GetKeyForAction(EXiaomaBindAction Action) const
{
    if (!Progress)
    {
        switch (Action)
        {
        case EXiaomaBindAction::Interact: return EKeys::E;
        case EXiaomaBindAction::Mark:     return EKeys::F;
        case EXiaomaBindAction::Overview: return EKeys::Tab;
        case EXiaomaBindAction::Hint:     return EKeys::H;
        case EXiaomaBindAction::Undo:     return EKeys::Z;
        default: return EKeys::Invalid;
        }
    }
    FName Name = NAME_None;
    switch (Action)
    {
    case EXiaomaBindAction::Interact: Name = Progress->KeyInteract; break;
    case EXiaomaBindAction::Mark:     Name = Progress->KeyMark; break;
    case EXiaomaBindAction::Overview: Name = Progress->KeyOverview; break;
    case EXiaomaBindAction::Hint:     Name = Progress->KeyHint; break;
    case EXiaomaBindAction::Undo:     Name = Progress->KeyUndo; break;
    default: break;
    }
    const FKey Result(Name);
    return Result.IsValid() ? Result : EKeys::E;
}

void AXiaomaGameMode::ShowMenu() { SetScreen(EXiaomaScreen::Menu); }
void AXiaomaGameMode::ShowLevelSelect() { SetScreen(EXiaomaScreen::LevelSelect); }
void AXiaomaGameMode::ShowSettings()
{
    if (Screen != EXiaomaScreen::Settings)
    {
        PendingRebind = EXiaomaBindAction::None;
        ReturnFromSettingsScreen = Screen;
        SetScreen(EXiaomaScreen::Settings);
    }
}
void AXiaomaGameMode::CloseSettings()
{
    PendingRebind = EXiaomaBindAction::None;
    SaveProgress();
    SetScreen(ReturnFromSettingsScreen == EXiaomaScreen::Paused ? EXiaomaScreen::Paused : EXiaomaScreen::Menu);
}
bool AXiaomaGameMode::IsFullscreen() const
{
    if (GEngine)
    {
        if (const UGameUserSettings* Settings = GEngine->GetGameUserSettings())
        {
            return Settings->GetFullscreenMode() != EWindowMode::Windowed;
        }
    }
    return false;
}
void AXiaomaGameMode::ToggleFullscreen()
{
    if (!GEngine)
    {
        return;
    }
    if (UGameUserSettings* Settings = GEngine->GetGameUserSettings())
    {
        if (Settings->GetFullscreenMode() == EWindowMode::Windowed)
        {
            const FIntPoint DesktopRes = Settings->GetDesktopResolution();
            if (DesktopRes.X > 0 && DesktopRes.Y > 0)
            {
                Settings->SetScreenResolution(DesktopRes);
            }
            Settings->SetFullscreenMode(EWindowMode::WindowedFullscreen);
        }
        else
        {
            Settings->SetScreenResolution(FIntPoint(1280, 720));
            Settings->SetFullscreenMode(EWindowMode::Windowed);
        }
        Settings->ApplySettings(false);
        Settings->SaveSettings();
    }
    if (GameWidget)
    {
        GameWidget->Refresh();
    }
}
void AXiaomaGameMode::PauseGame()
{
    if (Screen == EXiaomaScreen::Playing)
    {
        SetScreen(EXiaomaScreen::Paused);
    }
}
void AXiaomaGameMode::ResumeGame()
{
    if (Screen == EXiaomaScreen::Paused)
    {
        BoardInputReadyAt = FPlatformTime::Seconds() + 0.20;
        SetScreen(EXiaomaScreen::Playing);
    }
}

void AXiaomaGameMode::ClearAdventureActors()
{
    for (AXiaomaMechanism* Mech : Mechanisms)
    {
        if (Mech) Mech->Destroy();
    }
    Mechanisms.Reset();

    for (AXiaomaPickup* Pickup : Pickups)
    {
        if (Pickup) Pickup->Destroy();
    }
    Pickups.Reset();

    if (IceField)
    {
        IceField->Destroy();
        IceField = nullptr;
    }
}

void AXiaomaGameMode::SpawnAdventureActors()
{
    ClearAdventureActors();
    const FXiaomaLevel* Level = GetCurrentLevel();
    if (!Level || !Board)
    {
        return;
    }
    // 冰面只是地形装饰，先铺好再放机关，读档/撤销都不用管它
    if (Level->Adventure.Ice.Num() > 0)
    {
        IceField = GetWorld()->SpawnActor<AXiaomaIceField>(AXiaomaIceField::StaticClass());
        if (IceField)
        {
            IceField->SetupIce(Level->Adventure.Ice, Board);
        }
    }
    for (const FIntPoint& ObstacleCell : Level->Adventure.Obstacles)
    {
        AXiaomaObstacle* Obstacle = GetWorld()->SpawnActor<AXiaomaObstacle>(AXiaomaObstacle::StaticClass());
        if (Obstacle)
        {
            // 按格子序号轮换外观，让同一关里不出现一模一样的石头
            const int32 Variant = ObstacleCell.X * FXiaomaPuzzle::Size + ObstacleCell.Y;
            Obstacle->SetupObstacle(ObstacleCell, Board->GetCellWorldLocation(ObstacleCell), Variant);
            Mechanisms.Add(Obstacle);
        }
    }
    for (const FXiaomaChestDef& ChestDef : Level->Adventure.Chests)
    {
        AXiaomaChest* Chest = GetWorld()->SpawnActor<AXiaomaChest>(AXiaomaChest::StaticClass());
        if (Chest)
        {
            Chest->SetupChest(ChestDef, Board->GetCellWorldLocation(ChestDef.Cell));
            Chest->SetOnOpened(FXiaomaChestOpenedDelegate::CreateUObject(
                this, &AXiaomaGameMode::OnChestOpened));
            Chest->SetOnNotice(FXiaomaChestNoticeDelegate::CreateUObject(
                this, &AXiaomaGameMode::OnChestNotice));
            Mechanisms.Add(Chest);
        }
    }
    // 木箱排在宝箱之后：撤销/读档按 Mechanisms 下标配位，顺序必须与存档一致
    for (const FXiaomaBoxDef& BoxDef : Level->Adventure.Boxes)
    {
        AXiaomaPushBox* Box = GetWorld()->SpawnActor<AXiaomaPushBox>(AXiaomaPushBox::StaticClass());
        if (Box)
        {
            Box->SetupBox(BoxDef.Cell, Board->GetCellWorldLocation(BoxDef.Cell));
            Mechanisms.Add(Box);
        }
    }
    for (const FXiaomaItemDef& ItemDef : Level->Adventure.Items)
    {
        AXiaomaPickup* Pickup = GetWorld()->SpawnActor<AXiaomaPickup>(AXiaomaPickup::StaticClass());
        if (Pickup)
        {
            Pickup->SetupPickup(ItemDef, Board->GetCellWorldLocation(ItemDef.Cell));
            Pickup->SetOnCollected(FXiaomaPickupCollectedDelegate::CreateUObject(
                this, &AXiaomaGameMode::OnPickupCollected));
            Pickups.Add(Pickup);
        }
    }
    for (const FXiaomaPatrolDef& PatrolDef : Level->Adventure.Patrols)
    {
        AXiaomaPatroller* Patroller = GetWorld()->SpawnActor<AXiaomaPatroller>(AXiaomaPatroller::StaticClass());
        if (Patroller)
        {
            Patroller->SetupPatroller(PatrolDef, Board, Herdsman);
            Patroller->SetOnHitHerdsman(FXiaomaPatrollerHitDelegate::CreateUObject(
                this, &AXiaomaGameMode::OnPatrollerHitHerdsman));
            Mechanisms.Add(Patroller);
        }
    }
    // 木桥排在最后生成：机关的 SaveState 是按 Mechanisms 下标写进存档的，
    // 新类型只有往后追加，老关卡（没有桥）的存档下标才不会被顶歪
    for (const FIntPoint& BridgeCell : Level->Adventure.Bridges)
    {
        AXiaomaBridge* Bridge = GetWorld()->SpawnActor<AXiaomaBridge>(AXiaomaBridge::StaticClass());
        if (Bridge)
        {
            // 连着别的桥格就按"沿列延伸"铺板，孤立一格就随便取一种
            const bool bAlongColumns = Level->Adventure.Bridges.Contains(FIntPoint(BridgeCell.X, BridgeCell.Y - 1))
                || Level->Adventure.Bridges.Contains(FIntPoint(BridgeCell.X, BridgeCell.Y + 1));
            Bridge->SetupBridge(BridgeCell, Board->GetCellWorldLocation(BridgeCell), Board, bAlongColumns);
            Bridge->SetOnStepped(FXiaomaBridgeSteppedDelegate::CreateUObject(
                this, &AXiaomaGameMode::OnBridgeStepped));
            Bridge->SetOnCollapsing(FXiaomaBridgeCollapsingDelegate::CreateUObject(
                this, &AXiaomaGameMode::OnBridgeCollapsing));
            Mechanisms.Add(Bridge);
        }
    }
    // 围栏同样排在最后（木桥之后）：机关状态按 Mechanisms 下标写进存档，
    // 新类型只往后追加，老关卡没有围栏，已有续局的下标才不会被顶歪
    for (const FXiaomaGateDef& GateDef : Level->Adventure.Gates)
    {
        TArray<FIntPoint> RegionCells;
        for (int32 Row = 0; Row < FXiaomaPuzzle::Size; ++Row)
        {
            for (int32 Column = 0; Column < FXiaomaPuzzle::Size; ++Column)
            {
                if (Level->RegionAt(Row, Column) == GateDef.Region)
                {
                    RegionCells.Add(FIntPoint(Row, Column));
                }
            }
        }
        // 空区域不生成：否则场上会留一块踩了没反应的踏板
        if (RegionCells.Num() == 0)
        {
            continue;
        }
        AXiaomaGate* Gate = GetWorld()->SpawnActor<AXiaomaGate>(AXiaomaGate::StaticClass());
        if (Gate)
        {
            Gate->SetupGate(GateDef, RegionCells, Board);
            Gate->SetOnOpened(FXiaomaGateOpenedDelegate::CreateUObject(
                this, &AXiaomaGameMode::OnGateOpened));
            Mechanisms.Add(Gate);
        }
    }
    // 教学告示石碑无可变状态，追加在有状态机关之后，不改变既有快照顺序
    for (const FXiaomaSteleDef& SteleDef : Level->Adventure.Steles)
    {
        AXiaomaStele* Stele = GetWorld()->SpawnActor<AXiaomaStele>(AXiaomaStele::StaticClass());
        if (Stele)
        {
            Stele->SetupStele(SteleDef, Board->GetCellWorldLocation(SteleDef.Cell));
            Mechanisms.Add(Stele);
        }
    }
    NotifyMechanismsBoardChanged();
    RefreshPushPlates(false);
}

void AXiaomaGameMode::StartLevel(int32 LevelNumber)
{
    if (!Levels.IsValidIndex(LevelNumber - 1) || LevelNumber > GetUnlockedLevel())
    {
        return;
    }
    CurrentLevelIndex = LevelNumber - 1;
    RestoreTimeDilation();
    SkipIntroSequence();
    const FXiaomaLevel& Level = Levels[CurrentLevelIndex];
    const bool bResume = CanResumeActiveRound(Level);
    // 「继续游戏」要回到玩家真正玩到的地方，不能靠解锁进度猜
    Progress->LastPlayedLevel = LevelNumber;

    HintsUsed = bResume ? Progress->ActiveHintsUsed : 0;
    SummonsUsed = 0;
    WrongAttempts = bResume ? Progress->ActiveWrongAttempts : 0;
    CurrentLives = bResume ? FMath::Clamp(Progress->Lives, 1, 5) : Level.Adventure.StartLives;
    StepCount = 0;
    HintTokens = 0;
    PettedMask = 0;
    bHasClover = false;
    bOverviewToggleState = false;
    bRoundDirty = false;
    if (Herdsman) Herdsman->ClearCelebrateAnim();

    if (bResume)
    {
        Cells = Progress->ActiveCells;
        UndoHistory.Reset();
    }
    else
    {
        ResetBoard();
    }

    if (Board)
    {
        Board->BuildBoard(Level);
    }
    SpawnAdventureActors();

    // 续局时回到上次站的位置，而不是一律回起点
    FIntPoint SpawnCell = Level.Adventure.StartCell;
    if (bResume && Progress->ActiveHerdsmanCell.X >= 0 && Progress->ActiveHerdsmanCell.Y >= 0)
    {
        SpawnCell = Progress->ActiveHerdsmanCell;
    }

    if (Herdsman)
    {
        Herdsman->SetCellBlockedPredicate([this](FIntPoint Cell) { return IsCellBlocked(Cell); });
        Herdsman->SetCellPushHandler(FXiaomaHerdsmanPushDelegate::CreateUObject(
            this, &AXiaomaGameMode::TryPushBoxAtCell));
        // 冰面：踩上去就滑，判定表只看当前关的 ice 列表
        Herdsman->SetIcePredicate([this](FIntPoint Cell) { return IsIceCell(Cell); });
        Herdsman->TeleportToCell(SpawnCell);
        if (Board)
        {
            Board->SetHighlightedCell(Herdsman->GetCurrentCellIndex());
        }
    }

    if (bResume)
    {
        // 机关与道具是在 SpawnAdventureActors 里新建的，必须等它们都就位后再贴存档状态
        RestoreActiveRound(Level);
    }
    // 读档把主角放到上次站的位置，桥要知道人是不是正好站在它上面
    SyncBridgeOccupancy();
    // 存档若留下"人在围栏里、门却关着"的组合，这里直接开门，别让人卡死
    EnsureGateConsistency();

    const FString KeyE = GetKeyForAction(EXiaomaBindAction::Interact).GetDisplayName().ToString();
    const FString KeyF = GetKeyForAction(EXiaomaBindAction::Mark).GetDisplayName().ToString();
    const FString KeyTab = GetKeyForAction(EXiaomaBindAction::Overview).GetDisplayName().ToString();
    const TCHAR* InteractHint = (GetSummonMode() != EXiaomaSummonMode::HoldWheel && GetSummonMode() != EXiaomaSummonMode::ToggleWheel)
        ? TEXT("召唤/请回小马、读碑或开箱")
        : TEXT("打开轮盘、读碑或开箱");
    StatusMessage = FString::Printf(TEXT("WASD 移动，%s %s，%s 标记排除，%s 看全局"),
        *KeyE, InteractHint, *KeyF, *KeyTab);
    BoardInputReadyAt = FPlatformTime::Seconds() + 0.25;
    SetScreen(EXiaomaScreen::Playing);
    RefreshBoardAndUI(false);
    FString ShotOutArg;
    const bool bHasShotOut = FParse::Value(FCommandLine::Get(), TEXT("ShotOut="), ShotOutArg) && !ShotOutArg.IsEmpty();
    const bool bSkipIntro = IsRunningCommandlet() || GIsAutomationTesting
        || bHasShotOut
        || FParse::Param(FCommandLine::Get(), TEXT("Overview"));
    if (Board && !bSkipIntro)
    {
        Board->StartIntroSequence();
        if (BoardCamera)
        {
            const FVector IntroStart = TableCamera + FVector(0.f, -150.f, 220.f);
            BoardCamera->SetActorLocationAndRotation(IntroStart, (TableFocus - IntroStart).Rotation());
            TSharedRef<float> ElapsedPtr = MakeShared<float>(0.f);
            GetWorldTimerManager().SetTimer(IntroCamTimerHandle, [this, IntroStart, ElapsedPtr]()
            {
                *ElapsedPtr += 0.016f;
                const float Alpha = FMath::Clamp(*ElapsedPtr / 1.15f, 0.f, 1.f);
                const float Smooth = FMath::InterpEaseOut(0.f, 1.f, Alpha, 2.2f);
                if (BoardCamera && Screen == EXiaomaScreen::Playing && !bOverviewToggleState)
                {
                    const FVector Pos = FMath::Lerp(IntroStart, TableCamera, Smooth);
                    BoardCamera->SetActorLocationAndRotation(Pos, (TableFocus - Pos).Rotation());
                }
                if (Alpha >= 1.f)
                {
                    GetWorldTimerManager().ClearTimer(IntroCamTimerHandle);
                }
            }, 0.016f, true);
        }
    }
    SaveProgress();
}

void AXiaomaGameMode::ResetBoard()
{
    Cells.Init(0, FXiaomaPuzzle::CellCount);
    UndoHistory.Reset();
}

void AXiaomaGameMode::PushUndoSnapshot()
{
    FXiaomaUndoSnapshot Snap;
    Snap.Cells = Cells;
    Snap.HerdsmanCell = Herdsman ? Herdsman->GetCurrentCell() : FIntPoint(5, 0);
    Snap.StepCount = StepCount;
    Snap.SummonsUsed = SummonsUsed;
    Snap.Lives = CurrentLives;
    Snap.HintTokens = HintTokens;
    Snap.bHasClover = bHasClover;
    for (const AXiaomaPickup* Pickup : Pickups)
    {
        Snap.PickupCollected.Add(Pickup ? Pickup->IsCollected() : false);
    }
    for (const AXiaomaMechanism* Mech : Mechanisms)
    {
        TArray<uint8> State;
        if (Mech) Mech->SaveState(State);
        Snap.MechanismStates.Add(MoveTemp(State));
    }
    UndoHistory.Add(MoveTemp(Snap));
    // 冰面上每滑一次都要压一条，长时间游玩会把历史堆得很长，给个上限
    constexpr int32 MaxUndoHistory = 200;
    if (UndoHistory.Num() > MaxUndoHistory)
    {
        UndoHistory.RemoveAt(0, UndoHistory.Num() - MaxUndoHistory);
    }
}

void AXiaomaGameMode::OnHerdsmanSlideBegin()
{
    if (Screen != EXiaomaScreen::Playing)
    {
        return;
    }
    // 此时主角刚站上第一块冰格、还没开始位移，快照停在这里正好是“重选方向”的位置
    PushUndoSnapshot();
    PlaySFX(TEXT("SFX_IceSlide"), true);
}

void AXiaomaGameMode::OnBridgeStepped(AXiaomaBridge* Bridge)
{
    if (Screen != EXiaomaScreen::Playing || !Bridge)
    {
        return;
    }
    // 记下"从哪一格上的桥"：塌陷后撤销要退到这里。此刻 Herdsman 的 CurrentCell 已经是桥格，
    // PreviousCell 还停在来路上，所以读得到。
    if (Herdsman)
    {
        const FIntPoint From = Herdsman->GetPreviousCell();
        Bridge->SetApproachCell(From != Bridge->GetBridgeCell() ? From : Bridge->GetBridgeCell());
    }
    // 只给提示，不压快照：桥还没塌，没有需要复原的东西；
    // 真正的撤销点由 OnBridgeCollapsing 在塌陷那一刻压，一次过桥只对应一条
    StatusMessage = TEXT("木桥只能走一次：离开这一格就塌了");
    if (GameWidget)
    {
        GameWidget->Refresh();
    }
}

void AXiaomaGameMode::OnBridgeCollapsing(AXiaomaBridge* Bridge)
{
    if (Screen != EXiaomaScreen::Playing || !Bridge)
    {
        return;
    }
    // 此刻桥还完好、人已经站到下一格：快照记的是"桥没塌"的那一瞬间
    PushUndoSnapshot();
    if (UndoHistory.Num() > 0)
    {
        // 把这条快照改成"过桥之前"：人退回来路上那一格，步数也退回上桥前。
        // 进桥格、离桥格正好两步，所以从当前步数减 2；这样一次撤销 = 这次过桥没发生，
        // 桥恢复、人和步数都回到原样，可以换条路再走。
        FXiaomaUndoSnapshot& Snap = UndoHistory.Last();
        const FIntPoint From = Bridge->GetApproachCell();
        // 连环木桥：上桥格本身可能是另一座已经塌掉的桥，那就别把人塞进坑里，保留原落点
        bool bApproachIsPit = false;
        for (const AXiaomaMechanism* Mech : Mechanisms)
        {
            if (Mech && Mech != Bridge && Mech->BlocksCell(From))
            {
                bApproachIsPit = true;
                break;
            }
        }
        if (!bApproachIsPit)
        {
            Snap.HerdsmanCell = From;
            Snap.StepCount = FMath::Max(0, Snap.StepCount - 2);
        }
    }
    PlaySFX(TEXT("SFX_PushBox"), true);
    StatusMessage = TEXT("木桥塌了（按 Z 可以回到过桥前）");
}

void AXiaomaGameMode::SyncBridgeOccupancy()
{
    if (!Herdsman)
    {
        return;
    }
    // 只同步"人在不在桥上"。这里绝不能压快照：撤销会把状态恢复成快照里的样子，
    // 若此时人正好站在完好的桥上、又补压一条，栈顶就被"刚恢复的状态"占住，
    // 之后再按 Z 只是反复 pop/push 同一个状态，更早的历史永远走不到。
    const FIntPoint Cell = Herdsman->GetCurrentCell();
    for (AXiaomaMechanism* Mech : Mechanisms)
    {
        if (AXiaomaBridge* Bridge = Cast<AXiaomaBridge>(Mech))
        {
            Bridge->SyncHerdsmanCell(Cell);
        }
    }
}

void AXiaomaGameMode::OnGateOpened(AXiaomaGate* Gate)
{
    if (Screen != EXiaomaScreen::Playing || !Gate)
    {
        return;
    }
    // 此刻门还关着：快照记的是"没开门"的那一瞬间，按 Z 能把门关回去
    PushUndoSnapshot();
    if (UndoHistory.Num() > 0)
    {
        // 把这条快照改成"踩开关之前"：人退回上一格、步数退回上一步。
        // 踩开关那一步在 OnHerdsmanCellChanged 里已经计入，所以减 1 正好抵消；
        // 这样一次撤销 = 这次开门没发生，门复原、人和步数一起回去。
        FXiaomaUndoSnapshot& Snap = UndoHistory.Last();
        const FIntPoint From = Herdsman ? Herdsman->GetPreviousCell() : Gate->GetSwitchCell();
        if (From != Gate->GetSwitchCell())
        {
            Snap.HerdsmanCell = From;
            Snap.StepCount = FMath::Max(0, Snap.StepCount - 1);
        }
    }
    PlaySFX(TEXT("SFX_OpenChest"), true);
    StatusMessage = TEXT("围栏打开了，这个色区现在可以进去（按 Z 可以回到踩开关之前）");
    if (GameWidget)
    {
        GameWidget->Refresh();
    }
}

void AXiaomaGameMode::EnsureGateConsistency()
{
    if (!Herdsman)
    {
        return;
    }
    // 只在"人已经在栏内、门却关着"时动手：这是存档不一致才会出现的组合，
    // 开门不广播、不压快照，恢复路径上绝不能往历史栈里塞东西
    const FIntPoint Cell = Herdsman->GetCurrentCell();
    for (AXiaomaMechanism* Mech : Mechanisms)
    {
        if (AXiaomaGate* Gate = Cast<AXiaomaGate>(Mech))
        {
            if (!Gate->IsOpen() && Gate->IsRegionCell(Cell))
            {
                Gate->ForceOpen();
            }
        }
    }
}


void AXiaomaGameMode::OnHerdsmanCellChanged(FIntPoint NewCell)
{
    if (Screen != EXiaomaScreen::Playing)
    {
        return;
    }
    ++StepCount;
    PlaySFX(TEXT("SFX_Step"), true);
    if (Board)
    {
        Board->SetHighlightedCell(NewCell.X * FXiaomaPuzzle::Size + NewCell.Y);
    }
    for (AXiaomaMechanism* Mech : Mechanisms)
    {
        if (Mech) Mech->OnHerdsmanEnterCell(NewCell);
    }
    for (AXiaomaPickup* Pickup : Pickups)
    {
        if (Pickup) Pickup->OnHerdsmanEnterCell(NewCell);
    }
    if (GameWidget)
    {
        GameWidget->Refresh();
    }
    // 走格子会改步数、踩亮符文、拾取道具，这些都不经过其他存档点，只能在这里标脏后节流落盘
    bRoundDirty = true;
    if (FPlatformTime::Seconds() - LastRoundSaveAt >= RoundSaveIntervalSeconds)
    {
        SaveProgress();
    }
}

void AXiaomaGameMode::InteractPressed()
{
    if (Screen != EXiaomaScreen::Playing || !Herdsman || FPlatformTime::Seconds() < BoardInputReadyAt)
    {
        return;
    }
    if (bWheelOpen)
    {
        if (GetSummonMode() == EXiaomaSummonMode::ToggleWheel)
        {
            CloseSummonWheel();
        }
        return;
    }

    const FIntPoint Cell = Herdsman->GetCurrentCell();
    for (AXiaomaMechanism* Mech : Mechanisms)
    {
        if (Mech && Mech->TryInteract(Cell))
        {
            if (const AXiaomaChest* Chest = Cast<AXiaomaChest>(Mech))
            {
                // 石碑格可能属于任何一段（组合宝箱里前一段的石碑也要能念），
                // 所以这里问 Chest 要"这一格是哪段石碑"，而不是只看第一段。
                const FXiaomaChestStage* SteleStage = Chest->FindSteleStage(Cell);
                bool bShowPrompt = false;
                if (!Chest->IsClaimed() && SteleStage && !SteleStage->ClueText.IsEmpty())
                {
                    // 站在石碑上按 E：念出线索，代替轮盘
                    StatusMessage = FString::Printf(TEXT("石碑：%s"), *SteleStage->ClueText);
                    bShowPrompt = true;
                }
                else if (!Chest->IsClaimed())
                {
                    const FString Prompt = Chest->BuildPrompt();
                    if (!Prompt.IsEmpty())
                    {
                        StatusMessage = Prompt;
                        bShowPrompt = true;
                    }
                }
                if (bShowPrompt && GameWidget)
                {
                    GameWidget->Refresh();
                }
            }
            else if (const AXiaomaStele* Stele = Cast<AXiaomaStele>(Mech))
            {
                StatusMessage = FString::Printf(TEXT("石碑：%s"), *Stele->GetText());
                PlaySFX(TEXT("SFX_UIClick"), true);
                if (GameWidget)
                {
                    GameWidget->Refresh();
                }
            }
            return;
        }
    }

    const FXiaomaLevel* Level = GetCurrentLevel();
    if (!Level)
    {
        return;
    }
    const int32 Idx = Cell.X * FXiaomaPuzzle::Size + Cell.Y;

    // 障碍格既不能站人也不能放马，轮盘直接不给开
    if (IsCellBlocked(Cell))
    {
        PlayFeedback(TEXT("Error"));
        StatusMessage = TEXT("这一格被障碍占住了，换个格子再召唤");
        if (GameWidget) GameWidget->Refresh();
        return;
    }

    // 模式 2：直接放置或请回当前地板颜色的小马
    if (GetSummonMode() == EXiaomaSummonMode::DirectRegion)
    {
        if (Cells[Idx] == 2)
        {
            OnWheelRecall();
        }
        else
        {
            const int32 RegionColour = Level->Regions[Idx];
            bool bAlreadyPlacedElsewhere = false;
            for (int32 I = 0; I < Cells.Num(); ++I)
            {
                if (I != Idx && Cells[I] == 2 && Level->Regions[I] == RegionColour)
                {
                    bAlreadyPlacedElsewhere = true;
                    break;
                }
            }
            if (bAlreadyPlacedElsewhere)
            {
                if (Board) Board->RejectStandbyPony(RegionColour);
                PlayFeedback(TEXT("Error"));
                StatusMessage = TEXT("该颜色的小马已在棋盘上，请先请回");
                if (GameWidget) GameWidget->Refresh();
            }
            else
            {
                OnWheelSelectColour(RegionColour);
            }
        }
        return;
    }

    if (!SummonWheel)
    {
        return;
    }
    TArray<int32> PlacedCellByRegion;
    PlacedCellByRegion.Init(INDEX_NONE, FXiaomaPuzzle::Size);
    for (int32 I = 0; I < Cells.Num(); ++I)
    {
        if (Cells[I] == 2)
        {
            PlacedCellByRegion[Level->Regions[I]] = I;
        }
    }

    if (bOverviewToggleState || !SummonWheel || !Herdsman)
    {
        return;
    }
    bWheelOpen = true;
    Herdsman->SetMovementEnabled(false);
    SummonWheel->OpenWheel(PlacedCellByRegion, Cells[Idx] == 2, Level->Regions[Idx]);
    if (!SummonWheel->IsInViewport())
    {
        SummonWheel->AddToViewport(10);
    }
}

void AXiaomaGameMode::InteractReleased()
{
    if (bWheelOpen && GetSummonMode() == EXiaomaSummonMode::HoldWheel && SummonWheel)
    {
        SummonWheel->ConfirmHoveredSelection();
    }
}

void AXiaomaGameMode::CloseSummonWheel()
{
    bWheelOpen = false;
    if (SummonWheel && SummonWheel->IsInViewport())
    {
        SummonWheel->RemoveFromParent();
    }
    if (Herdsman && Screen == EXiaomaScreen::Playing)
    {
        Herdsman->SetMovementEnabled(true);
    }
}

void AXiaomaGameMode::OnWheelSelectColour(int32 ColourIndex)
{
    CloseSummonWheel();
    const FXiaomaLevel* Level = GetCurrentLevel();
    if (!Level || !Herdsman || Screen != EXiaomaScreen::Playing)
    {
        return;
    }
    const int32 Idx = Herdsman->GetCurrentCellIndex();
    if (!Cells.IsValidIndex(Idx))
    {
        return;
    }
    if (IsCellBlocked(Herdsman->GetCurrentCell()))
    {
        PlayFeedback(TEXT("Error"));
        StatusMessage = TEXT("这一格被障碍占住了，小马进不来");
        if (GameWidget) GameWidget->Refresh();
        return;
    }
    if (Level->Regions[Idx] != ColourIndex)
    {
        if (Board)
        {
            Board->RejectStandbyPony(ColourIndex);
        }
        PlayFeedback(TEXT("Error"));
        StatusMessage = TEXT("颜色与色区不符，小马摇头拒绝入驻");
        if (GameWidget) GameWidget->Refresh();
        return;
    }

    if (GetSummonsRemaining() == 0)
    {
        StatusMessage = TEXT("召唤次数已用完，可以撤销或重开本关");
        if (GameWidget) GameWidget->Refresh();
        return;
    }

    if (Board && Board->RequestRestingPonyExit(ColourIndex))
    {
        StatusMessage = TEXT("小马在休息中");
        if (GameWidget) GameWidget->Refresh();
        return;
    }

    PushUndoSnapshot();
    Cells[Idx] = 2;
    ++SummonsUsed;
    Herdsman->PlaySummonAnim();
    PlayFeedback(TEXT("Place"));
    StatusMessage = TEXT("已召唤小马入驻当前格");
    NotifyMechanismsBoardChanged();
    RefreshBoardAndUI(true, Idx, Herdsman->GetSummonWindupSeconds());
    SaveProgress();
}

void AXiaomaGameMode::OnWheelRecall()
{
    CloseSummonWheel();
    if (!Herdsman || Screen != EXiaomaScreen::Playing)
    {
        return;
    }
    const int32 Idx = Herdsman->GetCurrentCellIndex();
    if (Cells.IsValidIndex(Idx) && Cells[Idx] == 2)
    {
        PushUndoSnapshot();
        Cells[Idx] = 0;
        Herdsman->PlaySummonAnim();
        PlaySFX(TEXT("SFX_UIClick"), true);
        StatusMessage = TEXT("已请回小马到待命区");
        NotifyMechanismsBoardChanged();
        RefreshBoardAndUI(true, Idx, Herdsman->GetSummonWindupSeconds());
        SaveProgress();
    }
}

void AXiaomaGameMode::ToggleMarkAtCurrentCell()
{
    if (Screen != EXiaomaScreen::Playing || !Herdsman || bWheelOpen
        || FPlatformTime::Seconds() < BoardInputReadyAt)
    {
        return;
    }
    const int32 Idx = Herdsman->GetCurrentCellIndex();
    if (!Cells.IsValidIndex(Idx) || Cells[Idx] == 2)
    {
        return;
    }
    PushUndoSnapshot();
    Cells[Idx] = Cells[Idx] == 1 ? 0 : 1;
    PlaySFX(TEXT("SFX_Step"), true);
    StatusMessage = Cells[Idx] == 1 ? TEXT("已放置 X 排除标记") : TEXT("已清除 X 排除标记");
    // 捣蛋鬼要立刻知道标记变了：X 对它是路障
    NotifyMechanismsBoardChanged();
    RefreshBoardAndUI();
    SaveProgress();
}

void AXiaomaGameMode::ResetOverviewCamera(bool bInstant)
{
    bOverviewToggleState = false;
    if (Herdsman)
    {
        Herdsman->SetMovementEnabled(Screen == EXiaomaScreen::Playing && !bWheelOpen);
    }
    if (APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0))
    {
        if (BoardCamera)
        {
            BoardCamera->SetActorLocationAndRotation(TableCamera, (TableFocus - TableCamera).Rotation());
            Controller->SetViewTargetWithBlend(BoardCamera, bInstant ? 0.f : 0.30f);
        }
    }
}

void AXiaomaGameMode::OverviewPressed()
{
    if (Screen != EXiaomaScreen::Playing || bWheelOpen)
    {
        return;
    }
    const double Now = FPlatformTime::Seconds();
    if (Now - LastOverviewToggleAt < 0.25)
    {
        return;
    }
    LastOverviewToggleAt = Now;
    bOverviewToggleState = !bOverviewToggleState;

    if (Herdsman)
    {
        Herdsman->SetMovementEnabled(!bOverviewToggleState);
    }
    if (APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0))
    {
        ACameraActor* TargetCam = bOverviewToggleState ? OverviewCamera.Get() : BoardCamera.Get();
        if (TargetCam)
        {
            Controller->SetViewTargetWithBlend(TargetCam, 0.35f);
        }
    }
}

void AXiaomaGameMode::OverviewReleased()
{
    // 统一为纯 Toggle 模式，松开按键不再反向触发视角变化
}

void AXiaomaGameMode::PetPony(int32 ColourIndex)
{
    if (Screen != EXiaomaScreen::Playing || ColourIndex < 0 || ColourIndex >= 6)
    {
        return;
    }
    if (Board)
    {
        Board->PetPony(ColourIndex);
    }
    if (Herdsman)
    {
        Herdsman->PlayInteractAnim();
    }
    PlaySFX(TEXT("SFX_PetPony"), true);
    const int32 Bit = (1 << ColourIndex);
    if ((PettedMask & Bit) == 0 && Progress)
    {
        PettedMask |= Bit;
        ++Progress->Affection;
        StatusMessage = TEXT("轻抚了小马，好感度 +1");
        SaveProgress();
    }
    else
    {
        StatusMessage = TEXT("小马开心地跳了一下");
    }
    if (GameWidget)
    {
        GameWidget->Refresh();
    }
}

void AXiaomaGameMode::NotifyMechanismsBoardChanged()
{
    const FXiaomaLevel* Level = GetCurrentLevel();
    if (!Level)
    {
        return;
    }
    for (AXiaomaMechanism* Mech : Mechanisms)
    {
        if (Mech)
        {
            Mech->OnBoardChanged(*Level, Cells);
        }
    }
}

void AXiaomaGameMode::GrantItemReward(EXiaomaItemType ItemType, const TCHAR* SourceLabel)
{
    switch (ItemType)
    {
    case EXiaomaItemType::Hint:
        ++HintTokens;
        StatusMessage = FString::Printf(TEXT("%s：获得 1 颗提示星（按 H 使用）"), SourceLabel);
        break;
    case EXiaomaItemType::Apple:
        CurrentLives = FMath::Min(5, CurrentLives + 1);
        StatusMessage = FString::Printf(TEXT("%s：获得苹果，生命 +1"), SourceLabel);
        break;
    case EXiaomaItemType::Carrot:
        if (Herdsman) Herdsman->SetSpeedBoost(3.0f);
        StatusMessage = FString::Printf(TEXT("%s：获得胡萝卜，3 秒内移速提升！"), SourceLabel);
        break;
    case EXiaomaItemType::Clover:
        bHasClover = true;
        StatusMessage = FString::Printf(TEXT("%s：获得四叶草，可抵挡下一次扣命"), SourceLabel);
        break;
    }
    if (GameWidget)
    {
        GameWidget->Refresh();
    }
    SaveProgress();
}

void AXiaomaGameMode::OnChestOpened(EXiaomaItemType Reward, FIntPoint Cell, FString& OutMessage)
{
    PushUndoSnapshot();
    if (Herdsman)
    {
        Herdsman->PlayInteractAnim();
    }
    PlaySFX(TEXT("SFX_OpenChest"), false);
    GrantItemReward(Reward, TEXT("开启宝箱"));
}

void AXiaomaGameMode::OnChestNotice(const FString& Message, bool bPositive)
{
    StatusMessage = Message;
    PlayFeedback(bPositive ? TEXT("Place") : TEXT("Error"));
    if (GameWidget)
    {
        GameWidget->Refresh();
    }
}

void AXiaomaGameMode::OnPickupCollected(EXiaomaItemType ItemType, FIntPoint Cell)
{
    PushUndoSnapshot();
    PlaySFX(TEXT("SFX_Pickup"), true);
    GrantItemReward(ItemType, TEXT("拾取道具"));
}

void AXiaomaGameMode::OnPatrollerHitHerdsman(AXiaomaPatroller* Patroller)
{
    if (Screen != EXiaomaScreen::Playing || !Herdsman)
    {
        return;
    }
    const FXiaomaLevel* Level = GetCurrentLevel();
    if (!Level)
    {
        return;
    }
    // 先弹回起点再扣命：LoseLife 会立即落盘，存档里记的应该是弹回之后的位置
    Herdsman->TeleportToCell(Level->Adventure.StartCell);
    Herdsman->PlayHitAnim();
    // 传送不走"进入新格"，桥要是不跟着复位，下一步会误判"人刚离开桥"而把桥塌掉
    SyncBridgeOccupancy();
    // 被弹回起点本身就是惩罚，之前那几步不该还能按 Z 撤回来（四叶草抵挡时也一样）
    UndoHistory.Reset();
    PlaySFX(TEXT("SFX_Caught"), false);
    LoseLife(TEXT("被捣蛋鬼撞到了，弹回起点并失去一条生命"));
    // 弹回起点不走 OnCellChanged（否则白算一步），所以高亮和 HUD 只能手动补：
    // 不补的话生命数字停在撞击前、高亮留在被撞那格，要等玩家迈出下一步才一起刷新
    if (Board && Herdsman)
    {
        Board->SetHighlightedCell(Herdsman->GetCurrentCellIndex());
    }
    if (Screen == EXiaomaScreen::Playing && GameWidget)
    {
        GameWidget->Refresh();
    }
}

bool AXiaomaGameMode::CanBoxEnter(FIntPoint Cell, const AXiaomaMechanism* IgnoredBox) const
{
    if (Cell.X < 0 || Cell.X >= FXiaomaPuzzle::Size || Cell.Y < 0 || Cell.Y >= FXiaomaPuzzle::Size)
    {
        return false;
    }
    // 宝箱和石碑本身不阻挡走人，但木箱压上去会盖住它们，得单独排掉
    if (const FXiaomaLevel* Level = GetCurrentLevel())
    {
        for (const FXiaomaChestDef& Chest : Level->Adventure.Chests)
        {
            if (Chest.Cell == Cell)
            {
                return false;
            }
            // 组合宝箱的每一段都可能有石碑，全都不能压
            for (const FXiaomaChestStage& Stage : Chest.Stages)
            {
                if (Stage.SteleCell == Cell)
                {
                    return false;
                }
            }
        }
    }
    for (const AXiaomaMechanism* Mech : Mechanisms)
    {
        if (Mech && Mech != IgnoredBox && Mech->BlocksCell(Cell))
        {
            return false;
        }
    }
    // 没捡的道具被压住就再也拿不到了，直接不许推过去
    for (const AXiaomaPickup* Pickup : Pickups)
    {
        if (Pickup && !Pickup->IsCollected() && Pickup->GetCell() == Cell)
        {
            return false;
        }
    }
    return true;
}

bool AXiaomaGameMode::TryPushBoxAtCell(FIntPoint BoxCell, FIntPoint StepDelta)
{
    if (Screen != EXiaomaScreen::Playing || !Board)
    {
        return false;
    }
    AXiaomaPushBox* Box = nullptr;
    for (AXiaomaMechanism* Mech : Mechanisms)
    {
        AXiaomaPushBox* Candidate = Cast<AXiaomaPushBox>(Mech);
        if (Candidate && Candidate->GetCell() == BoxCell)
        {
            Box = Candidate;
            break;
        }
    }
    if (!Box)
    {
        return false;
    }
    const FIntPoint Target = BoxCell + StepDelta;
    if (!CanBoxEnter(Target, Box))
    {
        return false;
    }
    // 推箱会改机关状态，先压快照：此时主角还在箱子后面，撤销能完整回到推之前
    PushUndoSnapshot();
    Box->MoveToCell(Target, Board->GetCellWorldLocation(Target));
    PlaySFX(TEXT("SFX_PushBox"), true);
    RefreshPushPlates(true);
    bRoundDirty = true;
    if (GameWidget) GameWidget->Refresh();
    return true;
}

void AXiaomaGameMode::RefreshPushPlates(bool bAnnounce)
{
    const FXiaomaLevel* Level = GetCurrentLevel();
    if (!Level)
    {
        return;
    }
    for (AXiaomaMechanism* Mech : Mechanisms)
    {
        AXiaomaChest* Chest = Cast<AXiaomaChest>(Mech);
        // 组合宝箱只有当"当前这一段"是推箱时才看压力板，其余段这块板不存在
        if (!Chest || !Chest->IsPushStageActive())
        {
            continue;
        }
        const FIntPoint Plate = Chest->GetActivePlate();
        bool bPressed = false;
        for (const AXiaomaMechanism* Other : Mechanisms)
        {
            const AXiaomaPushBox* Box = Cast<AXiaomaPushBox>(Other);
            if (Box && Box->GetCell() == Plate)
            {
                bPressed = true;
                break;
            }
        }
        Chest->SetPlatePressed(bPressed);
        // 已推完就别再提示一次：箱子推上推下会反复刷新这块板
        if (bPressed && !Chest->IsActiveStageComplete() && !Chest->IsClaimed())
        {
            // 一次性锁存：之后把箱子推走也不会重新上锁
            Chest->UnlockByMechanism();
            if (bAnnounce)
            {
                PlayFeedback(TEXT("Win"));
                StatusMessage = TEXT("木箱压上了压力板，宝箱弹开了——走过去按 E 领取");
            }
        }
    }
}

void AXiaomaGameMode::LoseLife(const FString& Reason)
{
    if (!Progress)
    {
        return;
    }
    if (bHasClover)
    {
        bHasClover = false;
        PlayFeedback(TEXT("Place"));
        StatusMessage = TEXT("四叶草生效，抵挡了一次扣命！");
        if (GameWidget) GameWidget->Refresh();
        SaveProgress();
        return;
    }
    ++WrongAttempts;
    PlayFeedback(TEXT("Error"));
    // 这一命是真的扣掉了：撤销历史一起清空，否则撞一次鬼按个 Z 就能把命和位置都讨回来
    UndoHistory.Reset();
    CurrentLives = FMath::Max(0, CurrentLives - 1);
    Progress->Lives = CurrentLives;
    if (CurrentLives == 0)
    {
        Progress->WinStreak = 0;
        Progress->bHasActiveRound = false;
        StatusMessage = TEXT("生命值耗尽，再试一次吧");
        SetScreen(EXiaomaScreen::Lost);
    }
    else
    {
        StatusMessage = Reason;
    }
    SaveProgress();
}

void AXiaomaGameMode::Undo()
{
    if (Screen != EXiaomaScreen::Playing)
    {
        return;
    }
    if (UndoHistory.IsEmpty())
    {
        // 静默返回会让玩家以为按键失灵：撞鬼弹回起点后历史被清空，这里必须给个明确回应
        StatusMessage = TEXT("没有可以撤销的步骤（被撞回起点后这一步已经无法撤回）");
        if (GameWidget)
        {
            GameWidget->Refresh();
        }
        return;
    }
    if (bWheelOpen)
    {
        CloseSummonWheel();
    }
    const FXiaomaUndoSnapshot Snap = UndoHistory.Pop();
    PlaySFX(TEXT("SFX_UIClick"), true);
    Cells = Snap.Cells;
    StepCount = Snap.StepCount;
    SummonsUsed = Snap.SummonsUsed;
    CurrentLives = Snap.Lives;
    HintTokens = Snap.HintTokens;
    bHasClover = Snap.bHasClover;
    if (Herdsman)
    {
        Herdsman->TeleportToCell(Snap.HerdsmanCell);
        if (Board) Board->SetHighlightedCell(Herdsman->GetCurrentCellIndex());
    }
    for (int32 I = 0; I < Pickups.Num() && I < Snap.PickupCollected.Num(); ++I)
    {
        if (Pickups[I]) Pickups[I]->SetCollected(Snap.PickupCollected[I]);
    }
    for (int32 I = 0; I < Mechanisms.Num() && I < Snap.MechanismStates.Num(); ++I)
    {
        if (Mechanisms[I]) Mechanisms[I]->LoadState(Snap.MechanismStates[I]);
    }
    // Cells 被整体换掉了，捣蛋鬼缓存的标记格也要跟着更新
    NotifyMechanismsBoardChanged();
    // 撤销把主角搬回快照格，桥的"人还在桥上吗"得跟着重算，否则下一步会误塌
    SyncBridgeOccupancy();
    // 门的状态来自快照；万一快照组出了"人在栏内、门关着"，这里兜底开门
    EnsureGateConsistency();
    // 木箱可能被撤回到压力板之外，压力板视觉要跟着回去
    RefreshPushPlates(false);
    StatusMessage = TEXT("已撤销上一步");
    RefreshBoardAndUI(false);
    SaveProgress();
}

void AXiaomaGameMode::UseHint()
{
    if (Screen != EXiaomaScreen::Playing)
    {
        return;
    }
    if (HintTokens <= 0)
    {
        StatusMessage = TEXT("提示星不足，去解开场上的宝箱获取吧");
        if (GameWidget) GameWidget->Refresh();
        return;
    }
    const FXiaomaLevel* Level = GetCurrentLevel();
    if (!Level)
    {
        return;
    }
    const FIntPoint Cell = FXiaomaPuzzle::FindHint(*Level, Cells);
    if (Cell.X >= 0)
    {
        const int32 Index = Cell.X * FXiaomaPuzzle::Size + Cell.Y;
        if (Board && Board->RequestRestingPonyExit(Level->Regions[Index]))
        {
            StatusMessage = TEXT("小马在休息中");
            if (GameWidget) GameWidget->Refresh();
            return;
        }
        PushUndoSnapshot();
        --HintTokens;
        Cells[Index] = 2;
        ++HintsUsed;
        PlayFeedback(TEXT("Place"));
        StatusMessage = FString::Printf(TEXT("消耗 1 颗提示星：第 %d 行，第 %d 列"), Cell.X + 1, Cell.Y + 1);
        NotifyMechanismsBoardChanged();
        RefreshBoardAndUI(true, Index);
        SaveProgress();
    }
}

void AXiaomaGameMode::SubmitAnswer()
{
    if (Screen != EXiaomaScreen::Playing || !GetCurrentLevel())
    {
        return;
    }
    const FXiaomaLevel* Level = GetCurrentLevel();
    const EXiaomaBoardResult Result = FXiaomaPuzzle::CheckBoard(*Level, Cells, StatusMessage);
    if (Result == EXiaomaBoardResult::Invalid)
    {
        LoseLife(StatusMessage + TEXT("，失去一条生命"));
    }
    else if (Result == EXiaomaBoardResult::Solved)
    {
        const int32 Par = Level->Adventure.ParSteps;
        const int32 ChestTotal = GetChestCount();
        const int32 ChestOpened = GetOpenedChestCount();
        int32 Stars = 1;
        if (StepCount <= Par) ++Stars;
        // 第三颗星原本是「没用过提示」，但提示星本来就是解谜挣来的奖励，
        // 奖励拿来用还要扣星，等于让玩家不敢用。改成看「有没有把本关宝箱集齐」：
        // 开箱从可选补给变成三星必经，链式宝箱才有分量。
        // 没有宝箱的关（第 1、2 关）自动算集齐，否则永远拿不到三星。
        if (ChestOpened >= ChestTotal) ++Stars;

        LastEarnedStars = Stars;
        Progress->StarsByLevel[CurrentLevelIndex] = FMath::Max(
            Progress->StarsByLevel[CurrentLevelIndex], Stars);
        Progress->UnlockedLevel = FMath::Min(25,
            FMath::Max(Progress->UnlockedLevel, CurrentLevelIndex + 2));
        Progress->Affection += 5;
        ++Progress->WinStreak;
        PlayFeedback(TEXT("Win"));
        Progress->BestStreak = FMath::Max(Progress->BestStreak, Progress->WinStreak);
        Progress->bHasActiveRound = false;
        // 通关后「继续游戏」落到下一关；最后一关则停在最后一关
        Progress->LastPlayedLevel = FMath::Min(Levels.Num(), CurrentLevelIndex + 2);
        StatusMessage = FString::Printf(TEXT("通关！步数 %d/%d，宝箱 %d/%d，获得 %d 颗星，好感度 +5"),
            StepCount, Par, ChestOpened, ChestTotal, Stars);
        SetScreen(EXiaomaScreen::Won);
        if (Board)
        {
            Board->Celebrate();
        }
        if (Herdsman)
        {
            Herdsman->PlayCelebrateAnim();
        }
        AXiaomaParticleBurst::SpawnConfettiCelebration(GetWorld(), FVector(280.f, 280.f, 85.f));
        FString ShotOutSlowMo;
        const bool bHasShotOutSlowMo = FParse::Value(FCommandLine::Get(), TEXT("ShotOut="), ShotOutSlowMo) && !ShotOutSlowMo.IsEmpty();
        if (!IsRunningCommandlet() && !GIsAutomationTesting && !bHasShotOutSlowMo)
        {
            UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 0.35f);
            GetWorldTimerManager().SetTimer(SlowMoTimerHandle, this, &AXiaomaGameMode::RestoreTimeDilation, 0.16f, false);
        }
        SaveProgress();
    }
    RefreshBoardAndUI();
}

void AXiaomaGameMode::RestartLevel()
{
    // 允许局内、暂停弹窗、失败界面与结算界面点击「再试一次/重开」；仅在主菜单/选关/设置，或局内处于全局视角/轮盘打开时拦截
    const bool bAllowedScreen = (Screen == EXiaomaScreen::Playing
        || Screen == EXiaomaScreen::Paused
        || Screen == EXiaomaScreen::Lost
        || Screen == EXiaomaScreen::Won);
    if (!bAllowedScreen || (Screen == EXiaomaScreen::Playing && (bOverviewToggleState || bWheelOpen)))
    {
        return;
    }
    RestoreTimeDilation();
    if (Herdsman)
    {
        Herdsman->ClearCelebrateAnim();
    }
    const FXiaomaLevel* Level = GetCurrentLevel();
    if (!Level)
    {
        return;
    }
    CurrentLives = Level->Adventure.StartLives;
    Progress->Lives = CurrentLives;
    Progress->WinStreak = 0;
    StepCount = 0;
    HintTokens = 0;
    HintsUsed = 0;
    SummonsUsed = 0;
    WrongAttempts = 0;
    PettedMask = 0;
    bHasClover = false;
    bOverviewToggleState = false;
    ResetBoard();
    SpawnAdventureActors();
    if (Herdsman)
    {
        Herdsman->TeleportToCell(Level->Adventure.StartCell);
        if (Board) Board->SetHighlightedCell(Herdsman->GetCurrentCellIndex());
    }
    Progress->bHasActiveRound = false;
    StatusMessage = TEXT("已重开当前关卡");
    BoardInputReadyAt = FPlatformTime::Seconds() + 0.25;
    SetScreen(EXiaomaScreen::Playing);
    RefreshBoardAndUI(false);
    SaveProgress();
}

void AXiaomaGameMode::NextLevel()
{
    if (CurrentLevelIndex + 1 < Levels.Num())
    {
        StartLevel(CurrentLevelIndex + 2);
    }
    else
    {
        ShowLevelSelect();
    }
}

void AXiaomaGameMode::RefreshBoardAndUI(bool bAnimatePonies, int32 AnimatedCell, float CastWindup)
{
    if (Board && GetCurrentLevel())
    {
        Board->RefreshBoard(*GetCurrentLevel(), Cells, bAnimatePonies, AnimatedCell, CastWindup);
    }
    if (GameWidget)
    {
        GameWidget->Refresh();
    }
}
