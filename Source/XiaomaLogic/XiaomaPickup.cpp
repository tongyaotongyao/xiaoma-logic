#include "XiaomaPickup.h"
#include "XiaomaFX.h"
#include "XiaomaMaterials.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

AXiaomaPickup::AXiaomaPickup()
{
    PrimaryActorTick.bCanEverTick = true;
    SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent = SceneRoot;

    BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyMesh"));
    BodyMesh->SetupAttachment(SceneRoot);
    BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    AccentMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AccentMesh"));
    AccentMesh->SetupAttachment(BodyMesh);
    AccentMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    GlowDiscMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GlowDiscMesh"));
    GlowDiscMesh->SetupAttachment(SceneRoot);
    GlowDiscMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GlowDiscMesh->SetCastShadow(false);
}

void AXiaomaPickup::SetupPickup(const FXiaomaItemDef& InDef, const FVector& WorldLocation)
{
    Def = InDef;
    bCollected = false;
    SetActorLocation(WorldLocation);
    SetActorHiddenInGame(false);

    UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
    UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    UMaterialInterface* BaseMat = XiaomaMaterials::LoadStylizedBase();

    if (!Sphere || !BaseMat)
    {
        return;
    }

    UMaterialInstanceDynamic* BodyMat = UMaterialInstanceDynamic::Create(BaseMat, this);
    UMaterialInstanceDynamic* AccentMat = UMaterialInstanceDynamic::Create(BaseMat, this);

    BaseHoverZ = 24.f;
    HoverOffset = FVector2D::ZeroVector;
    AccentMesh->SetVisibility(true);
    BodyMesh->EmptyOverrideMaterials();
    BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, BaseHoverZ));
    BodyMesh->SetRelativeRotation(FRotator::ZeroRotator);

    auto PlaceModel = [&](UStaticMesh* Mesh, float LongestSide, FRotator Rotation)
    {
        const FBox Bounds = Mesh->GetBounds().GetBox().TransformBy(FTransform(Rotation));
        const float Scale = LongestSide / FMath::Max(1.f, Bounds.GetSize().GetMax());
        const FVector Center = Bounds.GetCenter() * Scale;
        HoverOffset = FVector2D(-Center.X, -Center.Y);
        BaseHoverZ = 13.f - Bounds.Min.Z * Scale;
        BodyMesh->SetStaticMesh(Mesh);
        BodyMesh->SetRelativeRotation(Rotation);
        BodyMesh->SetRelativeScale3D(FVector(Scale));
        BodyMesh->SetRelativeLocation(FVector(HoverOffset, BaseHoverZ));
        AccentMesh->SetVisibility(false);
    };

    auto Recolour = [&](UStaticMesh* Model, const TCHAR* SlotHint, FColor Colour)
    {
        for (int32 Index = 0; Index < Model->GetStaticMaterials().Num(); ++Index)
        {
            const FStaticMaterial& Slot = Model->GetStaticMaterials()[Index];
            if (Slot.MaterialSlotName.ToString().Contains(SlotHint)
                || (Slot.MaterialInterface && Slot.MaterialInterface->GetName().Contains(SlotHint)))
            {
                UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(BaseMat, this);
                Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(Colour));
                Material->SetScalarParameterValue(TEXT("RoughnessBase"), 0.66f);
                Material->SetScalarParameterValue(TEXT("SpecularBase"), 0.22f);
                BodyMesh->SetMaterial(Index, Material);
            }
        }
    };

    // 统一配置底部柔和径向微光圈，按道具类型着色，提升俯视清晰度
    auto SetupGlowDisc = [this](const FLinearColor& GlowColor, float DiscScale, float Opacity)
    {
        if (!GlowDiscMesh) return;
        UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
        UMaterialInterface* GlowBase = LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/Materials/M_XiaomaPickupGlow.M_XiaomaPickupGlow"));
        if (Plane && GlowBase)
        {
            GlowDiscMesh->SetStaticMesh(Plane);
            GlowDiscMesh->SetRelativeLocation(FVector(0.f, 0.f, 9.8f));
            GlowDiscMesh->SetRelativeScale3D(FVector(DiscScale, DiscScale, 1.f));
            UMaterialInstanceDynamic* GlowMat = UMaterialInstanceDynamic::Create(GlowBase, this);
            GlowMat->SetVectorParameterValue(TEXT("Color"), GlowColor);
            GlowMat->SetScalarParameterValue(TEXT("Opacity"), Opacity);
            GlowDiscMesh->SetMaterial(0, GlowMat);
            GlowDiscMesh->SetVisibility(true);
        }
    };

    if (Def.Type == EXiaomaItemType::Apple)
    {
        SetupGlowDisc(FLinearColor(0.88f, 0.36f, 0.25f), 0.46f, 0.24f);
        if (UStaticMesh* AppleMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Props/Apple.Apple")))
        {
            PlaceModel(AppleMesh, 35.f, FRotator(9.f, 0.f, 0.f));
            Recolour(AppleMesh, TEXT("AppleBody"), FColor(221, 104, 93));
            Recolour(AppleMesh, TEXT("AppleLeaf"), FColor(111, 148, 75));
            return;
        }
        BodyMesh->SetStaticMesh(Sphere);
        BodyMesh->SetRelativeScale3D(FVector(0.28f, 0.28f, 0.26f));
        BodyMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(FColor(225, 62, 62)));

        AccentMesh->SetStaticMesh(Cylinder ? Cylinder : Sphere);
        AccentMesh->SetRelativeLocation(FVector(0.f, 0.f, 52.f));
        AccentMesh->SetRelativeScale3D(FVector(0.18f, 0.18f, 0.35f));
        AccentMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(FColor(78, 165, 84)));
    }
    else if (Def.Type == EXiaomaItemType::Carrot)
    {
        SetupGlowDisc(FLinearColor(0.94f, 0.66f, 0.30f), 0.50f, 0.24f);
        if (UStaticMesh* CarrotMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Quaternius/Props/Carrot.Carrot")))
        {
            PlaceModel(CarrotMesh, 42.f, FRotator(42.f, 0.f, 12.f));
            return;
        }
        BodyMesh->SetStaticMesh(Cone ? Cone : Sphere);
        BodyMesh->SetRelativeScale3D(FVector(0.18f, 0.18f, 0.38f));
        BodyMesh->SetRelativeRotation(FRotator(135.f, 0.f, 0.f));
        BodyMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(FColor(246, 134, 42)));

        AccentMesh->SetStaticMesh(Cylinder ? Cylinder : Sphere);
        AccentMesh->SetRelativeLocation(FVector(0.f, 0.f, -55.f));
        AccentMesh->SetRelativeScale3D(FVector(0.35f, 0.35f, 0.28f));
        AccentMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(FColor(84, 185, 88)));
    }
    else if (Def.Type == EXiaomaItemType::Clover)
    {
        SetupGlowDisc(FLinearColor(0.36f, 0.73f, 0.39f), 0.48f, 0.25f);
        if (UStaticMesh* CloverMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Props/Clover3D.Clover3D")))
        {
            PlaceModel(CloverMesh, 40.f, FRotator(14.f, 0.f, 0.f));
            Recolour(CloverMesh, TEXT("CloverJade"), FColor(102, 181, 119));
            Recolour(CloverMesh, TEXT("CloverStem"), FColor(70, 133, 77));
            return;
        }
        if (UStaticMesh* CloverMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Quaternius/Nature/Clover_1.Clover_1")))
        {
            PlaceModel(CloverMesh, 38.f, FRotator::ZeroRotator);
            return;
        }
        BodyMesh->SetStaticMesh(Cylinder ? Cylinder : Sphere);
        BodyMesh->SetRelativeScale3D(FVector(0.28f, 0.28f, 0.08f));
        BodyMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(FColor(76, 198, 114)));

        AccentMesh->SetStaticMesh(Sphere);
        AccentMesh->SetRelativeLocation(FVector(0.f, 0.f, 65.f));
        AccentMesh->SetRelativeScale3D(FVector(0.36f, 0.36f, 0.9f));
        AccentMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(FColor(152, 240, 165)));
    }
    else
    {
        SetupGlowDisc(FLinearColor(0.96f, 0.80f, 0.43f), 0.48f, 0.26f);
        if (UStaticMesh* StarMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Props/HintStar.HintStar")))
        {
            PlaceModel(StarMesh, 35.f, FRotator(11.f, 0.f, 0.f));
            Recolour(StarMesh, TEXT("HintStarGold"), FColor(247, 205, 115));
            return;
        }
        BodyMesh->SetStaticMesh(Sphere);
        BodyMesh->SetRelativeScale3D(FVector(0.24f));
        BodyMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(FColor(255, 215, 70)));

        AccentMesh->SetStaticMesh(Sphere);
        AccentMesh->SetRelativeLocation(FVector::ZeroVector);
        AccentMesh->SetRelativeScale3D(FVector(0.5f));
        AccentMat->SetVectorParameterValue(TEXT("Color"), FLinearColor::White);
    }

    BodyMesh->SetMaterial(0, BodyMat);
    AccentMesh->SetMaterial(0, AccentMat);
}

void AXiaomaPickup::SetCollected(bool bInCollected)
{
    bCollected = bInCollected;
    SetActorHiddenInGame(bCollected);
    SetActorTickEnabled(!bCollected);
}

void AXiaomaPickup::OnHerdsmanEnterCell(FIntPoint Cell)
{
    if (!bCollected && !bCollecting && Cell == Def.Cell)
    {
        FLinearColor SparkColor(1.0f, 0.85f, 0.25f);
        if (Def.Type == EXiaomaItemType::Apple) SparkColor = FLinearColor(0.95f, 0.25f, 0.25f);
        else if (Def.Type == EXiaomaItemType::Carrot) SparkColor = FLinearColor(0.98f, 0.55f, 0.16f);
        else if (Def.Type == EXiaomaItemType::Clover) SparkColor = FLinearColor(0.30f, 0.86f, 0.45f);
        AXiaomaParticleBurst::SpawnBurst(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, BaseHoverZ + 12.f),
            SparkColor, 16, 0.10f, 145.f, 180.f, 360.f, 0.48f);

        // 先通知、后置位：GameMode 在回调里拍撤销快照，快照必须记成“还没捡”。
        // 反过来做的话，撤销会把奖励退回去、道具却已经消失，等于白吃一件道具。
        bCollecting = true;
        OnCollected.ExecuteIfBound(Def.Type, Def.Cell);
        bCollecting = false;
        SetCollected(true);
    }
}

void AXiaomaPickup::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bCollected)
    {
        return;
    }
    ElapsedTime += DeltaSeconds;
    const float BobZ = BaseHoverZ + 3.f * FMath::Sin(ElapsedTime * 2.7f);
    BodyMesh->SetRelativeLocation(FVector(HoverOffset, BobZ));
    AddActorLocalRotation(FRotator(0.f, 43.f * DeltaSeconds, 0.f));
}
