#include "XiaomaStele.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

AXiaomaStele::AXiaomaStele()
{
    PrimaryActorTick.bCanEverTick = true;
    SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent = SceneRoot;

    StandMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StandMesh"));
    StandMesh->SetupAttachment(SceneRoot);
    StandMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    MarkerMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MarkerMesh"));
    MarkerMesh->SetupAttachment(SceneRoot);
    MarkerMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AXiaomaStele::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (MarkerMesh && MarkerMesh->IsVisible())
    {
        HoverPhase += DeltaTime * 2.4f;
        FVector Loc = MarkerMesh->GetRelativeLocation();
        Loc.Z = BaseMarkerZ + FMath::Sin(HoverPhase) * 3.5f;
        MarkerMesh->SetRelativeLocation(Loc);

        FRotator Rot = MarkerMesh->GetRelativeRotation();
        Rot.Yaw = FMath::Fmod(Rot.Yaw + DeltaTime * 65.f, 360.f);
        MarkerMesh->SetRelativeRotation(Rot);
    }
}

void AXiaomaStele::SetupStele(const FXiaomaSteleDef& InDef, const FVector& WorldLocation)
{
    Def = InDef;
    bHasBeenRead = false;
    HoverPhase = static_cast<float>((InDef.Cell.X * 7 + InDef.Cell.Y * 13) % 10) * 0.6f;
    SetActorLocation(WorldLocation);

    // 优先采用 Quaternius 牧场木质讲台，按包围盒自动贴地并缩放到棋盘格内不遮挡角色的尺寸
    UStaticMesh* StandAsset = LoadObject<UStaticMesh>(nullptr,
        TEXT("/Game/Quaternius/Props/BookStand.BookStand"));
    if (StandAsset)
    {
        StandMesh->SetStaticMesh(StandAsset);
        const FBoxSphereBounds Bounds = StandAsset->GetBounds();
        const float RawHeight = FMath::Max(1.f, Bounds.BoxExtent.Z * 2.f);
        const float RawWidth = FMath::Max(1.f, FMath::Max(Bounds.BoxExtent.X, Bounds.BoxExtent.Y) * 2.f);
        const float TargetHeight = 62.f;
        const float MaxWidth = 52.f;
        const float Scale = FMath::Min(TargetHeight / RawHeight, MaxWidth / RawWidth);
        const float BottomZ = Bounds.Origin.Z - Bounds.BoxExtent.Z;
        StandMesh->SetRelativeScale3D(FVector(Scale));
        // 靠向棋盘格后方边缘一点点，让主角站上格子时不会被讲台挡住身体
        StandMesh->SetRelativeLocation(FVector(-18.f, 0.f, -BottomZ * Scale));
        // 朝向镜头（+X 方向为前）
        StandMesh->SetRelativeRotation(FRotator(0.f, 180.f, 0.f));

        const float TopZ = (Bounds.Origin.Z + Bounds.BoxExtent.Z - BottomZ) * Scale;
        BaseMarkerZ = TopZ + 14.f;
    }
    else
    {
        // 兜底：使用风格化木桥板材与石块组合，避免纯白盒灰方块
        UStaticMesh* PlankAsset = LoadObject<UStaticMesh>(nullptr,
            TEXT("/Game/Props/BridgeTrim.BridgeTrim"));
        if (!PlankAsset)
        {
            PlankAsset = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
        }
        if (PlankAsset)
        {
            StandMesh->SetStaticMesh(PlankAsset);
            const FBoxSphereBounds Bounds = PlankAsset->GetBounds();
            const float RawHeight = FMath::Max(1.f, Bounds.BoxExtent.Z * 2.f);
            const float ScaleZ = 56.f / RawHeight;
            const float BottomZ = Bounds.Origin.Z - Bounds.BoxExtent.Z;
            StandMesh->SetRelativeScale3D(FVector(0.35f, 0.35f, ScaleZ));
            StandMesh->SetRelativeLocation(FVector(-18.f, 0.f, -BottomZ * ScaleZ));
            if (UMaterialInterface* WoodMat = LoadObject<UMaterialInterface>(nullptr,
                TEXT("/Game/Materials/MI_Village_Wood.MI_Village_Wood")))
            {
                StandMesh->SetMaterial(0, WoodMat);
            }
            BaseMarkerZ = 70.f;
        }
    }

    // 顶部悬浮金色提示星标：一眼区分「教学告示牌」与「灰石解谜碑」
    UStaticMesh* StarAsset = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Props/HintStar.HintStar"));
    if (!StarAsset)
    {
        StarAsset = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    }
    if (StarAsset)
    {
        MarkerMesh->SetStaticMesh(StarAsset);
        const FBoxSphereBounds StarBounds = StarAsset->GetBounds();
        const float MaxExtent = FMath::Max(1.f, StarBounds.BoxExtent.GetMax());
        const float StarScale = 10.f / MaxExtent;
        MarkerMesh->SetRelativeScale3D(FVector(StarScale));
        MarkerMesh->SetRelativeLocation(FVector(-18.f, 0.f, BaseMarkerZ));
        if (UMaterialInterface* GoldMat = LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/Props/MI_HintStarGold.MI_HintStarGold")))
        {
            MarkerMesh->SetMaterial(0, GoldMat);
        }
    }
}

bool AXiaomaStele::TryInteract(FIntPoint Cell)
{
    if (Cell != Def.Cell)
    {
        return false;
    }
    if (!bHasBeenRead)
    {
        bHasBeenRead = true;
        // 读过一次后星标略微缩小，表示已阅读（仍可重复按 E 重温提示，不进存档）
        if (MarkerMesh)
        {
            MarkerMesh->SetRelativeScale3D(MarkerMesh->GetRelativeScale3D() * 0.65f);
        }
    }
    return true;
}
