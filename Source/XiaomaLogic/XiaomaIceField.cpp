#include "XiaomaIceField.h"
#include "XiaomaBoardActor.h"
#include "XiaomaMaterials.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
/** 地板顶面在 z≈8，格子边长 112 */
constexpr float IceCellStep = 112.f;
/** 冰面比地板高一点点：太厚会把小马和主角的脚埋进去 */
constexpr float IceTopZ = 13.f;
constexpr float IceThickness = 5.f;
constexpr float IceCenterZ = IceTopZ - IceThickness * 0.5f;
constexpr float IceLinkLength = 34.f;
// Recess connecting strips under the discs to avoid coplanar translucent surfaces.
constexpr float IceLinkThickness = IceThickness - 0.35f;

const FColor IceBlue(150, 203, 211);
const FColor IceFrost(218, 239, 235);
}

AXiaomaIceField::AXiaomaIceField()
{
    PrimaryActorTick.bCanEverTick = false;
    SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent = SceneRoot;
}

UStaticMeshComponent* AXiaomaIceField::AddPart(const TCHAR* BaseName, UStaticMesh* Mesh,
    const FVector& Location, const FVector& Scale, const FColor& Colour)
{
    // 运行时建件：同一种部件会有很多个，名字必须唯一，否则 RegisterComponent 会断言
    const FName UniqueName = MakeUniqueObjectName(this, UStaticMeshComponent::StaticClass(), FName(BaseName));
    UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this, UniqueName);
    Comp->SetupAttachment(SceneRoot);
    Comp->SetStaticMesh(Mesh);
    Comp->SetRelativeLocation(Location);
    Comp->SetRelativeScale3D(Scale);
    // 冰面只是装饰：不挡主角、不挡鼠标射线、不投影
    Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Comp->SetCastShadow(false);

    UMaterialInterface* IceMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_XiaomaIce.M_XiaomaIce"));
    if (IceMat && Colour == IceBlue)
    {
        Comp->SetMaterial(0, IceMat);
    }
    else if (UMaterialInterface* BaseMat = XiaomaMaterials::LoadStylizedBase())
    {
        UMaterialInstanceDynamic* Mat = UMaterialInstanceDynamic::Create(BaseMat, this);
        Mat->SetVectorParameterValue(TEXT("Color"), FLinearColor(Colour));
        Mat->SetScalarParameterValue(TEXT("RoughnessBase"), 0.66f);
        Mat->SetScalarParameterValue(TEXT("SpecularBase"), 0.24f);
        Comp->SetMaterial(0, Mat);
    }
    Comp->RegisterComponent();
    AddInstanceComponent(Comp);
    Parts.Add(Comp);
    return Comp;
}

bool AXiaomaIceField::HasIceAt(const TArray<FIntPoint>& Cells, FIntPoint Cell) const
{
    return Cells.Contains(Cell);
}

void AXiaomaIceField::SetupIce(const TArray<FIntPoint>& Cells, const AXiaomaBoardActor* InBoard)
{
    if (!InBoard || Cells.Num() == 0)
    {
        return;
    }
    UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (!Cylinder || !Cube)
    {
        return;
    }

    // 整块冰跟着棋盘走，这样每格的位置直接用相对坐标算，不必再逐格减世界原点
    SetActorLocation(InBoard->GetActorLocation());

    for (const FIntPoint& Cell : Cells)
    {
        const FVector Center = InBoard->GetCellWorldLocation(Cell) - GetActorLocation()
            + FVector(0.f, 0.f, IceCenterZ);

        // 主冰面：略小于一格的圆盘，四角露出地板，读得出"这是一块冰"而不是新地板
        AddPart(TEXT("IceDisc"), Cylinder, Center,
            FVector(0.88f, 0.88f, IceThickness / 100.f), IceBlue);
        // Two tapered frost streaks give the ice a silhouette distinct from round pickups.
        for (int32 Index = 0; Index < 2; ++Index)
        {
            UStaticMeshComponent* Streak = AddPart(TEXT("IceFrost"), Cylinder,
                Center + FVector(0.f, Index == 0 ? -11.f : 8.f, IceThickness * 0.5f + 0.2f),
                FVector(Index == 0 ? 0.38f : 0.28f, 0.042f, 0.005f), IceFrost);
            Streak->SetRelativeRotation(FRotator(0.f, 22.f, 0.f));
        }

        // 相邻冰格之间补一条细冰条，把圆盘连成一条完整的冰道
        // （列号 +1 → 世界 X -112；行号 +1 → 世界 Y -112）
        if (HasIceAt(Cells, FIntPoint(Cell.X, Cell.Y + 1)))
        {
            AddPart(TEXT("IceLinkX"), Cube, Center + FVector(-IceCellStep * 0.5f, 0.f, -0.175f),
                FVector(IceLinkLength / 100.f, 0.30f, IceLinkThickness / 100.f), IceBlue);
        }
        if (HasIceAt(Cells, FIntPoint(Cell.X + 1, Cell.Y)))
        {
            AddPart(TEXT("IceLinkY"), Cube, Center + FVector(0.f, -IceCellStep * 0.5f, -0.175f),
                FVector(0.30f, IceLinkLength / 100.f, IceLinkThickness / 100.f), IceBlue);
        }
    }
}
