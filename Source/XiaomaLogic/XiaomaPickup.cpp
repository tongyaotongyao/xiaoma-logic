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

    BaseHoverZ = 28.f;
    BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, BaseHoverZ));
    BodyMesh->SetRelativeRotation(FRotator::ZeroRotator);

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
            GlowDiscMesh->SetRelativeLocation(FVector(0.f, 0.f, 1.8f));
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
        SetupGlowDisc(FLinearColor(0.95f, 0.28f, 0.22f, 1.f), 0.72f, 0.52f);
        if (UStaticMesh* AppleMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Props/Apple.Apple")))
        {
            // 苹果放大约 20%（0.65 -> 0.78），圆润红苹果配暖红底光圈
            BaseHoverZ = 15.f;
            BodyMesh->SetStaticMesh(AppleMesh);
            BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, BaseHoverZ));
            BodyMesh->SetRelativeScale3D(FVector(0.78f));
            AccentMesh->SetVisibility(false);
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
        SetupGlowDisc(FLinearColor(0.98f, 0.56f, 0.16f, 1.f), 0.74f, 0.54f);
        if (UStaticMesh* CarrotMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Quaternius/Props/Carrot.Carrot")))
        {
            // 改为 45° 斜向悬浮姿态 + 适度放大，解决俯视像细针的问题
            BaseHoverZ = 28.f;
            BodyMesh->SetStaticMesh(CarrotMesh);
            BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, BaseHoverZ));
            BodyMesh->SetRelativeRotation(FRotator(45.f, 0.f, 18.f));
            BodyMesh->SetRelativeScale3D(FVector(1.55f));
            AccentMesh->SetVisibility(false);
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
        SetupGlowDisc(FLinearColor(0.18f, 0.86f, 0.42f, 1.f), 0.76f, 0.58f);
        if (UStaticMesh* CloverMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Props/Clover3D.Clover3D")))
        {
            // 饱满四瓣心形立体翡翠四叶草，按包围盒归一化到 50cm 宽
            const FBoxSphereBounds Bounds = CloverMesh->GetBounds();
            const float RawW = FMath::Max(1.f, FMath::Max(Bounds.BoxExtent.X, Bounds.BoxExtent.Y) * 2.f);
            const float Scale = 50.f / RawW;
            BaseHoverZ = 18.f;
            BodyMesh->SetStaticMesh(CloverMesh);
            BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, BaseHoverZ));
            BodyMesh->SetRelativeRotation(FRotator(16.f, 0.f, 0.f));
            BodyMesh->SetRelativeScale3D(FVector(Scale));
            AccentMesh->SetVisibility(false);
            return;
        }
        if (UStaticMesh* CloverMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Quaternius/Nature/Clover_1.Clover_1")))
        {
            BaseHoverZ = 14.f;
            BodyMesh->SetStaticMesh(CloverMesh);
            BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, BaseHoverZ));
            BodyMesh->SetRelativeScale3D(FVector(0.60f));
            AccentMesh->SetVisibility(false);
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
        SetupGlowDisc(FLinearColor(1.0f, 0.84f, 0.28f, 1.f), 0.76f, 0.56f);
        if (UStaticMesh* StarMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Props/HintStar.HintStar")))
        {
            BaseHoverZ = 20.f;
            BodyMesh->SetStaticMesh(StarMesh);
            BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, BaseHoverZ));
            BodyMesh->SetRelativeScale3D(FVector(0.88f));
            AccentMesh->SetVisibility(false);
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
    const float BobZ = BaseHoverZ + 5.f * FMath::Sin(ElapsedTime * 3.2f);
    BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, BobZ));
    AddActorLocalRotation(FRotator(0.f, 75.f * DeltaSeconds, 0.f));
}
