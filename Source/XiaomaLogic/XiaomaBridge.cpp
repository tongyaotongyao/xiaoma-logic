#include "XiaomaBridge.h"
#include "XiaomaFX.h"
#include "XiaomaMaterials.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
/** 地板顶面在 z≈8；木板顶面做到 13，和冰面同高，不会把主角的脚埋进去 */
constexpr float PlankCenterZ = 10.f;
constexpr float PlankThickness = 0.06f;
constexpr float BridgeFloorZ = 8.f;
constexpr float PitZ = 8.6f;

const FColor PlankWood(197, 143, 90);
const FColor PlankTrim(149, 99, 60);
const FColor PitDark(126, 86, 64);
const FColor PitInner(69, 50, 41);
}

AXiaomaBridge::AXiaomaBridge()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent = SceneRoot;

    BridgeHeroMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BridgeHeroMesh"));
    BridgeHeroMesh->SetupAttachment(SceneRoot);
    BridgeHeroMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    BridgeHeroMesh->SetCastShadow(true);
    BridgeHeroMesh->SetVisibility(false);

    // 完好的桥：三条横板，板间留缝，远看像一座小木桥
    const TCHAR* PlankNames[] = { TEXT("PlankA"), TEXT("PlankB"), TEXT("PlankC") };
    for (const TCHAR* PlankName : PlankNames)
    {
        UStaticMeshComponent* Plank = CreateDefaultSubobject<UStaticMeshComponent>(PlankName);
        Plank->SetupAttachment(SceneRoot);
        Plank->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        PlankMeshes.Add(Plank);
    }

    // 塌陷后的坑：外圈深色 + 内圈更暗，制造一点深度的错觉（不做真凹面）
    UStaticMeshComponent* PitOuter = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PitOuter"));
    PitOuter->SetupAttachment(SceneRoot);
    PitOuter->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    PitOuter->SetCastShadow(false);
    PitMeshes.Add(PitOuter);

    UStaticMeshComponent* PitInnerComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PitInner"));
    PitInnerComp->SetupAttachment(SceneRoot);
    PitInnerComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    PitInnerComp->SetCastShadow(false);
    PitMeshes.Add(PitInnerComp);
}

void AXiaomaBridge::AddPart(const TCHAR* BaseName, UStaticMeshComponent*& OutComp, const FVector& Location,
    const FVector& Scale, const FColor& Colour, bool bCastShadow)
{
    OutComp = NewObject<UStaticMeshComponent>(this,
        MakeUniqueObjectName(this, UStaticMeshComponent::StaticClass(), FName(BaseName)));
    OutComp->SetupAttachment(SceneRoot);
    OutComp->SetRelativeLocation(Location);
    OutComp->SetRelativeScale3D(Scale);
    OutComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    OutComp->SetCastShadow(bCastShadow);

    UMaterialInterface* BaseMat = XiaomaMaterials::LoadStylizedBase();
    if (BaseMat)
    {
        UMaterialInstanceDynamic* Mat = UMaterialInstanceDynamic::Create(BaseMat, this);
        Mat->SetVectorParameterValue(TEXT("Color"), FLinearColor(Colour));
        OutComp->SetMaterial(0, Mat);
    }
    OutComp->RegisterComponent();
    AddInstanceComponent(OutComp);
}

void AXiaomaBridge::SetupBridge(const FIntPoint& InCell, const FVector& WorldLocation,
    const AXiaomaBoardActor* InBoard, bool bAlongColumns)
{
    BridgeCell = InCell;
    ApproachCell = InCell;
    bRunsAlongColumns = bAlongColumns;
    SetActorLocation(WorldLocation);

    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    if (!Cube || !Cylinder)
    {
        return;
    }

    if (UStaticMesh* BridgeAsset = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Props/WoodBridge.WoodBridge")))
    {
        if (BridgeHeroMesh)
        {
            BridgeHeroMesh->SetStaticMesh(BridgeAsset);
            const FBoxSphereBounds Bounds = BridgeAsset->GetBounds();
            const FVector Size = Bounds.BoxExtent * 2.f;
            const float WidthScale = FMath::Min(1.f, 104.f / FMath::Max(1.f, FMath::Max(Size.X, Size.Y)));
            const FVector Scale(WidthScale, WidthScale, FMath::Min(WidthScale, 12.f / FMath::Max(1.f, Size.Z)));
            const FRotator Rotation(0.f, bRunsAlongColumns ? 0.f : 90.f, 0.f);
            const FVector FootCenter(Bounds.Origin.X, Bounds.Origin.Y, Bounds.Origin.Z - Bounds.BoxExtent.Z);
            HeroBaseLocation = FVector(0.f, 0.f, BridgeFloorZ) - Rotation.RotateVector(FootCenter * Scale);
            BridgeHeroMesh->SetRelativeTransform(FTransform(Rotation, HeroBaseLocation, Scale));
            if (UMaterialInterface* Wood = XiaomaMaterials::LoadWoodBase())
            {
                const auto& Slots = BridgeAsset->GetStaticMaterials();
                for (int32 Index = 0; Index < Slots.Num(); ++Index)
                {
                    const FStaticMaterial& Slot = Slots[Index];
                    const bool bTrim = Slot.MaterialSlotName.ToString().Contains(TEXT("Trim"))
                        || (Slot.MaterialInterface && Slot.MaterialInterface->GetName().Contains(TEXT("Trim")));
                    UMaterialInstanceDynamic* Finish = UMaterialInstanceDynamic::Create(Wood, this);
                    Finish->SetVectorParameterValue(TEXT("Color"), FLinearColor(bTrim ? PlankTrim : PlankWood));
                    Finish->SetScalarParameterValue(TEXT("RoughnessBase"), 0.82f);
                    Finish->SetScalarParameterValue(TEXT("SpecularBase"), 0.16f);
                    BridgeHeroMesh->SetMaterial(Index, Finish);
                }
            }
            BridgeHeroMesh->SetVisibility(true);
        }
    }

    // 板条垂直于行进方向：桥沿列铺（东西向）时板条长边朝南北
    const bool bSlatsLongInY = bRunsAlongColumns;
    for (int32 Index = 0; Index < PlankMeshes.Num(); ++Index)
    {
        UStaticMeshComponent* Plank = PlankMeshes[Index];
        if (!Plank)
        {
            continue;
        }
        const float Offset = (Index - 1) * 30.f;
        const FVector Location = bSlatsLongInY
            ? FVector(Offset, 0.f, PlankCenterZ)
            : FVector(0.f, Offset, PlankCenterZ);
        const FVector Scale = bSlatsLongInY
            ? FVector(0.26f, 0.82f, PlankThickness)
            : FVector(0.82f, 0.26f, PlankThickness);
        Plank->SetStaticMesh(Cube);
        Plank->SetRelativeLocation(Location);
        Plank->SetRelativeScale3D(Scale);

        UMaterialInterface* BaseMat = XiaomaMaterials::LoadStylizedBase();
        if (BaseMat)
        {
            UMaterialInstanceDynamic* Mat = UMaterialInstanceDynamic::Create(BaseMat, this);
            Mat->SetVectorParameterValue(TEXT("Color"),
                FLinearColor(Index == 1 ? PlankTrim : PlankWood));
            Plank->SetMaterial(0, Mat);
        }
    }

    // 坑洞：两块贴地圆盘，外圈浅一点、内圈接近全黑
    if (PitMeshes.Num() == 2 && PitMeshes[0] && PitMeshes[1])
    {
        PitMeshes[0]->SetStaticMesh(Cylinder);
        PitMeshes[0]->SetRelativeLocation(FVector(0.f, 0.f, PitZ));
        PitMeshes[0]->SetRelativeScale3D(FVector(0.89f, 0.89f, 0.012f));
        PitMeshes[1]->SetStaticMesh(Cylinder);
        PitMeshes[1]->SetRelativeLocation(FVector(0.f, 0.f, PitZ + 0.8f));
        PitMeshes[1]->SetRelativeScale3D(FVector(0.76f, 0.76f, 0.012f));

        UMaterialInterface* BaseMat = XiaomaMaterials::LoadStylizedBase();
        if (BaseMat)
        {
            UMaterialInstanceDynamic* OuterMat = UMaterialInstanceDynamic::Create(BaseMat, this);
            OuterMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(PitDark));
            PitMeshes[0]->SetMaterial(0, OuterMat);
            UMaterialInstanceDynamic* InnerMat = UMaterialInstanceDynamic::Create(BaseMat, this);
            InnerMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(PitInner));
            PitMeshes[1]->SetMaterial(0, InnerMat);
        }
    }

    bCollapsed = false;
    bHerdsmanOn = false;
    RefreshVisuals();
}

bool AXiaomaBridge::BlocksCell(FIntPoint Cell) const
{
    return bCollapsed && Cell == BridgeCell;
}

void AXiaomaBridge::OnHerdsmanEnterCell(FIntPoint Cell)
{
    if (Cell == BridgeCell)
    {
        if (!bCollapsed && !bHerdsmanOn)
        {
            // 这一刻桥还完好：先压撤销快照，等主角离开才真塌，所以按 Z 能回来
            bHerdsmanOn = true;
            OnStepped.ExecuteIfBound(this);
        }
        return;
    }
    if (bHerdsmanOn)
    {
        bHerdsmanOn = false;
        if (!bCollapsed)
        {
            // 先广播再塌：这一刻桥还是完好的，调用方压下的快照才能把桥复原
            OnCollapsing.ExecuteIfBound(this);
            Collapse();
        }
    }
}

void AXiaomaBridge::SyncHerdsmanCell(FIntPoint Cell)
{
    // 只同步"人在不在桥上"，不触发塌陷：撤销回到桥上时桥应该还在
    bHerdsmanOn = !bCollapsed && Cell == BridgeCell;
}

void AXiaomaBridge::Collapse()
{
    if (bCollapsed)
    {
        return;
    }
    bCollapsed = true;
    bCollapsingAnim = true;
    CollapseAnimTime = 0.28f;
    SetActorTickEnabled(true);
    AXiaomaParticleBurst::SpawnBurst(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, 16.f),
        FLinearColor(0.56f, 0.36f, 0.18f), 14, 0.11f, 130.f, 160.f, 420.f, 0.45f);
    RefreshVisuals();
}

void AXiaomaBridge::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bCollapsingAnim)
    {
        SetActorTickEnabled(false);
        return;
    }
    CollapseAnimTime = FMath::Max(0.f, CollapseAnimTime - DeltaSeconds);
    const float Alpha = 1.f - (CollapseAnimTime / 0.28f);
    if (BridgeHeroMesh && BridgeHeroMesh->GetStaticMesh())
    {
        BridgeHeroMesh->SetRelativeLocation(HeroBaseLocation - FVector(0.f, 0.f, 20.f * Alpha));
        BridgeHeroMesh->SetRelativeRotation(FRotator(28.f * Alpha, bRunsAlongColumns ? 0.f : 90.f, 12.f * Alpha));
    }
    if (CollapseAnimTime <= 0.f)
    {
        bCollapsingAnim = false;
        SetActorTickEnabled(false);
        RefreshVisuals();
    }
}

void AXiaomaBridge::SaveState(TArray<uint8>& Out) const
{
    Out.Reset();
    Out.Add(bCollapsed ? 1 : 0);
}

void AXiaomaBridge::LoadState(const TArray<uint8>& In)
{
    bCollapsed = In.Num() > 0 && In[0] != 0;
    bCollapsingAnim = false;
    CollapseAnimTime = 0.f;
    bHerdsmanOn = false;
    SetActorTickEnabled(false);
    RefreshVisuals();
}

void AXiaomaBridge::RefreshVisuals()
{
    const bool bUseHero = BridgeHeroMesh && BridgeHeroMesh->GetStaticMesh() != nullptr;
    if (BridgeHeroMesh)
    {
        if (!bCollapsingAnim)
        {
            BridgeHeroMesh->SetRelativeLocation(HeroBaseLocation);
            BridgeHeroMesh->SetRelativeRotation(FRotator(0.f, bRunsAlongColumns ? 0.f : 90.f, 0.f));
        }
        BridgeHeroMesh->SetVisibility(bUseHero && (!bCollapsed || bCollapsingAnim));
    }
    for (UStaticMeshComponent* Plank : PlankMeshes)
    {
        if (Plank)
        {
            Plank->SetVisibility(!bUseHero && !bCollapsed);
        }
    }
    for (UStaticMeshComponent* Pit : PitMeshes)
    {
        if (Pit)
        {
            Pit->SetVisibility(bCollapsed);
        }
    }
}
