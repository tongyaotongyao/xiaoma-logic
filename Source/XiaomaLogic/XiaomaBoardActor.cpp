#include "XiaomaBoardActor.h"
#include "XiaomaFX.h"
#include "XiaomaHerdsman.h"
#include "XiaomaMaterials.h"
#include "XiaomaPalette.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/RandomStream.h"
#include "Engine/StaticMesh.h"

namespace
{
constexpr float HopDuration = 0.78f;
constexpr float TravelDuration = 0.85f;
constexpr float CastDelay = AXiaomaHerdsman::SummonWindupSeconds;
constexpr float CloudApproachDuration = 0.28f;
constexpr float BoardingHopDuration = 0.42f;
constexpr float BoardingDuration = CloudApproachDuration + BoardingHopDuration;
constexpr float CloudDeckHeight = 15.f;
constexpr float LandingDuration = 0.24f;
constexpr float CloudReleaseDuration = 0.27f;
const FRotator BoardPonyRotation(0.f, 135.f, 0.f);
const FRotator StandbyPonyRotation(0.f, -90.f, 0.f);
const FVector HeadPivot(0.f, 46.f, 110.f);
const TCHAR* PonyColours[] = {TEXT("Blue"), TEXT("Brown"), TEXT("Pink"), TEXT("Red"), TEXT("Yellow"), TEXT("Mint")};
enum EPonyFace : int32 { NeutralFace, CloudFace, HappyFace };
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
    Pony->SetVisibility(bVisible, true);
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
    UStaticMesh* CakeMesh = LoadObject<UStaticMesh>(nullptr,
        TEXT("/Game/Board/SM_OverflowCakeTile.SM_OverflowCakeTile"));
    UMaterialInterface* TileBase = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Board/M_OverflowCakeTile.M_OverflowCakeTile"));
    if (!CakeMesh || !TileBase)
    {
        CakeMesh = nullptr;
        TileBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Board/M_PipedCakeTile.M_PipedCakeTile"));
        if (!TileBase)
        {
            TileBase = BaseMaterial;
        }
    }
    FallbackPonyMesh = Sphere;
    const auto LoadPonyPart = [](const FString& Name)
    {
        return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Ponies/%s.%s"), *Name, *Name));
    };
    for (const TCHAR* Expression : {TEXT("Neutral"), TEXT("Cloud"), TEXT("Happy")})
    {
        ExpressionMeshes.Add(LoadPonyPart(FString(TEXT("Pony_Face_")) + Expression));
    }
    for (const TCHAR* Colour : PonyColours)
    {
        const FString Prefix = FString(TEXT("Pony_")) + Colour;
        PonyAppearances.Add({LoadPonyPart(Prefix + TEXT("_Body")), LoadPonyPart(Prefix + TEXT("_Head"))});
    }

    UMaterialInterface* CloudBase = XiaomaMaterials::LoadStylizedBase();
    if (!CloudBase)
    {
        CloudBase = BaseMaterial;
    }
    auto CloudMaterial = [this, CloudBase](FColor Tint)
    {
        UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(CloudBase, this);
        Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(Tint));
        return Material;
    };
    UMaterialInstanceDynamic* CloudWhite = CloudMaterial(FColor(255, 250, 228));
    UMaterialInstanceDynamic* CloudBlue = CloudMaterial(FColor(181, 211, 227));
    MarkMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
    MarkMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(FColor(71, 65, 59)));

    FRandomStream CakePatterns(2871);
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

        UStaticMeshComponent* TileVisual = Tile;
        if (CakeMesh)
        {
            // The original tile keeps taking visibility traces and driving the tile animations.
            Tile->SetVisibility(false);
            TileVisual = NewObject<UStaticMeshComponent>(this);
            TileVisual->SetupAttachment(Tile);
            TileVisual->SetStaticMesh(CakeMesh);
            TileVisual->SetCastShadow(false);
            TileVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            TileVisual->SetCanEverAffectNavigation(false);
            AddInstanceComponent(TileVisual);
        }
        UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(TileBase, this);
        const int32 Region = Level.Regions[Index];
        const FLinearColor RegionColor = XiaomaPalette::Regions[Region];
        Material->SetVectorParameterValue(TEXT("Color"), RegionColor);
        Material->SetVectorParameterValue(TEXT("FlavorColor"), RegionColor);
        Material->SetScalarParameterValue(TEXT("CakeRegion"), Region);
        Material->SetScalarParameterValue(TEXT("CakePattern"), CakePatterns.FRand());
        TileVisual->SetMaterial(0, Material);
        if (TileVisual != Tile)
        {
            TileVisual->RegisterComponent();
        }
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
        SetPonyAppearance(Pony, Level.Regions[Index]);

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
        SetPonyAppearance(Standby, Colour);

        USceneComponent* Cloud = NewObject<USceneComponent>(this, *FString::Printf(TEXT("PonyCloud%d"), Colour));
        Cloud->SetupAttachment(SceneRoot);
        Cloud->RegisterComponent();
        AddInstanceComponent(Cloud);
        Clouds.Add(Cloud);

        auto AddPuff = [&](const FVector& Position, const FVector& Scale, UMaterialInterface* Material)
        {
            UStaticMeshComponent* Puff = NewObject<UStaticMeshComponent>(this);
            Puff->SetStaticMesh(Sphere);
            Puff->SetupAttachment(Cloud);
            Puff->SetRelativeLocation(Position);
            Puff->SetRelativeScale3D(Scale);
            Puff->SetMaterial(0, Material);
            Puff->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Puff->SetCastShadow(false);
            Puff->RegisterComponent();
            AddInstanceComponent(Puff);
        };
        AddPuff(FVector(0.f, 0.f, -10.f), FVector(0.73f, 1.19f, 0.24f), CloudBlue);
        AddPuff(FVector(-16.f, -21.f, -2.f), FVector(0.48f, 0.59f, 0.27f), CloudWhite);
        AddPuff(FVector(14.f, 20.f, -4.f), FVector(0.53f, 0.55f, 0.27f), CloudWhite);
        AddPuff(FVector(-3.f, 20.f, 2.f), FVector(0.61f, 0.65f, 0.26f), CloudWhite);
        AddPuff(FVector(15.f, -31.f, 1.f), FVector(0.50f, 0.57f, 0.25f), CloudWhite);
        AddPuff(FVector(19.f, -66.f, 4.f), FVector(0.28f, 0.39f, 0.19f), CloudWhite);
        Cloud->SetVisibility(false, true);
    }

    HopTime.Init(0.f, Tiles.Num());
    PonyRestPositions.SetNum(Tiles.Num());
    TileColours.SetNum(Tiles.Num());
    RegionAtCell = Level.Regions;

    PonyFlights.SetNum(6);
    LandingTime.Init(0.f, Tiles.Num());
    StandbyRejectTime.Init(0.f, 6);
    StandbyHopTime.Init(0.f, 6);
    TileBounceTime.Init(0.f, Tiles.Num());
    MarkPopTime.Init(0.f, Tiles.Num());
    SetActorTickEnabled(true);
}

void AXiaomaBoardActor::SetPonyAppearance(UStaticMeshComponent* Pony, int32 Colour)
{
    const FPonyAppearance& Appearance = PonyAppearances[Colour];
    FPonyFace* Face = PonyFaces.Find(Pony);
    if (!Appearance.Body || !Appearance.Head || !ExpressionMeshes[NeutralFace])
    {
        UStaticMesh* Original = LoadObject<UStaticMesh>(nullptr, PonyAssetPaths[Colour]);
        Pony->SetStaticMesh(Original ? Original : FallbackPonyMesh.Get());
        if (Face)
        {
            Face->Head->SetStaticMesh(nullptr);
            Face->Expression->SetStaticMesh(nullptr);
        }
        return;
    }

    Pony->SetStaticMesh(Appearance.Body);
    if (!Face)
    {
        auto AddPart = [this](USceneComponent* Parent, const FVector& Offset)
        {
            UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
            Part->SetupAttachment(Parent);
            Part->SetRelativeLocation(Offset);
            Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Part->RegisterComponent();
            AddInstanceComponent(Part);
            return Part;
        };
        UStaticMeshComponent* Head = AddPart(Pony, HeadPivot);
        Face = &PonyFaces.Add(Pony, {Head, AddPart(Head, FVector::ZeroVector)});
    }
    Face->Head->SetStaticMesh(Appearance.Head);
    Face->Expression->SetStaticMesh(ExpressionMeshes[NeutralFace]);
}

void AXiaomaBoardActor::SetPonyExpression(UStaticMeshComponent* Pony, int32 Expression, FRotator HeadRotation)
{
    if (const FPonyFace* Face = PonyFaces.Find(Pony); Face && Face->Head->GetStaticMesh())
    {
        Face->Head->SetRelativeRotation(HeadRotation);
        UStaticMesh* Mesh = ExpressionMeshes[Expression] ? ExpressionMeshes[Expression].Get() : ExpressionMeshes[NeutralFace].Get();
        if (Face->Expression->GetStaticMesh() != Mesh)
        {
            Face->Expression->SetStaticMesh(Mesh);
        }
    }
}

void AXiaomaBoardActor::RefreshBoard(const FXiaomaLevel& Level, const TArray<uint8>& Cells, bool bAnimate,
    int32 AnimatedCell)
{
    if (Cells.Num() != FXiaomaPuzzle::CellCount || Tiles.Num() != FXiaomaPuzzle::CellCount)
    {
        return;
    }
    const TArray<int32> PreviousRegions = RegionAtCell;
    RegionAtCell = Level.Regions;

    bool PlacedByRegion[6] = {};
    for (int32 Index = 0; Index < Cells.Num(); ++Index)
    {
        if (Cells[Index] == 2)
        {
            PlacedByRegion[Level.Regions[Index]] = true;
        }
    }

    for (int32 Colour = 0; Colour < PonyFlights.Num(); ++Colour)
    {
        FPonyFlight& Flight = PonyFlights[Colour];
        UStaticMeshComponent* Carrier = StandbyPonies[Colour];
        if (!bAnimate)
        {
            Flight = FPonyFlight{};
            StandbyHopTime[Colour] = 0.f;
            StandbyRejectTime[Colour] = 0.f;
            Carrier->SetRelativeLocation(GetStandbyLocation(Colour));
            Carrier->SetRelativeRotation(StandbyPonyRotation);
            Carrier->SetRelativeScale3D(FVector(Carrier->GetStaticMesh() == FallbackPonyMesh ? 0.38f : 0.48f));
            SetPonyExpression(Carrier, NeutralFace, FRotator::ZeroRotator);
            Clouds[Colour]->SetVisibility(false, true);
        }
        else if (Cells.IsValidIndex(AnimatedCell) && Level.Regions[AnimatedCell] == Colour)
        {
            const bool bRecall = Cells[AnimatedCell] != 2;
            const bool bReverseFlight = Flight.Elapsed >= 0.f
                && (bRecall ? Flight.TargetCell == AnimatedCell : Flight.TargetCell == INDEX_NONE);
            USceneComponent* Cloud = Clouds[Colour];
            const float BoardingTime = Flight.Elapsed - CastDelay + Flight.BoardingElapsed;
            const FVector Destination = bRecall ? GetStandbyLocation(Colour) : PonyRestPositions[AnimatedCell];
            if (bReverseFlight && !Flight.bSkipBoarding && BoardingTime <= CloudApproachDuration
                && Flight.Start.Equals(Destination))
            {
                Flight.TargetCell = bRecall ? INDEX_NONE : AnimatedCell;
                Flight.Elapsed = -1.f;
                Flight.CloudRemaining = Cloud->IsVisible() ? CloudReleaseDuration : 0.f;
                Flight.CloudReleaseScale = Cloud->GetRelativeScale3D();
                Carrier->SetRelativeRotation(bRecall ? StandbyPonyRotation : BoardPonyRotation);
                SetPonyExpression(Carrier, NeutralFace, FRotator::ZeroRotator);
                Flight.bStandbyVisible = !PlacedByRegion[Colour];
                continue;
            }
            Flight.bSkipBoarding = bReverseFlight && Cloud->IsVisible()
                && (Flight.bSkipBoarding || BoardingTime >= BoardingDuration);
            const bool bResumeBoarding = bReverseFlight && Cloud->IsVisible() && !Flight.bSkipBoarding;
            if (bResumeBoarding)
            {
                Flight.BoardingElapsed = FMath::Max(Flight.BoardingElapsed, BoardingTime);
            }
            else
            {
                Flight.BoardingElapsed = 0.f;
                Flight.BoardingDirection = FVector::ZeroVector;
                Flight.Start = Carrier->GetRelativeLocation();
                Flight.StartYaw = Carrier->GetRelativeRotation().Yaw;
                Flight.StartScale = Carrier->GetRelativeScale3D().X;
            }
            if (Flight.bSkipBoarding)
            {
                Flight.RideStart = Cloud->GetRelativeLocation();
                Flight.RideStartHeight = Flight.Start.Z - Flight.RideStart.Z;
                Flight.RideCloudRotation = Cloud->GetRelativeRotation();
                Flight.RidePonyRotation = Carrier->GetRelativeRotation();
                const FPonyFace* Face = PonyFaces.Find(Carrier);
                Flight.RideHeadRotation = Face ? Face->Head->GetRelativeRotation() : FRotator::ZeroRotator;
            }
            if (!bReverseFlight)
            {
                const bool bFallback = Carrier->GetStaticMesh() == FallbackPonyMesh;
                Flight.Start = bRecall ? PonyRestPositions[AnimatedCell] : GetStandbyLocation(Colour);
                Flight.StartYaw = bRecall ? BoardPonyRotation.Yaw : StandbyPonyRotation.Yaw;
                Flight.StartScale = bRecall ? (bFallback ? 0.36f : 0.45f) : (bFallback ? 0.38f : 0.48f);
            }
            Flight.TargetCell = bRecall ? INDEX_NONE : AnimatedCell;
            Flight.Elapsed = 0.f;
            Flight.CloudRemaining = 0.f;
            StandbyHopTime[Colour] = 0.f;
            StandbyRejectTime[Colour] = 0.f;
            if (!bReverseFlight)
            {
                Carrier->SetRelativeLocation(Flight.Start);
                Carrier->SetRelativeRotation(FRotator(0.f, Flight.StartYaw, 0.f));
                Carrier->SetRelativeScale3D(FVector(Flight.StartScale));
                SetPonyExpression(Carrier, NeutralFace, FRotator::ZeroRotator);
                Clouds[Colour]->SetVisibility(false, true);
            }
        }
        Flight.bStandbyVisible = !PlacedByRegion[Colour];
    }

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

        UStaticMeshComponent* Pony = Ponies[Index];
        if (!PreviousRegions.IsValidIndex(Index) || PreviousRegions[Index] != Colour)
        {
            SetPonyAppearance(Pony, Colour);
            TileMaterials[Index]->SetVectorParameterValue(TEXT("FlavorColor"), XiaomaPalette::Regions[Colour]);
            TileMaterials[Index]->SetScalarParameterValue(TEXT("CakeRegion"), Colour);
        }
        const bool bFallback = Pony->GetStaticMesh() == FallbackPonyMesh;
        PonyRestPositions[Index] = FVector(BasePos.X, BasePos.Y, bFallback ? 52.f : 10.f);
        const FPonyFlight& Flight = PonyFlights[Colour];
        const bool bArriving = Flight.Elapsed >= 0.f && Flight.TargetCell == Index;
        const bool bShowPony = Cells[Index] == 2 && !bArriving;
        if (!bShowPony || !bAnimate)
        {
            HopTime[Index] = 0.f;
            LandingTime[Index] = 0.f;
            Pony->SetRelativeLocation(PonyRestPositions[Index]);
            Pony->SetRelativeRotation(BoardPonyRotation);
            Pony->SetRelativeScale3D(FVector(bFallback ? 0.36f : 0.45f));
            SetPonyExpression(Pony, NeutralFace, FRotator::ZeroRotator);
        }
        SetPonyVisible(Pony, bShowPony);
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

    for (int32 Colour = 0; Colour < PonyFlights.Num(); ++Colour)
    {
        FPonyFlight& Flight = PonyFlights[Colour];
        Flight.End = Flight.TargetCell == INDEX_NONE ? GetStandbyLocation(Colour) : PonyRestPositions[Flight.TargetCell];
        const bool bInFlight = Flight.Elapsed >= 0.f;
        SetPonyVisible(StandbyPonies[Colour], bInFlight || Flight.bStandbyVisible);
        if (bInFlight)
        {
            StandbyPonies[Colour]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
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
    if (StandbyRejectTime.IsValidIndex(ColourIndex) && PonyFlights[ColourIndex].Elapsed < 0.f)
    {
        StandbyRejectTime[ColourIndex] = RejectDuration;
        SetActorTickEnabled(true);
    }
}

void AXiaomaBoardActor::PetPony(int32 ColourIndex)
{
    if (StandbyPonies.IsValidIndex(ColourIndex) && StandbyPonies[ColourIndex]->IsVisible()
        && PonyFlights[ColourIndex].Elapsed < 0.f)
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
        if (StandbyPonies[Colour] == Component && StandbyPonies[Colour]->IsVisible()
            && PonyFlights[Colour].Elapsed < 0.f)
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

void AXiaomaBoardActor::PosePonyHop(UStaticMeshComponent* Pony, const FVector& Rest, float Phase,
    float Height, const FRotator& RestRotation)
{
    // Main hop followed by a smaller rebound. Height stays at zero during compression and recovery.
    const bool bRebound = Phase >= 0.68f;
    const float T = bRebound ? (Phase - 0.68f) / 0.32f : Phase / 0.68f;
    const float Air = FMath::Clamp((T - 0.19f) / 0.60f, 0.f, 1.f);
    const float Arc = 4.f * Air * (1.f - Air);
    const float Squash = T < 0.19f ? FMath::Sin(PI * T / 0.19f)
        : T > 0.79f ? FMath::Sin(PI * (T - 0.79f) / 0.21f) : 0.f;
    const float Intensity = bRebound ? 0.36f : 1.f;
    const float Side = FMath::Sin(Air * PI) * (bRebound ? -4.f : 7.f);
    const bool bStandby = RestRotation == StandbyPonyRotation;
    const bool bFallback = Pony->GetStaticMesh() == FallbackPonyMesh;
    const float Scale = bStandby ? (bFallback ? 0.38f : 0.48f) : (bFallback ? 0.36f : 0.45f);
    const float Shape = Intensity * (0.17f * Squash - 0.08f * Arc);
    const float Pitch = Intensity * (7.f * Squash + 12.f * Arc * (2.f * Air - 1.f));
    Pony->SetRelativeLocation(Rest + RestRotation.RotateVector(FVector(Side, 0.f, Height * Intensity * Arc)));
    Pony->SetRelativeRotation(RestRotation + FRotator(0.f, Side, -Pitch));
    Pony->SetRelativeScale3D(FVector(1.f + Shape, 1.f + Shape, 1.f - Shape) * Scale);
    SetPonyExpression(Pony, Phase < 1.f ? HappyFace : NeutralFace,
        FRotator(-4.f * Arc, Side * 0.65f, 0.f));
}

void AXiaomaBoardActor::UpdatePonyFlight(int32 Colour, float DeltaSeconds)
{
    FPonyFlight& Flight = PonyFlights[Colour];
    UStaticMeshComponent* Pony = StandbyPonies[Colour];
    USceneComponent* Cloud = Clouds[Colour];
    if (Flight.Elapsed < 0.f)
    {
        if (Flight.CloudRemaining > 0.f)
        {
            Flight.CloudRemaining = FMath::Max(0.f, Flight.CloudRemaining - DeltaSeconds);
            const float Size = Flight.CloudRemaining / CloudReleaseDuration;
            Cloud->SetRelativeScale3D(Flight.CloudReleaseScale * FVector(Size, Size, Size * Size));
            Cloud->SetVisibility(Size > 0.f, true);
        }
        return;
    }

    Flight.Elapsed += DeltaSeconds;
    const float SinceCast = Flight.Elapsed - CastDelay;
    if (SinceCast <= 0.f)
    {
        return;
    }
    if (!Flight.bSkipBoarding)
    {
        if (Flight.BoardingDirection.IsNearlyZero())
        {
            Flight.BoardingDirection = (Flight.End - Flight.Start).GetSafeNormal2D();
            Flight.DockDistance = FMath::Clamp(FVector::Dist2D(Flight.Start, Flight.End) * 0.65f, 64.f, 104.f);
            if (Flight.BoardingDirection.IsNearlyZero())
            {
                Flight.BoardingDirection = FRotator(0.f, Flight.StartYaw, 0.f).RotateVector(FVector::RightVector);
            }
        }
        const FVector& DockDirection = Flight.BoardingDirection;
        Flight.RideStart = Flight.Start + Flight.DockDistance * DockDirection + FVector(0.f, 0.f, 12.f);
        Flight.RideStartHeight = CloudDeckHeight;
        const float BoardingTime = Flight.BoardingElapsed + SinceCast;
        if (BoardingTime < BoardingDuration)
        {
            const float Approach = FMath::SmoothStep(0.f, CloudApproachDuration, BoardingTime);
            const float DockYaw = DockDirection.Rotation().Yaw - 90.f;
            Cloud->SetRelativeLocation(Flight.RideStart + (1.f - Approach) *
                (76.f * DockDirection + FVector(0.f, 0.f, 26.f)));
            Cloud->SetRelativeRotation(FRotator(0.f, DockYaw, 0.f));
            Cloud->SetRelativeScale3D(FVector(FMath::Lerp(0.18f, 1.f, Approach)));
            Cloud->SetVisibility(true, true);

            const float Hop = FMath::Clamp((BoardingTime - CloudApproachDuration) / BoardingHopDuration, 0.f, 1.f);
            const float Air = FMath::Clamp((Hop - 0.18f) / 0.72f, 0.f, 1.f);
            const float Arc = 4.f * Air * (1.f - Air);
            const float Squash = FMath::Sin(PI * FMath::Clamp(Hop / 0.18f, 0.f, 1.f));
            const FVector Deck = Flight.RideStart + FVector(0.f, 0.f, CloudDeckHeight);
            Pony->SetRelativeLocation(FMath::Lerp(Flight.Start, Deck, FMath::SmoothStep(0.f, 1.f, Air))
                + FVector(0.f, 0.f, 50.f * Arc));
            const float Yaw = Flight.StartYaw + FMath::SmoothStep(0.f, 0.5f, BoardingTime)
                * FMath::FindDeltaAngleDegrees(Flight.StartYaw, DockYaw);
            Pony->SetRelativeRotation(FRotator(0.f, Yaw, 10.f * Arc * (1.f - 2.f * Air) - 6.f * Squash));
            const float Shape = 0.14f * Squash - 0.07f * Arc;
            Pony->SetRelativeScale3D(Flight.StartScale * FVector(1.f + Shape, 1.f + Shape, 1.f - Shape));
            SetPonyExpression(Pony, Air > 0.f ? CloudFace : NeutralFace, FRotator(0.f, 0.f, -7.f * Arc));
            return;
        }
    }

    const float RideTime = Flight.bSkipBoarding ? SinceCast : SinceCast + Flight.BoardingElapsed - BoardingDuration;
    const float T = FMath::Clamp(RideTime / TravelDuration, 0.f, 1.f);
    const float Ease = FMath::SmoothStep(0.f, 1.f, T);
    const FVector Heading = (Flight.End - Flight.RideStart).GetSafeNormal2D();
    const float Distance = FVector::Dist2D(Flight.RideStart, Flight.End);
    const float Arc = 4.f * Ease * (1.f - Ease);
    const FVector Ground = FMath::Lerp(Flight.RideStart, Flight.End, Ease);
    const FVector CloudPos = Ground + FVector(0.f, 0.f, FMath::Min(110.f, Distance * 0.70f) * Arc);
    const float DestinationYaw = Flight.TargetCell == INDEX_NONE ? StandbyPonyRotation.Yaw : BoardPonyRotation.Yaw;
    const float TravelYaw = Heading.IsNearlyZero() ? DestinationYaw : Heading.Rotation().Yaw - 90.f;
    const float RideYaw = Flight.bSkipBoarding ? Flight.StartYaw : Flight.BoardingDirection.Rotation().Yaw - 90.f;
    const float Turn = FMath::SmoothStep(0.f, 0.32f, T);
    const float FaceLanding = FMath::SmoothStep(0.70f, 1.f, T);
    const float Yaw = RideYaw + Turn * FMath::FindDeltaAngleDegrees(RideYaw, TravelYaw)
        + FaceLanding * FMath::FindDeltaAngleDegrees(TravelYaw, DestinationYaw);
    const FRotator InitialCloud = Flight.bSkipBoarding ? Flight.RideCloudRotation : FRotator(0.f, RideYaw, 0.f);
    Cloud->SetRelativeLocation(CloudPos);
    Cloud->SetRelativeRotation(FRotator(
        FMath::Lerp(InitialCloud.Pitch, 5.f * FMath::Sin(2.f * PI * T), Turn),
        InitialCloud.Yaw + Turn * FMath::FindDeltaAngleDegrees(InitialCloud.Yaw, TravelYaw),
        FMath::Lerp(InitialCloud.Roll, 0.f, Turn)));
    Cloud->SetRelativeScale3D(FVector(1.f));
    Cloud->SetVisibility(true, true);

    const bool bReturns = Flight.TargetCell == INDEX_NONE;
    const bool bFallback = Pony->GetStaticMesh() == FallbackPonyMesh;
    const float EndScale = bReturns ? (bFallback ? 0.38f : 0.48f) : (bFallback ? 0.36f : 0.45f);
    Pony->SetRelativeScale3D(FVector(FMath::Lerp(Flight.StartScale, EndScale, Ease)));
    Pony->SetRelativeLocation(CloudPos + FVector(0.f, 0.f, (1.f - Ease) * Flight.RideStartHeight));
    const float Pitch = 4.f * FMath::Sin(2.f * PI * T) * Arc;
    const float Roll = -7.f * Arc;
    const FRotator HeadTilt(5.f * Arc, 18.f * FMath::Sin(3.f * PI * T) * Arc, -8.f * Arc);
    Pony->SetRelativeRotation(FRotator(
        Flight.bSkipBoarding ? FMath::Lerp(Flight.RidePonyRotation.Pitch, Pitch, Turn) : Pitch,
        Yaw,
        Flight.bSkipBoarding ? FMath::Lerp(Flight.RidePonyRotation.Roll, Roll, Turn) : Roll));
    SetPonyExpression(Pony, CloudFace, Flight.bSkipBoarding
        ? FQuat::Slerp(Flight.RideHeadRotation.Quaternion(), HeadTilt.Quaternion(), Turn).Rotator() : HeadTilt);
    if (T < 1.f)
    {
        return;
    }

    Flight.Elapsed = -1.f;
    Flight.CloudRemaining = CloudReleaseDuration;
    Flight.CloudReleaseScale = Cloud->GetRelativeScale3D();
    SetPonyExpression(Pony, NeutralFace, FRotator::ZeroRotator);
    SetPonyVisible(Pony, bReturns && Flight.bStandbyVisible);
    if (bReturns)
    {
        Pony->SetRelativeRotation(StandbyPonyRotation);
    }
    else
    {
        SetPonyVisible(Ponies[Flight.TargetCell], true);
        SetPonyExpression(Ponies[Flight.TargetCell], CloudFace, FRotator::ZeroRotator);
        LandingTime[Flight.TargetCell] = LandingDuration;
        TileBounceTime[Flight.TargetCell] = TileBounceDuration;
        AXiaomaParticleBurst::SpawnPonySummonFX(GetWorld(),
            GetActorLocation() + Flight.End, XiaomaPalette::Regions[Colour]);
    }
}

void AXiaomaBoardActor::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    for (int32 Colour = 0; Colour < StandbyPonies.Num(); ++Colour)
    {
        UpdatePonyFlight(Colour, DeltaSeconds);
        if (PonyFlights[Colour].Elapsed >= 0.f)
        {
            continue;
        }
        UStaticMeshComponent* Pony = StandbyPonies[Colour];
        if (StandbyHopTime[Colour] > 0.f)
        {
            StandbyHopTime[Colour] = FMath::Max(0.f, StandbyHopTime[Colour] - DeltaSeconds);
            PosePonyHop(Pony, GetStandbyLocation(Colour), 1.f - StandbyHopTime[Colour] / HopDuration, 34.f, StandbyPonyRotation);
        }
        else if (StandbyRejectTime[Colour] > 0.f)
        {
            StandbyRejectTime[Colour] = FMath::Max(0.f, StandbyRejectTime[Colour] - DeltaSeconds);
            const float T = 1.f - StandbyRejectTime[Colour] / RejectDuration;
            const float Shake = 24.f * FMath::Sin(T * PI * 4.f) * FMath::Sin(T * PI);
            if (PonyFaces.Contains(Pony))
            {
                SetPonyExpression(Pony, NeutralFace, FRotator(0.f, Shake, 0.f));
            }
            else
            {
                Pony->SetRelativeRotation(StandbyPonyRotation + FRotator(0.f, Shake, 0.f));
            }
        }
    }
    for (int32 Index = 0; Index < HopTime.Num(); ++Index)
    {
        if (HopTime[Index] > 0.f)
        {
            LandingTime[Index] = 0.f;
            HopTime[Index] = FMath::Max(0.f, HopTime[Index] - DeltaSeconds);
            const float Phase = FMath::Max(0.f, 1.f - HopTime[Index] / HopDuration);
            PosePonyHop(Ponies[Index], PonyRestPositions[Index], Phase, 42.f, BoardPonyRotation);
        }
        else if (LandingTime[Index] > 0.f)
        {
            LandingTime[Index] = FMath::Max(0.f, LandingTime[Index] - DeltaSeconds);
            const float Phase = 1.f - LandingTime[Index] / LandingDuration;
            const float Compression = FMath::Sin(2.f * PI * Phase) * (1.f - Phase);
            UStaticMeshComponent* Pony = Ponies[Index];
            const float Scale = Pony->GetStaticMesh() == FallbackPonyMesh ? 0.36f : 0.45f;
            Pony->SetRelativeScale3D(FVector(1.f + 0.18f * Compression, 1.f + 0.18f * Compression,
                1.f - 0.23f * Compression) * Scale);
            SetPonyExpression(Pony, Phase < 1.f ? CloudFace : NeutralFace, FRotator(5.f * Compression, 0.f, 0.f));
        }
    }

    if (FlashRemaining > 0.f)
    {
        FlashRemaining = FMath::Max(0.f, FlashRemaining - DeltaSeconds);
        const FLinearColor Colour = FMath::Lerp(TileColours[FlashIndex], FlashColour,
            FlashRemaining / FlashDuration);
        TileMaterials[FlashIndex]->SetVectorParameterValue(TEXT("Color"), Colour);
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
                && PonyFlights[Colour].Elapsed < 0.f && StandbyHopTime[Colour] <= 0.f)
            {
                const float Bob = 2.0f * FMath::Sin(Now * 2.4f + Colour * 1.15f);
                StandbyPonies[Colour]->SetRelativeLocation(GetStandbyLocation(Colour) + FVector(0.f, 0.f, Bob));
                if (StandbyRejectTime[Colour] <= 0.f)
                {
                    const float HeadYaw = 4.5f * FMath::Sin(Now * 1.6f + Colour * 1.3f);
                    UStaticMeshComponent* Pony = StandbyPonies[Colour];
                    Pony->SetRelativeRotation(StandbyPonyRotation);
                    SetPonyExpression(Pony, NeutralFace, FRotator(0.f, HeadYaw, 0.f));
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
