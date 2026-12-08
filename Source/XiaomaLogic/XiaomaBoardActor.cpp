#include "XiaomaBoardActor.h"
#include "XiaomaFX.h"
#include "XiaomaMaterials.h"
#include "XiaomaPalette.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StaticMesh.h"

namespace
{
constexpr float HopDuration = 0.38f;
constexpr float TravelDuration = 0.38f;
constexpr float RejectDuration = 0.45f;
constexpr float FlashDuration = 0.28f;
constexpr float TileBounceDuration = 0.24f;
const TCHAR* PonyAssetPaths[6] = {
    TEXT("/Game/Ponies/Pony_Blue.Pony_Blue"),
    TEXT("/Game/Ponies/Pony_Brown.Pony_Brown"),
    TEXT("/Game/Ponies/Pony_Pink.Pony_Pink"),
    TEXT("/Game/Ponies/Pony_Red.Pony_Red"),
    TEXT("/Game/Ponies/Pony_Yellow.Pony_Yellow"),
    TEXT("/Game/Ponies/Pony_Mint.Pony_Mint")
};

/**
 * 小马的显示与碰撞必须一起切换。
 * USceneComponent::SetVisibility 只影响渲染，隐藏的网格照样挡住 Visibility 射线，
 * 会在空格子上命中一匹不存在的小马（抚摸误触）。
 */
void SetPonyVisible(UStaticMeshComponent* Pony, bool bVisible)
{
    if (!Pony)
    {
        return;
    }
    Pony->SetVisibility(bVisible);
    Pony->SetCollisionEnabled(bVisible ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
}
}

AXiaomaBoardActor::AXiaomaBoardActor()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent = SceneRoot;
}

FVector AXiaomaBoardActor::GetStandbyLocation(int32 ColourIndex) const
{
    return FVector(30.f + ColourIndex * 100.f, 815.f, 10.f);
}

FVector AXiaomaBoardActor::GetCellWorldLocation(FIntPoint Cell) const
{
    const int32 Row = FMath::Clamp(Cell.X, 0, FXiaomaPuzzle::Size - 1);
    const int32 Column = FMath::Clamp(Cell.Y, 0, FXiaomaPuzzle::Size - 1);
    return GetActorLocation() + FVector((FXiaomaPuzzle::Size - 1 - Column) * 112.f,
        (FXiaomaPuzzle::Size - 1 - Row) * 112.f, 0.f);
}

void AXiaomaBoardActor::BuildBoard(const FXiaomaLevel& Level)
{
    if (Tiles.Num() > 0)
    {
        return;
    }
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UStaticMesh* RoundedTile = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Board/Tile.Tile"));
    UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UMaterialInterface* BaseMaterial = XiaomaMaterials::LoadTileBase();
    if (!Cube || !Sphere || !BaseMaterial)
    {
        UE_LOG(LogTemp, Error, TEXT("Could not load engine basic meshes/material"));
        return;
    }
    FallbackPonyMesh = Sphere;
    MarkMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
    MarkMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(FColor(71, 65, 59)));

    for (int32 Index = 0; Index < FXiaomaPuzzle::CellCount; ++Index)
    {
        const int32 Row = Index / FXiaomaPuzzle::Size;
        const int32 Column = Index % FXiaomaPuzzle::Size;
        // 极其轻微的随机 Z 高度差（±0.9 cm），打破机械平板感
        const float JitterZ = FMath::Sin(Index * 1.73f + 0.5f) * 0.9f;
        const FVector Position((FXiaomaPuzzle::Size - 1 - Column) * 112.f,
            (FXiaomaPuzzle::Size - 1 - Row) * 112.f, JitterZ);
        TileBaseZ.Add(JitterZ);

        UStaticMeshComponent* Tile = NewObject<UStaticMeshComponent>(this);
        Tile->SetStaticMesh(RoundedTile ? RoundedTile : Cube);
        Tile->SetupAttachment(SceneRoot);
        Tile->SetRelativeLocation(Position);
        Tile->SetRelativeScale3D(FVector(1.075f, 1.075f, 0.15f));
        Tile->SetCastShadow(false);
        Tile->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Tile->SetCollisionResponseToAllChannels(ECR_Ignore);
        Tile->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
        Tile->RegisterComponent();
        AddInstanceComponent(Tile);
        Tiles.Add(Tile);

        UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(BaseMaterial, this);
        Material->SetVectorParameterValue(TEXT("Color"), XiaomaPalette::Regions[Level.Regions[Index]]);
        Tile->SetMaterial(0, Material);
        TileMaterials.Add(Material);

        UStaticMeshComponent* Pony = NewObject<UStaticMeshComponent>(this);
        UStaticMesh* Character = LoadObject<UStaticMesh>(nullptr,
            PonyAssetPaths[Level.Regions[Index]]);
        Pony->SetStaticMesh(Character ? Character : Sphere);
        Pony->SetupAttachment(SceneRoot);
        Pony->SetRelativeLocation(Position + FVector(0.f, 0.f, Character ? 10.f : 52.f));
        Pony->SetRelativeScale3D(Character ? FVector(0.45f) : FVector(0.36f));
        Pony->SetRelativeRotation(FRotator(0.f, 135.f, 0.f));
        Pony->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Pony->SetCollisionResponseToAllChannels(ECR_Ignore);
        Pony->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
        Pony->RegisterComponent();
        AddInstanceComponent(Pony);
        SetPonyVisible(Pony, false);
        Ponies.Add(Pony);

        for (const float Yaw : {45.f, -45.f})
        {
            UStaticMeshComponent* Stroke = NewObject<UStaticMeshComponent>(this);
            Stroke->SetStaticMesh(Cube);
            Stroke->SetupAttachment(SceneRoot);
            Stroke->SetRelativeLocation(Position + FVector(0.f, 0.f, 15.f));
            Stroke->SetRelativeRotation(FRotator(0.f, Yaw, 0.f));
            Stroke->SetRelativeScale3D(FVector(0.58f, 0.07f, 0.045f));
            Stroke->SetMaterial(0, MarkMaterial);
            Stroke->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Stroke->SetCastShadow(false);
            Stroke->RegisterComponent();
            AddInstanceComponent(Stroke);
            Stroke->SetVisibility(false);
            if (Yaw > 0.f)
            {
                MarkStrokesA.Add(Stroke);
            }
            else
            {
                MarkStrokesB.Add(Stroke);
            }
        }
    }

    // 在棋盘上侧木栅栏后生成 6 匹待命区小马
    for (int32 Colour = 0; Colour < 6; ++Colour)
    {
        UStaticMeshComponent* Standby = NewObject<UStaticMeshComponent>(this);
        UStaticMesh* Character = LoadObject<UStaticMesh>(nullptr, PonyAssetPaths[Colour]);
        Standby->SetStaticMesh(Character ? Character : Sphere);
        Standby->SetupAttachment(SceneRoot);
        Standby->SetRelativeLocation(GetStandbyLocation(Colour));
        Standby->SetRelativeScale3D(Character ? FVector(0.48f) : FVector(0.38f));
        Standby->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
        Standby->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Standby->SetCollisionResponseToAllChannels(ECR_Ignore);
        Standby->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
        Standby->RegisterComponent();
        AddInstanceComponent(Standby);
        StandbyPonies.Add(Standby);
    }

    HopTime.Init(0.f, Tiles.Num());
    PonyRestPositions.SetNum(Tiles.Num());
    TileColours.SetNum(Tiles.Num());
    RegionAtCell = Level.Regions;

    StandbyTravelTime.Init(0.f, 6);
    StandbyStartPos.SetNum(6);
    StandbyEndPos.SetNum(6);
    StandbyTargetVisible.Init(true, 6);
    StandbyRejectTime.Init(0.f, 6);
    StandbyHopTime.Init(0.f, 6);
    TileBounceTime.Init(0.f, Tiles.Num());
    MarkPopTime.Init(0.f, Tiles.Num());
    SetActorTickEnabled(true);
}

void AXiaomaBoardActor::RefreshBoard(const FXiaomaLevel& Level, const TArray<uint8>& Cells)
{
    if (Cells.Num() != FXiaomaPuzzle::CellCount || Tiles.Num() != FXiaomaPuzzle::CellCount)
    {
        return;
    }
    RegionAtCell = Level.Regions;

    TArray<int32> PlacedCellByRegion;
    PlacedCellByRegion.Init(INDEX_NONE, 6);

    for (int32 Index = 0; Index < Cells.Num(); ++Index)
    {
        const int32 Colour = Level.Regions[Index];
        const bool bGiven = Level.IsGiven(Index / 6, Index % 6);
        FLinearColor TileColor = XiaomaPalette::Regions[Colour];
        if (bGiven)
        {
            TileColor = FMath::Lerp(TileColor, FLinearColor::White, 0.08f);
        }
        else if (Cells[Index] == 1)
        {
            TileColor *= 0.65f;
        }
        TileColours[Index] = TileColor;
        if (Index == HighlightedCell)
        {
            TileColor = FMath::Lerp(TileColor, FLinearColor::White, 0.28f);
        }
        TileMaterials[Index]->SetVectorParameterValue(TEXT("Color"), TileColor);

        const FVector BasePos = Tiles[Index]->GetRelativeLocation();
        const float RestZ = TileBaseZ.IsValidIndex(Index) ? TileBaseZ[Index] : 0.f;
        Tiles[Index]->SetRelativeLocation(FVector(BasePos.X, BasePos.Y, RestZ + (Index == HighlightedCell ? 5.f : 0.f)));

        UStaticMesh* Character = LoadObject<UStaticMesh>(nullptr, PonyAssetPaths[Colour]);
        Ponies[Index]->SetStaticMesh(Character ? Character : FallbackPonyMesh.Get());
        PonyRestPositions[Index] = FVector(BasePos.X, BasePos.Y, 0.f)
            + FVector(0.f, 0.f, Character ? 10.f : 52.f);
        Ponies[Index]->SetRelativeLocation(PonyRestPositions[Index]);
        Ponies[Index]->SetRelativeScale3D(Character ? FVector(0.45f) : FVector(0.36f));

        const bool bShowPony = Cells[Index] == 2;
        if (bShowPony)
        {
            PlacedCellByRegion[Colour] = Index;
        }
        if (bShowPony && !bGiven && !Ponies[Index]->IsVisible())
        {
            HopTime[Index] = HopDuration;
            SetActorTickEnabled(true);
            AXiaomaParticleBurst::SpawnPonySummonFX(GetWorld(),
                GetActorLocation() + PonyRestPositions[Index], XiaomaPalette::Regions[Colour]);
        }
        else if (!bShowPony)
        {
            HopTime[Index] = 0.f;
        }
        SetPonyVisible(Ponies[Index], bShowPony);
        const bool bWasMarked = MarkStrokesA[Index]->IsVisible();
        const bool bWantMark = (Cells[Index] == 1);
        if (bWantMark && !bWasMarked && MarkPopTime.IsValidIndex(Index))
        {
            MarkPopTime[Index] = 0.18f;
            SetActorTickEnabled(true);
        }
        MarkStrokesA[Index]->SetVisibility(bWantMark);
        MarkStrokesB[Index]->SetVisibility(bWantMark);
    }

    // 同步待命区 6 匹小马的站位与飞入/请回动画
    for (int32 Colour = 0; Colour < 6 && Colour < StandbyPonies.Num(); ++Colour)
    {
        const bool bShouldStandby = (PlacedCellByRegion[Colour] == INDEX_NONE);
        if (bShouldStandby != StandbyTargetVisible[Colour])
        {
            StandbyTargetVisible[Colour] = bShouldStandby;
            StandbyTravelTime[Colour] = TravelDuration;
            if (!bShouldStandby)
            {
                StandbyStartPos[Colour] = GetStandbyLocation(Colour);
                StandbyEndPos[Colour] = PonyRestPositions[PlacedCellByRegion[Colour]];
                SetPonyVisible(StandbyPonies[Colour], true);
            }
            else
            {
                StandbyStartPos[Colour] = StandbyPonies[Colour]->GetRelativeLocation();
                StandbyEndPos[Colour] = GetStandbyLocation(Colour);
                SetPonyVisible(StandbyPonies[Colour], true);
            }
            SetActorTickEnabled(true);
        }
        else if (StandbyTravelTime[Colour] <= 0.f)
        {
            SetPonyVisible(StandbyPonies[Colour], bShouldStandby);
            if (bShouldStandby)
            {
                StandbyPonies[Colour]->SetRelativeLocation(GetStandbyLocation(Colour));
            }
        }
    }
}

void AXiaomaBoardActor::SetHighlightedCell(int32 Index)
{
    if (HighlightedCell == Index)
    {
        return;
    }
    const int32 OldIndex = HighlightedCell;
    HighlightedCell = Index;

    auto UpdateSingleTile = [this](int32 Idx)
    {
        if (!Tiles.IsValidIndex(Idx)) return;
        const FVector BasePos = Tiles[Idx]->GetRelativeLocation();
        const float RestZ = TileBaseZ.IsValidIndex(Idx) ? TileBaseZ[Idx] : 0.f;
        Tiles[Idx]->SetRelativeLocation(FVector(BasePos.X, BasePos.Y, RestZ + (Idx == HighlightedCell ? 5.f : 0.f)));
        if (TileMaterials.IsValidIndex(Idx) && TileColours.IsValidIndex(Idx))
        {
            FLinearColor BaseCol = TileColours[Idx];
            if (Idx == HighlightedCell)
            {
                BaseCol = FMath::Lerp(BaseCol, FLinearColor::White, 0.28f);
            }
            TileMaterials[Idx]->SetVectorParameterValue(TEXT("Color"), BaseCol);
        }
    };

    UpdateSingleTile(OldIndex);
    UpdateSingleTile(HighlightedCell);
    if (TileBounceTime.IsValidIndex(HighlightedCell))
    {
        TileBounceTime[HighlightedCell] = TileBounceDuration;
    }
}

void AXiaomaBoardActor::RejectStandbyPony(int32 ColourIndex)
{
    if (StandbyRejectTime.IsValidIndex(ColourIndex))
    {
        StandbyRejectTime[ColourIndex] = RejectDuration;
        SetActorTickEnabled(true);
    }
}

void AXiaomaBoardActor::PetPony(int32 ColourIndex)
{
    if (StandbyPonies.IsValidIndex(ColourIndex) && StandbyPonies[ColourIndex]->IsVisible())
    {
        StandbyHopTime[ColourIndex] = HopDuration;
        SetActorTickEnabled(true);
        AXiaomaParticleBurst::SpawnHeartPetFX(GetWorld(),
            GetActorLocation() + GetStandbyLocation(ColourIndex));
    }
    for (int32 Index = 0; Index < Ponies.Num(); ++Index)
    {
        if (Ponies[Index]->IsVisible() && RegionAtCell.IsValidIndex(Index) && RegionAtCell[Index] == ColourIndex)
        {
            HopTime[Index] = HopDuration;
            SetActorTickEnabled(true);
            AXiaomaParticleBurst::SpawnHeartPetFX(GetWorld(),
                GetActorLocation() + PonyRestPositions[Index]);
        }
    }
}

int32 AXiaomaBoardActor::FindPonyColour(const UPrimitiveComponent* Component) const
{
    if (!Component)
    {
        return INDEX_NONE;
    }
    // 只能抚摸看得见的小马：每格常驻一个小马组件，隐藏时若不判可见性，
    // 空格子也会被当成「点了这匹小马」
    for (int32 Colour = 0; Colour < StandbyPonies.Num(); ++Colour)
    {
        if (StandbyPonies[Colour] == Component && StandbyPonies[Colour]->IsVisible())
        {
            return Colour;
        }
    }
    for (int32 Index = 0; Index < Ponies.Num(); ++Index)
    {
        if (Ponies[Index] == Component && Ponies[Index]->IsVisible() && RegionAtCell.IsValidIndex(Index))
        {
            return RegionAtCell[Index];
        }
    }
    return INDEX_NONE;
}

void AXiaomaBoardActor::Celebrate()
{
    int32 PonyCount = 0;
    for (int32 Index = 0; Index < Ponies.Num(); ++Index)
    {
        if (Ponies[Index]->IsVisible())
        {
            HopTime[Index] = HopDuration + PonyCount++ * 0.08f;
        }
    }
    SetActorTickEnabled(true);
}

void AXiaomaBoardActor::FlashCell(int32 Index, bool bError)
{
    if (!TileMaterials.IsValidIndex(Index))
    {
        return;
    }
    if (TileMaterials.IsValidIndex(FlashIndex))
    {
        TileMaterials[FlashIndex]->SetVectorParameterValue(TEXT("Color"), TileColours[FlashIndex]);
    }
    FlashIndex = Index;
    FlashRemaining = FlashDuration;
    FlashColour = bError ? FLinearColor(1.f, 0.20f, 0.18f) : FLinearColor(1.f, 0.93f, 0.68f);
    SetActorTickEnabled(true);
}

void AXiaomaBoardActor::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    bool bAnimating = false;
    for (int32 Index = 0; Index < HopTime.Num(); ++Index)
    {
        if (HopTime[Index] > 0.f)
        {
            HopTime[Index] = FMath::Max(0.f, HopTime[Index] - DeltaSeconds);
            const float Phase = 1.f - FMath::Min(1.f, HopTime[Index] / HopDuration);
            Ponies[Index]->SetRelativeLocation(PonyRestPositions[Index]
                + FVector(0.f, 0.f, 42.f * FMath::Sin(PI * Phase)));
            // 落地瞬间挤压回弹 (Squash & Stretch)
            const float Squash = (Phase > 0.72f) ? FMath::Sin(((Phase - 0.72f) / 0.28f) * PI) : 0.f;
            const float BaseS = Ponies[Index]->GetStaticMesh() != FallbackPonyMesh.Get() ? 0.45f : 0.36f;
            Ponies[Index]->SetRelativeScale3D(FVector(BaseS * (1.f + 0.24f * Squash), BaseS * (1.f + 0.24f * Squash), BaseS * (1.f - 0.24f * Squash)));
            bAnimating |= HopTime[Index] > 0.f;
        }
    }

    for (int32 Colour = 0; Colour < StandbyPonies.Num(); ++Colour)
    {
        if (StandbyTravelTime[Colour] > 0.f)
        {
            StandbyTravelTime[Colour] = FMath::Max(0.f, StandbyTravelTime[Colour] - DeltaSeconds);
            const float T = 1.f - StandbyTravelTime[Colour] / TravelDuration;
            FVector Pos = FMath::Lerp(StandbyStartPos[Colour], StandbyEndPos[Colour], T);
            Pos.Z += 68.f * FMath::Sin(PI * T);
            StandbyPonies[Colour]->SetRelativeLocation(Pos);
            if (StandbyTravelTime[Colour] <= 0.f)
            {
                StandbyPonies[Colour]->SetRelativeLocation(GetStandbyLocation(Colour));
                SetPonyVisible(StandbyPonies[Colour], StandbyTargetVisible[Colour]);
            }
            else
            {
                bAnimating = true;
            }
        }
        if (StandbyHopTime[Colour] > 0.f)
        {
            StandbyHopTime[Colour] = FMath::Max(0.f, StandbyHopTime[Colour] - DeltaSeconds);
            const float Phase = 1.f - FMath::Min(1.f, StandbyHopTime[Colour] / HopDuration);
            StandbyPonies[Colour]->SetRelativeLocation(GetStandbyLocation(Colour)
                + FVector(0.f, 0.f, 30.f * FMath::Sin(PI * Phase)));
            bAnimating |= StandbyHopTime[Colour] > 0.f;
        }
        if (StandbyRejectTime[Colour] > 0.f)
        {
            StandbyRejectTime[Colour] = FMath::Max(0.f, StandbyRejectTime[Colour] - DeltaSeconds);
            const float T = 1.f - StandbyRejectTime[Colour] / RejectDuration;
            const float ShakeYaw = -90.f + 28.f * FMath::Sin(T * PI * 4.f);
            StandbyPonies[Colour]->SetRelativeRotation(FRotator(0.f, ShakeYaw, 0.f));
            if (StandbyRejectTime[Colour] <= 0.f)
            {
                StandbyPonies[Colour]->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
            }
            else
            {
                bAnimating = true;
            }
        }
    }

    if (FlashRemaining > 0.f)
    {
        FlashRemaining = FMath::Max(0.f, FlashRemaining - DeltaSeconds);
        const FLinearColor Colour = FMath::Lerp(TileColours[FlashIndex], FlashColour,
            FlashRemaining / FlashDuration);
        TileMaterials[FlashIndex]->SetVectorParameterValue(TEXT("Color"), Colour);
        bAnimating |= FlashRemaining > 0.f;
    }

    // 格子踩踏短暂下陷再回弹
    for (int32 Idx = 0; Idx < TileBounceTime.Num(); ++Idx)
    {
        if (TileBounceTime[Idx] > 0.f && Tiles.IsValidIndex(Idx))
        {
            TileBounceTime[Idx] = FMath::Max(0.f, TileBounceTime[Idx] - DeltaSeconds);
            const float Phase = 1.f - TileBounceTime[Idx] / TileBounceDuration;
            const float Dip = -4.5f * FMath::Sin(PI * Phase);
            const float RestZ = TileBaseZ.IsValidIndex(Idx) ? TileBaseZ[Idx] : 0.f;
            const FVector Cur = Tiles[Idx]->GetRelativeLocation();
            Tiles[Idx]->SetRelativeLocation(FVector(Cur.X, Cur.Y, RestZ + (Idx == HighlightedCell ? 5.f : 0.f) + Dip));
        }
        if (MarkPopTime.IsValidIndex(Idx) && MarkPopTime[Idx] > 0.f && MarkStrokesA.IsValidIndex(Idx) && MarkStrokesB.IsValidIndex(Idx))
        {
            MarkPopTime[Idx] = FMath::Max(0.f, MarkPopTime[Idx] - DeltaSeconds);
            const float T = 1.f - (MarkPopTime[Idx] / 0.18f);
            const float Pop = (T < 0.7f) ? FMath::Lerp(0.2f, 1.18f, T / 0.7f) : FMath::Lerp(1.18f, 1.0f, (T - 0.7f) / 0.3f);
            MarkStrokesA[Idx]->SetRelativeScale3D(FVector(0.76f * Pop, 0.08f * Pop, 0.02f));
            MarkStrokesB[Idx]->SetRelativeScale3D(FVector(0.76f * Pop, 0.08f * Pop, 0.02f));
        }
    }

    // 待命区六色小马错开相位柔和呼吸起伏与轻微摇头
    const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
    if (bIntroPlaying)
    {
        IntroElapsed += DeltaSeconds;
        constexpr float TotalIntro = 1.35f;
        for (int32 i = 0; i < Tiles.Num(); ++i)
        {
            if (!Tiles[i]) continue;
            const int32 Row = i / FXiaomaPuzzle::Size;
            const int32 Col = i % FXiaomaPuzzle::Size;
            const float Delay = (Row + Col) * 0.042f;
            const float T = FMath::Clamp((IntroElapsed - Delay) / 0.38f, 0.f, 1.f);
            // 弹性落格曲线：快速下落 + 轻微回弹
            const float Drop = (1.f - T) * (1.f - T) * 220.f - FMath::Sin(T * PI) * (1.f - T) * 18.f;
            const float RestZ = TileBaseZ.IsValidIndex(i) ? TileBaseZ[i] : 0.f;
            const FVector Cur = Tiles[i]->GetRelativeLocation();
            Tiles[i]->SetRelativeLocation(FVector(Cur.X, Cur.Y, RestZ + (i == HighlightedCell ? 5.f : 0.f) + Drop));
        }
        for (int32 Colour = 0; Colour < StandbyPonies.Num(); ++Colour)
        {
            if (!StandbyPonies[Colour] || !StandbyPonies[Colour]->IsVisible()) continue;
            const float Delay = 0.42f + Colour * 0.085f;
            const float T = FMath::Clamp((IntroElapsed - Delay) / 0.36f, 0.f, 1.f);
            const float Arc = FMath::Sin(T * PI) * 85.f + (1.f - T) * 110.f;
            StandbyPonies[Colour]->SetRelativeLocation(GetStandbyLocation(Colour) + FVector(0.f, 0.f, Arc));
        }
        if (IntroElapsed >= TotalIntro)
        {
            SkipIntroSequence();
        }
    }
    else
    {
        for (int32 Colour = 0; Colour < StandbyPonies.Num(); ++Colour)
        {
            if (StandbyPonies[Colour] && StandbyPonies[Colour]->IsVisible()
                && StandbyTravelTime[Colour] <= 0.f && StandbyHopTime[Colour] <= 0.f)
            {
                const float Bob = 2.0f * FMath::Sin(Now * 2.4f + Colour * 1.15f);
                StandbyPonies[Colour]->SetRelativeLocation(GetStandbyLocation(Colour) + FVector(0.f, 0.f, Bob));
                if (StandbyRejectTime[Colour] <= 0.f)
                {
                    const float HeadYaw = -90.f + 4.5f * FMath::Sin(Now * 1.6f + Colour * 1.3f);
                    StandbyPonies[Colour]->SetRelativeRotation(FRotator(0.f, HeadYaw, 0.f));
                }
            }
        }
    }

    SetActorTickEnabled(true);
}

void AXiaomaBoardActor::StartIntroSequence()
{
    bIntroPlaying = true;
    IntroElapsed = 0.f;
    for (int32 i = 0; i < Tiles.Num(); ++i)
    {
        if (Tiles[i])
        {
            const float RestZ = TileBaseZ.IsValidIndex(i) ? TileBaseZ[i] : 0.f;
            const FVector Cur = Tiles[i]->GetRelativeLocation();
            Tiles[i]->SetRelativeLocation(FVector(Cur.X, Cur.Y, RestZ + 220.f));
        }
    }
    for (int32 c = 0; c < StandbyPonies.Num(); ++c)
    {
        if (StandbyPonies[c] && StandbyPonies[c]->IsVisible())
        {
            StandbyPonies[c]->SetRelativeLocation(GetStandbyLocation(c) + FVector(0.f, 0.f, 110.f));
        }
    }
    SetActorTickEnabled(true);
}

void AXiaomaBoardActor::SkipIntroSequence()
{
    if (!bIntroPlaying)
    {
        return;
    }
    bIntroPlaying = false;
    IntroElapsed = 0.f;
    for (int32 i = 0; i < Tiles.Num(); ++i)
    {
        if (Tiles[i])
        {
            const float RestZ = TileBaseZ.IsValidIndex(i) ? TileBaseZ[i] : 0.f;
            const FVector Cur = Tiles[i]->GetRelativeLocation();
            Tiles[i]->SetRelativeLocation(FVector(Cur.X, Cur.Y, RestZ + (i == HighlightedCell ? 5.f : 0.f)));
        }
    }
    for (int32 c = 0; c < StandbyPonies.Num(); ++c)
    {
        if (StandbyPonies[c] && StandbyPonies[c]->IsVisible())
        {
            StandbyPonies[c]->SetRelativeLocation(GetStandbyLocation(c));
        }
    }
}

int32 AXiaomaBoardActor::FindCell(const UPrimitiveComponent* Component) const
{
    for (int32 Index = 0; Index < Tiles.Num(); ++Index)
    {
        if (Tiles[Index] == Component)
        {
            return Index;
        }
    }
    return INDEX_NONE;
}
