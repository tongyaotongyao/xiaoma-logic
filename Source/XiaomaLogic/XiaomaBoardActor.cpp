#include "XiaomaBoardActor.h"
#include "XiaomaPonyStyling.h"
#include "XiaomaFX.h"
#include "XiaomaHerdsman.h"
#include "XiaomaMaterials.h"
#include "XiaomaPalette.h"

#include "Components/PoseableMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/RandomStream.h"
#include "Engine/StaticMesh.h"

namespace
{
constexpr float HopDuration = 0.78f;
constexpr float TravelDuration = 0.85f;
constexpr float CloudApproachDuration = 0.28f;
constexpr float BoardingHopDuration = 0.42f;
constexpr float BoardingDuration = CloudApproachDuration + BoardingHopDuration;
constexpr float CloudDeckHeight = 15.f;
constexpr float MeadowFloorZ = -45.f;
// The double arch opens onto level grass with a shallow rise to the indoor floor.
constexpr float StableFloorZ = -41.f;
constexpr float StableApronY = 854.f;
constexpr float StableWaterY = 1312.f;
constexpr float StableDrinkingY = StableWaterY - 37.f;
constexpr float PastureStopSeconds = 2.6f;
constexpr float PastureWalkSpeeds[] = {52.f, 44.f, 49.f, 56.f, 47.f, 42.f};
constexpr float PonyStepLengths[] = {30.f, 35.f, 26.f, 33.f, 28.f, 32.f};
constexpr float PonyStance = 0.64f;
constexpr float LandingDuration = 0.24f;
constexpr float CloudReleaseDuration = 0.27f;
const FRotator BoardPonyRotation(0.f, 135.f, 0.f);
const FRotator StandbyPonyRotation(0.f, 180.f, 0.f);
const FVector HeadPivot(0.f, 46.f, 110.f);
const TCHAR* PonyColours[] = {TEXT("Blue"), TEXT("Brown"), TEXT("Pink"), TEXT("Red"), TEXT("Yellow"), TEXT("Mint")};
enum EPonyFace : int32 { NeutralFace, CloudFace, HappyFace };
const FName PonyLegBones[] = {
    TEXT("leg_front_left"), TEXT("leg_front_right"), TEXT("leg_hind_left"), TEXT("leg_hind_right")
};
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

float PastureGroundHeight(const FVector& Point, float HeightOffset)
{
    const float Blend = FMath::SmoothStep(910.f, 940.f, static_cast<float>(Point.Y));
    return FMath::Lerp(MeadowFloorZ, StableFloorZ, Blend) + HeightOffset;
}

float PastureRestTime(int32 Colour)
{
    return 0.7f + 0.65f * Colour;
}

float StableArchX(int32 Colour)
{
    return Colour < 3 ? -50.f : 170.f;
}

bool UsesSideMeadow(int32 Colour)
{
    // The two outer ponies use the narrow side paths, one pony per path.
    return Colour == 0 || Colour == 5;
}

FVector GetPastureExit(int32 Colour)
{
    // Three lanes on each side keep the grazing spots outside the board and inside the side fences.
    const bool bLeft = Colour < 3;
    const int32 Lane = bLeft ? Colour : 5 - Colour;
    const float X = bLeft ? (Lane == 0 ? -118.f : -128.f) : (Lane == 0 ? 678.f : 688.f);
    return FVector(X,
        810.f + Lane * 28.f, MeadowFloorZ);
}

FVector GetMeadowGrazeSpot(int32 Colour)
{
    if (UsesSideMeadow(Colour))
    {
        // The board plinth ends at X=-90 and X=650. Leave room for the
        // muzzle, tail and hooves even when the pony turns across its path.
        return FVector(Colour == 0 ? -170.f : 730.f, 180.f, MeadowFloorZ);
    }
    return GetPastureExit(Colour);
}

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
    const bool bFallback = StandbyPonies.IsValidIndex(ColourIndex)
        && StandbyPonies[ColourIndex]->GetStaticMesh() == FallbackPonyMesh;
    const int32 Stall = ColourIndex % 3;
    return FVector(StableArchX(ColourIndex) + (Stall - 1) * 40.f,
        1015.f + 79.f * Stall, StableFloorZ + (bFallback ? 19.f : 0.f));
}

FVector AXiaomaBoardActor::GetCellWorldLocation(FIntPoint Cell) const
{
    const int32 Row = FMath::Clamp(Cell.X, 0, FXiaomaPuzzle::Size - 1);
    const int32 Column = FMath::Clamp(Cell.Y, 0, FXiaomaPuzzle::Size - 1);
    return GetActorLocation() + FVector((FXiaomaPuzzle::Size - 1 - Column) * 112.f,
        (FXiaomaPuzzle::Size - 1 - Row) * 112.f, 0.f);
}

bool AXiaomaBoardActor::TryGetSettledCellSurfaceZ(int32 Index, float& SurfaceZ) const
{
    if (!Tiles.IsValidIndex(Index))
    {
        return false;
    }
    const UStaticMeshComponent* Tile = Tiles[Index];
    // The intro and bounce translate the tile without changing its settled support height.
    const float SettledOffset = GetSettledTileZ(Index) - Tile->GetRelativeLocation().Z;
    SurfaceZ = Tile->Bounds.Origin.Z + Tile->Bounds.BoxExtent.Z
        + GetActorTransform().TransformVector(FVector(0.f, 0.f, SettledOffset)).Z;
    return true;
}

float AXiaomaBoardActor::GetSettledTileZ(int32 Index) const
{
    const float RestZ = TileBaseZ.IsValidIndex(Index) ? TileBaseZ[Index] : 0.f;
    return RestZ + (Index == HighlightedCell ? 5.f : 0.f);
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
    PonyStyleMaterial = CloudBase;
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
    PonyGaits.SetNum(6);
    PonyGaitMeshes.SetNum(6);
    for (int32 Colour = 0; Colour < 6; ++Colour)
    {
        UStaticMeshComponent* Standby = NewObject<UStaticMeshComponent>(this);
        UStaticMesh* Character = LoadObject<UStaticMesh>(nullptr, PonyAssetPaths[Colour]);
        Standby->SetStaticMesh(Character ? Character : Sphere);
        Standby->SetupAttachment(SceneRoot);
        Standby->SetRelativeScale3D(Character ? FVector(0.48f) : FVector(0.38f));
        Standby->SetRelativeRotation(StandbyPonyRotation);
        Standby->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Standby->SetCollisionResponseToAllChannels(ECR_Ignore);
        Standby->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
        Standby->RegisterComponent();
        AddInstanceComponent(Standby);
        StandbyPonies.Add(Standby);
        SetPonyAppearance(Standby, Colour);
        const FString GaitName = FString::Printf(TEXT("SK_PonyGaitBody_%s"), PonyColours[Colour]);
        AddPonyGait(Colour, LoadObject<USkeletalMesh>(nullptr,
            *FString::Printf(TEXT("/Game/Ponies/%s.%s"), *GaitName, *GaitName)));
        const FVector Home = GetStandbyLocation(Colour);
        Standby->SetRelativeLocation(Home);
        PasturePonies.Add({0.f, Home, StandbyPonyRotation});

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

    BuildPastureProps(Cube, CloudBase);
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
            XiaomaPonyStyling::Clear(Face->StyleParts);
            Face->StyleColour = INDEX_NONE;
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
    Face->Head->SetRelativeScale3D(XiaomaPonyStyling::HeadScale(Colour));
    if (Face->StyleColour != Colour)
    {
        XiaomaPonyStyling::Apply(Colour, Face->Head, Pony, FallbackPonyMesh, PonyStyleMaterial, Face->StyleParts);
        Face->StyleColour = Colour;
    }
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

void AXiaomaBoardActor::AddPonyGait(int32 Colour, USkeletalMesh* Mesh)
{
    UStaticMeshComponent* Pony = StandbyPonies[Colour];
    const TArray<FSkeletalMaterial>* Slots = Mesh ? &Mesh->GetMaterials() : nullptr;
    if (!Slots || Slots->IsEmpty() || Pony->GetStaticMesh() != PonyAppearances[Colour].Body)
    {
        return;
    }
    const FReferenceSkeleton& Skeleton = Mesh->GetRefSkeleton();
    FPonyGait& Gait = PonyGaits[Colour];
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(PonyLegBones); ++Index)
    {
        FPonyLeg& Leg = Gait.Legs[Index];
        Leg.Bone = Skeleton.FindBoneIndex(PonyLegBones[Index]);
        if (Leg.Bone <= 0)
        {
            return;
        }
        Leg.Rest = FTransform(Mesh->GetComposedRefPoseMatrix(Leg.Bone));
        Leg.Parent = FTransform(Mesh->GetComposedRefPoseMatrix(Skeleton.GetParentIndex(Leg.Bone)));
        // The hoof sole is two centimeters forward of the leg axis in every colour.
        Leg.Hoof = FVector(Leg.Rest.GetLocation().X, Leg.Rest.GetLocation().Y + 2.f, 0.f);
    }
    auto* Body = NewObject<UPoseableMeshComponent>(this);
    Body->SetupAttachment(Pony);
    Body->SetSkinnedAssetAndUpdate(Mesh);
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Body->RegisterComponent();
    AddInstanceComponent(Body);
    PonyGaitMeshes[Colour] = Body;
    // Keep the proxy visible to the board's interaction logic while the gait mesh draws the body.
    Pony->SetRenderInMainPass(false);
    Pony->SetRenderInDepthPass(false);
    Pony->SetCastShadow(false);
    Pony->SetAffectDistanceFieldLighting(false);
    Pony->SetVisibleInRayTracing(false);
}

void AXiaomaBoardActor::PosePonyLegs(int32 Colour, const FVector (&Offsets)[4], float Blend)
{
    UPoseableMeshComponent* Body = PonyGaitMeshes[Colour];
    if (!Body)
    {
        return;
    }
    FPonyGait& Gait = PonyGaits[Colour];
    bool bAtRest = true;
    for (const FVector& Offset : Offsets)
    {
        bAtRest &= (Offset * Blend).IsNearlyZero();
    }
    if (bAtRest && Gait.bAtRest)
    {
        return;
    }
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(PonyLegBones); ++Index)
    {
        const FPonyLeg& Leg = Gait.Legs[Index];
        Gait.Offsets[Index] = Offsets[Index] * Blend;
        const FVector From = Leg.Hoof - Leg.Rest.GetLocation();
        const FVector To = From + Gait.Offsets[Index];
        const FQuat Swing = FQuat::FindBetweenNormals(From.GetSafeNormal(), To.GetSafeNormal());
        // Rotate around the shoulder, then absorb a small change in reach at the soft upper joint.
        const FVector Reach = (To - Swing.RotateVector(From)).GetClampedToMaxSize(13.f);
        const FTransform Pose(Swing * Leg.Rest.GetRotation(), Leg.Rest.GetLocation() + Reach,
            Leg.Rest.GetScale3D());
        Body->BoneSpaceTransforms[Leg.Bone] = Pose.GetRelativeTransform(Leg.Parent);
    }
    Gait.bAtRest = bAtRest;
    Body->MarkRefreshTransformDirty();
}

void AXiaomaBoardActor::PosePonyJump(int32 Colour, float Tuck, float Push, float Blend)
{
    const FVector Front(0.f, -13.f * Tuck, 22.f * Tuck);
    const FVector Hind(0.f, 8.f * Tuck - 12.f * Push, 15.f * Tuck);
    const FVector Offsets[4] = {Front, Front * 0.92f, Hind * 0.90f, Hind};
    PosePonyLegs(Colour, Offsets, Blend);
}

void AXiaomaBoardActor::RefreshBoard(const FXiaomaLevel& Level, const TArray<uint8>& Cells, bool bAnimate,
    int32 AnimatedCell, float CastWindup)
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
        const bool bNewStandby = !PlacedByRegion[Colour] && !Flight.bStandbyVisible;
        if (!bAnimate && (PreviousRegions != Level.Regions || Flight.Elapsed >= 0.f || bNewStandby))
        {
            Flight = FPonyFlight{};
            StandbyHopTime[Colour] = 0.f;
            StandbyRejectTime[Colour] = 0.f;
            PasturePonies[Colour] = {0.f, GetStandbyLocation(Colour), StandbyPonyRotation};
            Carrier->SetRelativeLocation(PasturePonies[Colour].GroundPosition);
            Carrier->SetRelativeRotation(StandbyPonyRotation);
            Carrier->SetRelativeScale3D(FVector(Carrier->GetStaticMesh() == FallbackPonyMesh ? 0.38f : 0.48f));
            PosePonyJump(Colour, 0.f, 0.f);
            SetPonyExpression(Carrier, NeutralFace, FRotator::ZeroRotator);
            Clouds[Colour]->SetVisibility(false, true);
        }
        else if (bAnimate && Cells.IsValidIndex(AnimatedCell) && Level.Regions[AnimatedCell] == Colour)
        {
            const bool bRecall = Cells[AnimatedCell] != 2;
            const bool bReverseFlight = Flight.Elapsed >= 0.f
                && (bRecall ? Flight.TargetCell == AnimatedCell : Flight.TargetCell == INDEX_NONE);
            USceneComponent* Cloud = Clouds[Colour];
            const float BoardingTime = FMath::Max(0.f, Flight.Elapsed - Flight.CastWindup) + Flight.BoardingElapsed;
            const FVector Destination = bRecall ? PasturePonies[Colour].GroundPosition : PonyRestPositions[AnimatedCell];
            if (bReverseFlight && !Flight.bSkipBoarding && BoardingTime <= CloudApproachDuration
                && Flight.Start.Equals(Destination))
            {
                Flight.TargetCell = bRecall ? INDEX_NONE : AnimatedCell;
                Flight.Elapsed = -1.f;
                Flight.CloudRemaining = Cloud->IsVisible() ? CloudReleaseDuration : 0.f;
                Flight.CloudReleaseScale = Cloud->GetRelativeScale3D();
                Carrier->SetRelativeRotation(bRecall ? PasturePonies[Colour].Facing : BoardPonyRotation);
                PosePonyJump(Colour, 0.f, 0.f);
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
                for (int32 Index = 0; Index < UE_ARRAY_COUNT(PonyLegBones); ++Index)
                {
                    Flight.RideHooves[Index] = PonyGaits[Colour].Offsets[Index];
                }
            }
            if (!bReverseFlight)
            {
                const bool bFallback = Carrier->GetStaticMesh() == FallbackPonyMesh;
                Flight.Start = bRecall ? PonyRestPositions[AnimatedCell] : PasturePonies[Colour].GroundPosition;
                Flight.StartYaw = bRecall ? BoardPonyRotation.Yaw : PasturePonies[Colour].Facing.Yaw;
                Flight.StartScale = bRecall ? (bFallback ? 0.36f : 0.45f) : (bFallback ? 0.38f : 0.48f);
            }
            Flight.TargetCell = bRecall ? INDEX_NONE : AnimatedCell;
            Flight.Elapsed = 0.f;
            Flight.CastWindup = CastWindup >= 0.f ? CastWindup : AXiaomaHerdsman::SummonWindupSeconds;
            Flight.CloudRemaining = 0.f;
            StandbyHopTime[Colour] = 0.f;
            StandbyRejectTime[Colour] = 0.f;
            if (!bReverseFlight)
            {
                Carrier->SetRelativeLocation(Flight.Start);
                Carrier->SetRelativeRotation(FRotator(0.f, Flight.StartYaw, 0.f));
                Carrier->SetRelativeScale3D(FVector(Flight.StartScale));
                PosePonyJump(Colour, 0.f, 0.f);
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
        Tiles[Index]->SetRelativeLocation(FVector(BasePos.X, BasePos.Y, GetSettledTileZ(Index)));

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
        Flight.End = Flight.TargetCell == INDEX_NONE
            ? PasturePonies[Colour].GroundPosition : PonyRestPositions[Flight.TargetCell];
        const bool bInFlight = Flight.Elapsed >= 0.f;
        SetPonyVisible(StandbyPonies[Colour], bInFlight || Flight.bStandbyVisible);
        if (bInFlight)
        {
            StandbyPonies[Colour]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        }
    }
}

bool AXiaomaBoardActor::RequestRestingPonyExit(int32 ColourIndex)
{
    if (!PasturePonies.IsValidIndex(ColourIndex) || PonyFlights[ColourIndex].Elapsed >= 0.f
        || !PonyFlights[ColourIndex].bStandbyVisible)
    {
        return false;
    }

    FPasturePony& Pony = PasturePonies[ColourIndex];
    if (Pony.ExitDuration > 0.f)
    {
        return true;
    }
    if (Pony.GroundPosition.Y <= 880.f)
    {
        return false;
    }

    Pony.ExitStart = Pony.GroundPosition;
    Pony.ExitStartYaw = Pony.Facing.Yaw;
    Pony.ExitElapsed = 0.f;
    Pony.ExitDuration = FMath::Max(0.45f, static_cast<float>(Pony.ExitStart.Y - StableApronY) / 95.f);
    Pony.LandingRest = 0.f;
    StandbyHopTime[ColourIndex] = 0.f;
    StandbyRejectTime[ColourIndex] = 0.f;
    SetActorTickEnabled(true);
    return true;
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
        Tiles[Idx]->SetRelativeLocation(FVector(BasePos.X, BasePos.Y, GetSettledTileZ(Idx)));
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
            StandbyPonies[ColourIndex]->GetComponentLocation());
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
    float Height, const FRotator& RestRotation, bool bStandby)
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
    const bool bFallback = Pony->GetStaticMesh() == FallbackPonyMesh;
    const float Scale = bStandby ? (bFallback ? 0.38f : 0.48f) : (bFallback ? 0.36f : 0.45f);
    const float Shape = Intensity * (0.17f * Squash - 0.08f * Arc);
    const float Pitch = Intensity * (7.f * Squash + 12.f * Arc * (2.f * Air - 1.f));
    Pony->SetRelativeLocation(Rest + RestRotation.RotateVector(FVector(Side, 0.f, Height * Intensity * Arc)));
    Pony->SetRelativeRotation(RestRotation + FRotator(0.f, Side, -Pitch));
    Pony->SetRelativeScale3D(FVector(1.f + Shape, 1.f + Shape, 1.f - Shape) * Scale);
    SetPonyExpression(Pony, Phase < 1.f ? HappyFace : NeutralFace,
        FRotator(-4.f * Arc, Side * 0.65f, 0.f));
    if (bStandby)
    {
        const int32 Colour = StandbyPonies.IndexOfByKey(Pony);
        PosePonyJump(Colour, Arc * (0.50f + 0.50f * Air), Arc * (1.f - Air), Intensity);
    }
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
    const float SinceCast = Flight.Elapsed - Flight.CastWindup;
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
            PosePonyJump(Colour, Arc * (0.55f + 0.45f * Air), Arc * (1.f - Air));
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
    const float DestinationYaw = Flight.TargetCell == INDEX_NONE
        ? PasturePonies[Colour].Facing.Yaw : BoardPonyRotation.Yaw;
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
    const FVector Front(0.f, -6.f * Arc, 6.f * Arc);
    const FVector Hind(0.f, 5.f * Arc, 2.f * Arc);
    FVector RideOffsets[4] = {Front, Front, Hind, Hind};
    if (Flight.bSkipBoarding)
    {
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(PonyLegBones); ++Index)
        {
            RideOffsets[Index] = FMath::Lerp(Flight.RideHooves[Index], RideOffsets[Index], Turn);
        }
    }
    PosePonyLegs(Colour, RideOffsets);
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
        PasturePonies[Colour].LandingRest = 0.55f;
        Pony->SetRelativeRotation(PasturePonies[Colour].Facing);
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

void AXiaomaBoardActor::BuildPastureProps(UStaticMesh* Cube, UMaterialInterface* BaseMaterial)
{
    auto MakeMaterial = [this, BaseMaterial](FColor Colour)
    {
        UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(BaseMaterial, this);
        Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(Colour));
        return Material;
    };
    auto AddProp = [this](UStaticMesh* Mesh, FVector Base, FVector Size, UMaterialInterface* Material)
    {
        const FBoxSphereBounds Bounds = Mesh->GetBounds();
        const FVector Scale = Size / (2.f * Bounds.BoxExtent.ComponentMax(FVector(0.1f)));
        auto* Part = NewObject<UStaticMeshComponent>(this);
        Part->SetStaticMesh(Mesh);
        Part->SetupAttachment(SceneRoot);
        Part->SetRelativeScale3D(Scale);
        Part->SetRelativeLocation(Base - Bounds.Origin * Scale + FVector(0.f, 0.f, Size.Z * 0.5f));
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetMaterial(0, Material);
        Part->RegisterComponent();
        AddInstanceComponent(Part);
        return Part;
    };
    UStaticMesh* Grass = LoadObject<UStaticMesh>(nullptr,
        TEXT("/Game/Quaternius/Nature/Grass_Common_Short.Grass_Common_Short"));
    UMaterialInterface* Wood = MakeMaterial(FColor(135, 89, 54));
    UMaterialInterface* Water = MakeMaterial(FColor(85, 172, 192));
    UMaterialInterface* Rail = MakeMaterial(FColor(106, 68, 41));
    constexpr float TroughHeight = 19.3f;
    const float RimZ = StableFloorZ + TroughHeight;
    for (int32 Arch = 0; Arch < 2; ++Arch)
    {
        const float X = StableArchX(Arch * 3);
        AddProp(Cube, FVector(X, StableWaterY, StableFloorZ), FVector(156.f, 24.f, TroughHeight), Wood);
        AddProp(Cube, FVector(X, StableWaterY, RimZ), FVector(144.f, 21.6f, 2.f), Water);
        for (const float Side : {-1.f, 1.f})
        {
            AddProp(Cube, FVector(X, StableWaterY + Side * 11.4f, RimZ), FVector(156.f, 1.2f, 2.9f), Wood);
            AddProp(Cube, FVector(X + Side * 76.f, StableWaterY, RimZ), FVector(4.f, 21.6f, 2.9f), Wood);
        }
    }

    // Mount the rails to the jambs on the inner face of the two arches.
    // Each opening has 128 cm of clearance between the four gateposts.
    constexpr float FenceY = 936.f;
    constexpr float PostFootZ = StableFloorZ - 1.f;
    UMaterialInterface* RailCap = MakeMaterial(FColor(159, 115, 73));
    const auto AddFencePiece = [&](FVector Base, FVector Size, UMaterialInterface* Material)
    {
        AddProp(Cube, Base, Size, Material)->ComponentTags.Add(TEXT("StableFence"));
    };
    for (const float X : {-119.f, 19.f, 101.f, 239.f})
    {
        AddFencePiece(FVector(X, FenceY, PostFootZ), FVector(10.f, 13.f, 75.f), Rail);
        AddFencePiece(FVector(X, FenceY, StableFloorZ + 74.f), FVector(10.f, 15.f, 3.f), RailCap);
    }

    struct FStableRail
    {
        float StartX;
        float EndX;
        float JambX;
    };
    const FStableRail Rails[] = {{-158.f, -119.f, -154.f}, {19.f, 57.f, 53.f},
        {63.f, 101.f, 67.f}, {239.f, 278.f, 274.f}};
    for (const FStableRail& Span : Rails)
    {
        // The vertical mounting blocks overlap the timber uprights rather than floating clear of them.
        AddFencePiece(FVector(Span.JambX, FenceY - 2.5f, StableFloorZ + 13.f),
            FVector(11.f, 15.f, 55.f), Rail);
        const float CenterX = (Span.StartX + Span.EndX) * 0.5f;
        const float Width = Span.EndX - Span.StartX + 4.f;
        for (const float Height : {25.f, 52.f})
        {
            AddFencePiece(FVector(CenterX, FenceY, StableFloorZ + Height),
                FVector(Width, 9.f, 11.f), Rail);
        }
    }
    // Short returns join the existing diagonal fence at Y=680 without blocking either side lane.
    for (const float CenterX : {-294.f, 854.f})
    {
        constexpr float Y = 680.f;
        auto AddReturn = [&](FVector Base, FVector Size)
        {
            AddProp(Cube, Base, Size, Rail)->ComponentTags.Add(TEXT("MeadowFence"));
        };
        for (const float Offset : {-43.f, 43.f})
        {
            AddReturn(FVector(CenterX + Offset, Y, MeadowFloorZ), FVector(8.f, 10.f, 52.f));
        }
        for (const float Height : {16.f, 37.f})
        {
            AddReturn(FVector(CenterX, Y, MeadowFloorZ + Height), FVector(86.f, 7.f, 8.f));
        }
    }

    if (Grass)
    {
        UMaterialInterface* Green = MakeMaterial(FColor(104, 153, 53));
        for (int32 Colour = 0; Colour < StandbyPonies.Num(); ++Colour)
        {
            const FVector GrazeSpot = GetMeadowGrazeSpot(Colour);
            AddProp(Grass, GrazeSpot + FVector(-8.f, 27.f, 0.f), FVector(18.f, 12.f, 11.f), Green);
            AddProp(Grass, GrazeSpot + FVector(9.f, 30.f, 0.f), FVector(15.f, 11.f, 9.f), Green);
        }
    }
}

void AXiaomaBoardActor::UpdatePasturePony(int32 Colour, float DeltaSeconds)
{
    FPasturePony& PonyState = PasturePonies[Colour];
    if (PonyState.LandingRest > 0.f)
    {
        if (PonyFlights[Colour].CloudRemaining <= 0.f)
        {
            PonyState.LandingRest = FMath::Max(0.f, PonyState.LandingRest - DeltaSeconds);
        }
        return;
    }
    UStaticMeshComponent* Pony = StandbyPonies[Colour];
    const FVector Home = GetStandbyLocation(Colour);
    const float HeightOffset = Home.Z - StableFloorZ;
    const bool bSideMeadow = UsesSideMeadow(Colour);
    const FVector Graze = GetMeadowGrazeSpot(Colour) + FVector(0.f, 0.f, HeightOffset);
    const FVector MeadowEntrance(Graze.X, bSideMeadow ? 786.f : Graze.Y, Graze.Z);
    const FVector Apron(Home.X, StableApronY, MeadowFloorZ + HeightOffset);
    const FVector Drink(Home.X, StableDrinkingY, Home.Z);
    const float Speed = PastureWalkSpeeds[Colour];
    const float StepLength = PonyStepLengths[Colour];
    const float Rest = PastureRestTime(Colour);
    const float ToApron = FVector::Dist2D(Home, Apron) / Speed;
    const float ToEntrance = FVector::Dist2D(Apron, MeadowEntrance) / Speed;
    const float AlongSide = FVector::Dist2D(MeadowEntrance, Graze) / Speed;
    const float ToDrink = FVector::Dist2D(Apron, Drink) / Speed;
    const float BackToStall = FVector::Dist2D(Drink, Home) / Speed;
    const float Cycle = Rest + ToApron + 2.f * (ToEntrance + AlongSide + PastureStopSeconds)
        + ToDrink + BackToStall;
    PonyState.Elapsed = FMath::Fmod(PonyState.Elapsed + DeltaSeconds, Cycle);
    float Time = PonyState.Elapsed - Rest;
    FVector Position = Home;
    float Yaw = StandbyPonyRotation.Yaw;
    float Activity = 0.f;
    float Stride = 0.f;
    bool bDrinking = false;
    const bool bArticulated = PonyGaitMeshes[Colour] != nullptr;
    FVector HoofOffsets[4] = {};
    auto Walk = [&](const FVector& Start, const FVector& End, float Seconds, float StartYaw, float EndYaw)
    {
        const float Blend = FMath::SmoothStep(0.f, Seconds, Time);
        Position = FMath::Lerp(Start, End, Blend);
        // Follow the shallow approach to the stable floor.
        Position.Z = PastureGroundHeight(Position, HeightOffset);
        const float Heading = (End - Start).Rotation().Yaw - 90.f;
        const float TurnSeconds = FMath::Min(0.85f, 0.28f * Seconds);
        const auto YawAtTime = [&](float At)
        {
            const float TurnIn = FMath::SmoothStep(0.f, TurnSeconds, At);
            const float TurnOut = FMath::SmoothStep(Seconds - TurnSeconds, Seconds, At);
            return StartYaw + TurnIn * FMath::FindDeltaAngleDegrees(StartYaw, Heading)
                + TurnOut * FMath::FindDeltaAngleDegrees(Heading, EndYaw);
        };
        Yaw = YawAtTime(Time);
        const float Length = FVector::Dist2D(Start, End);
        const float Distance = Length * Blend;
        if (!bArticulated)
        {
            Stride = FMath::Sin(2.f * PI * Distance / 24.f) * FMath::Sin(PI * Time / Seconds);
            return;
        }

        const float FootfallStrength = FMath::SmoothStep(0.f, 4.f, FMath::Min(Distance, Length - Distance));
        const float CycleDistance = Distance / StepLength;
        Stride = 0.40f * FMath::Sin(4.f * PI * CycleDistance) * FootfallStrength;
        const FRotator Facing(0.f, Yaw, 0.f);
        constexpr float Scale = 0.48f;
        constexpr float FootfallPhase[4] = {0.f, 0.50f, 0.25f, 0.75f};
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(PonyLegBones); ++Index)
        {
            const FVector Sole = PonyGaits[Colour].Legs[Index].Hoof;
            const auto FootprintAt = [&](float Along)
            {
                const float Alpha = FMath::Clamp(Along / Length, 0.f, 1.f);
                // Invert smoothstep to match the heading at the time of the footfall.
                const float At = Seconds * (0.5f - FMath::Sin(FMath::Asin(1.f - 2.f * Alpha) / 3.f));
                const FRotator FootFacing(0.f, YawAtTime(At), 0.f);
                FVector Point = FMath::Lerp(Start, End, Alpha) + FootFacing.RotateVector(Sole * Scale);
                Point.Z = PastureGroundHeight(Point, HeightOffset);
                return Point;
            };
            const float Phase = FMath::Frac(CycleDistance + FootfallPhase[Index]);
            const float Plant = Distance + (0.5f * PonyStance - Phase) * StepLength;
            FVector StepTarget = FootprintAt(Plant);
            float Lift = 0.f;
            if (Phase > PonyStance)
            {
                const float Swing = (Phase - PonyStance) / (1.f - PonyStance);
                StepTarget = FMath::Lerp(StepTarget, FootprintAt(Plant + StepLength),
                    FMath::SmoothStep(0.f, 1.f, Swing));
                Lift = 5.7f * FMath::Square(FMath::Sin(PI * Swing));
            }
            FVector Local = Facing.UnrotateVector(StepTarget - Position) / Scale - Sole;
            Local.Z = 0.f;
            HoofOffsets[Index] = FootfallStrength * Local.GetClampedToMaxSize(24.f);
            HoofOffsets[Index].Z = FootfallStrength
                * (FMath::Clamp(StepTarget.Z - Position.Z, -9.5, 8.0) + Lift - 1.4f * FMath::Abs(Stride))
                / Scale;
        }
    };
    auto LowerHead = [&](const FVector& Spot, float Facing)
    {
        Position = Spot;
        Yaw = Facing;
        Activity = FMath::SmoothStep(0.f, 0.35f, Time)
            * (1.f - FMath::SmoothStep(PastureStopSeconds - 0.40f, PastureStopSeconds, Time));
    };
    if (PonyState.ExitDuration > 0.f)
    {
        PonyState.ExitElapsed = FMath::Min(PonyState.ExitElapsed + DeltaSeconds, PonyState.ExitDuration);
        Time = PonyState.ExitElapsed;
        Walk(PonyState.ExitStart, Apron, PonyState.ExitDuration, PonyState.ExitStartYaw, -180.f);
        if (PonyState.ExitElapsed >= PonyState.ExitDuration)
        {
            PonyState.ExitDuration = 0.f;
            PonyState.Elapsed = Rest + ToApron;
        }
    }
    else if (Time < 0.f)
    {
        Position = Home;
    }
    else if (Time < ToApron)
    {
        Walk(Home, Apron, ToApron, StandbyPonyRotation.Yaw, -180.f);
    }
    else if ((Time -= ToApron) < ToEntrance)
    {
        Walk(Apron, MeadowEntrance, ToEntrance, -180.f, bSideMeadow ? 180.f : 0.f);
    }
    else if ((Time -= ToEntrance) < AlongSide)
    {
        Walk(MeadowEntrance, Graze, AlongSide, 180.f, 0.f);
    }
    else if ((Time -= AlongSide) < PastureStopSeconds)
    {
        LowerHead(Graze, 0.f);
    }
    else if ((Time -= PastureStopSeconds) < AlongSide)
    {
        Walk(Graze, MeadowEntrance, AlongSide, 0.f, 0.f);
    }
    else if ((Time -= AlongSide) < ToEntrance)
    {
        Walk(MeadowEntrance, Apron, ToEntrance, 0.f, 0.f);
    }
    else if ((Time -= ToEntrance) < ToDrink)
    {
        Walk(Apron, Drink, ToDrink, 0.f, 0.f);
    }
    else if ((Time -= ToDrink) < PastureStopSeconds)
    {
        bDrinking = true;
        LowerHead(Drink, 0.f);
    }
    else
    {
        Time -= PastureStopSeconds;
        Walk(Drink, Home, BackToStall, 0.f, StandbyPonyRotation.Yaw);
    }

    const float Nibble = FMath::Sin(Time * (bDrinking ? 10.f : 7.f));
    PonyState.GroundPosition = Position;
    PonyState.Facing = FRotator(0.f, Yaw, 0.f);
    // Compress the body vertically from the hoof plane so the feet stay planted.
    // The neck supplies the downward rotation and each prop meets the lowered muzzle.
    const float BaseScale = Pony->GetStaticMesh() == FallbackPonyMesh ? 0.38f : 0.48f;
    const float Compression = Activity * (bDrinking ? 0.14f : 0.19f);
    Pony->SetRelativeScale3D(FVector(1.f, 1.f, 1.f - Compression) * BaseScale);
    Pony->SetRelativeLocation(Position + FVector(0.f, 0.f, 1.4f * FMath::Abs(Stride)));
    Pony->SetRelativeRotation(bArticulated ? PonyState.Facing : FRotator(2.f * Stride, Yaw, 2.5f * Stride));
    PosePonyLegs(Colour, HoofOffsets);
    SetPonyExpression(Pony, NeutralFace,
        FRotator(0.f, Activity * Nibble, Activity * ((bDrinking ? 60.f : 58.f) + 2.f * Nibble)));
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
            PosePonyHop(Pony, PasturePonies[Colour].GroundPosition,
                1.f - StandbyHopTime[Colour] / HopDuration, 34.f, PasturePonies[Colour].Facing, true);
        }
        else if (StandbyRejectTime[Colour] > 0.f)
        {
            StandbyRejectTime[Colour] = FMath::Max(0.f, StandbyRejectTime[Colour] - DeltaSeconds);
            const float T = 1.f - StandbyRejectTime[Colour] / RejectDuration;
            const float Shake = 24.f * FMath::Sin(T * PI * 4.f) * FMath::Sin(T * PI);
            FVector Hooves[4];
            const float Settle = StandbyRejectTime[Colour] > 0.f ? FMath::Exp(-18.f * DeltaSeconds) : 0.f;
            for (int32 Index = 0; Index < UE_ARRAY_COUNT(PonyLegBones); ++Index)
            {
                Hooves[Index] = PonyGaits[Colour].Offsets[Index] * Settle;
            }
            PosePonyLegs(Colour, Hooves);
            if (PonyFaces.Contains(Pony))
            {
                SetPonyExpression(Pony, NeutralFace, FRotator(0.f, Shake, 0.f));
            }
            else
            {
                Pony->SetRelativeRotation(PasturePonies[Colour].Facing + FRotator(0.f, Shake, 0.f));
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
            const FVector Cur = Tiles[Idx]->GetRelativeLocation();
            Tiles[Idx]->SetRelativeLocation(FVector(Cur.X, Cur.Y, GetSettledTileZ(Idx) + Dip));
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
            const FVector Cur = Tiles[i]->GetRelativeLocation();
            Tiles[i]->SetRelativeLocation(FVector(Cur.X, Cur.Y, GetSettledTileZ(i) + Drop));
        }
        for (int32 Colour = 0; Colour < StandbyPonies.Num(); ++Colour)
        {
            if (!StandbyPonies[Colour] || !StandbyPonies[Colour]->IsVisible()) continue;
            const float Delay = 0.42f + Colour * 0.085f;
            const float T = FMath::Clamp((IntroElapsed - Delay) / 0.36f, 0.f, 1.f);
            const float Arc = FMath::Sin(T * PI) * 85.f + (1.f - T) * 110.f;
            StandbyPonies[Colour]->SetRelativeLocation(GetStandbyLocation(Colour) + FVector(0.f, 0.f, Arc));
            PosePonyJump(Colour, FMath::Sin(PI * T), 0.f);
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
            if (StandbyPonies[Colour]->IsVisible() && PonyFlights[Colour].Elapsed < 0.f
                && StandbyHopTime[Colour] <= 0.f && StandbyRejectTime[Colour] <= 0.f)
            {
                UpdatePasturePony(Colour, DeltaSeconds);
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
            const FVector Cur = Tiles[i]->GetRelativeLocation();
            Tiles[i]->SetRelativeLocation(FVector(Cur.X, Cur.Y, GetSettledTileZ(i)));
        }
    }
    for (int32 c = 0; c < StandbyPonies.Num(); ++c)
    {
        if (StandbyPonies[c] && StandbyPonies[c]->IsVisible())
        {
            const bool bExitRequested = PasturePonies[c].ExitDuration > 0.f;
            PasturePonies[c] = {0.f, GetStandbyLocation(c), StandbyPonyRotation};
            if (bExitRequested)
            {
                RequestRestingPonyExit(c);
            }
            StandbyPonies[c]->SetRelativeLocation(PasturePonies[c].GroundPosition);
            StandbyPonies[c]->SetRelativeRotation(PasturePonies[c].Facing);
            PosePonyJump(c, 0.f, 0.f);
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
