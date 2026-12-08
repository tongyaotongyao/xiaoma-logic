#include "XiaomaFX.h"
#include "XiaomaMaterials.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RandomStream.h"

AXiaomaParticleBurst::AXiaomaParticleBurst()
{
    PrimaryActorTick.bCanEverTick = true;
    USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent = Root;
}

void AXiaomaParticleBurst::InitBurst(const FLinearColor& Color, int32 Count, float BaseScale,
    float SpeedXY, float SpeedZ, float InGravity, float InLifetime)
{
    UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UMaterialInterface* BaseMat = XiaomaMaterials::LoadStylizedBase();
    if (!Sphere || !BaseMat)
    {
        Destroy();
        return;
    }

    ISMC = NewObject<UInstancedStaticMeshComponent>(this);
    ISMC->SetStaticMesh(Sphere);
    ISMC->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ISMC->SetCastShadow(false);
    ISMC->SetupAttachment(RootComponent);
    ISMC->RegisterComponent();
    AddInstanceComponent(ISMC);

    UMaterialInstanceDynamic* Mat = UMaterialInstanceDynamic::Create(BaseMat, this);
    Mat->SetVectorParameterValue(TEXT("Color"), Color);
    Mat->SetScalarParameterValue(TEXT("RimStrength"), 0.85f);
    Mat->SetScalarParameterValue(TEXT("RoughnessBase"), 0.55f);
    ISMC->SetMaterial(0, Mat);

    MaxLife = FMath::Max(0.15f, InLifetime);
    Grav = InGravity;

    FRandomStream Rng(FMath::Rand());
    Items.SetNum(Count);
    for (int32 i = 0; i < Count; ++i)
    {
        const float Angle = (static_cast<float>(i) / FMath::Max(1, Count)) * 2.f * PI + Rng.FRandRange(-0.25f, 0.25f);
        const float Spd = Rng.FRandRange(0.55f, 1.15f) * SpeedXY;
        FParticleItem& It = Items[i];
        It.Pos = FVector(Rng.FRandRange(-10.f, 10.f), Rng.FRandRange(-10.f, 10.f), Rng.FRandRange(0.f, 12.f));
        It.Vel = FVector(FMath::Cos(Angle) * Spd, FMath::Sin(Angle) * Spd, Rng.FRandRange(0.6f, 1.25f) * SpeedZ);
        It.Rot = FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f);
        It.InitialScale = BaseScale * Rng.FRandRange(0.75f, 1.25f);
        ISMC->AddInstance(FTransform(It.Rot, It.Pos, FVector(It.InitialScale)));
    }
}

void AXiaomaParticleBurst::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Elapsed += DeltaSeconds;
    if (Elapsed >= MaxLife || !ISMC)
    {
        Destroy();
        return;
    }

    const float Alpha = Elapsed / MaxLife;
    const float ScaleCurve = FMath::Sin(FMath::Min(1.f, Alpha * 2.5f) * PI * 0.5f) * (1.f - Alpha * Alpha);
    TArray<FTransform> Updated;
    Updated.SetNumUninitialized(Items.Num());
    for (int32 i = 0; i < Items.Num(); ++i)
    {
        FParticleItem& It = Items[i];
        It.Vel.Z -= Grav * DeltaSeconds;
        It.Pos += It.Vel * DeltaSeconds;
        const float S = FMath::Max(0.005f, It.InitialScale * ScaleCurve);
        Updated[i] = FTransform(It.Rot, It.Pos, FVector(S));
    }
    ISMC->BatchUpdateInstancesTransforms(0, Updated, false, true, false);
}

void AXiaomaParticleBurst::SpawnBurst(UWorld* World, const FVector& Origin, const FLinearColor& Color,
    int32 Count, float BaseScale, float SpeedXY, float SpeedZ, float Gravity, float Lifetime)
{
    if (!World)
    {
        return;
    }
    if (AXiaomaParticleBurst* Burst = World->SpawnActor<AXiaomaParticleBurst>(Origin, FRotator::ZeroRotator))
    {
        Burst->InitBurst(Color, Count, BaseScale, SpeedXY, SpeedZ, Gravity, Lifetime);
    }
}

void AXiaomaParticleBurst::SpawnFootstepDust(UWorld* World, const FVector& Location)
{
    SpawnBurst(World, Location + FVector(0.f, 0.f, 8.f), FLinearColor(0.95f, 0.94f, 0.88f),
        4, 0.08f, 38.f, 45.f, 80.f, 0.42f);
}

void AXiaomaParticleBurst::SpawnPonySummonFX(UWorld* World, const FVector& Location, const FLinearColor& PonyColor)
{
    const FLinearColor Bright = FMath::Lerp(PonyColor, FLinearColor::White, 0.32f);
    SpawnBurst(World, Location + FVector(0.f, 0.f, 24.f), Bright,
        14, 0.14f, 130.f, 190.f, 340.f, 0.72f);
}

void AXiaomaParticleBurst::SpawnHeartPetFX(UWorld* World, const FVector& Location)
{
    SpawnBurst(World, Location + FVector(0.f, 0.f, 45.f), FLinearColor(1.0f, 0.48f, 0.65f),
        10, 0.12f, 75.f, 165.f, 120.f, 0.78f);
}

void AXiaomaParticleBurst::SpawnChestSparkleFX(UWorld* World, const FVector& Location)
{
    SpawnBurst(World, Location + FVector(0.f, 0.f, 35.f), FLinearColor(1.0f, 0.84f, 0.28f),
        12, 0.11f, 95.f, 185.f, 220.f, 0.75f);
}

void AXiaomaParticleBurst::SpawnConfettiCelebration(UWorld* World, const FVector& BoardCenter)
{
    if (!World)
    {
        return;
    }
    const FLinearColor Colors[6] = {
        FLinearColor(0.32f, 0.65f, 0.96f),
        FLinearColor(0.96f, 0.55f, 0.72f),
        FLinearColor(0.98f, 0.84f, 0.28f),
        FLinearColor(0.42f, 0.85f, 0.62f),
        FLinearColor(0.98f, 0.62f, 0.34f),
        FLinearColor(0.76f, 0.56f, 0.95f),
    };
    for (int32 i = 0; i < 6; ++i)
    {
        const FVector Offset(FMath::Cos(i * 1.05f) * 140.f, FMath::Sin(i * 1.05f) * 140.f, 35.f);
        SpawnBurst(World, BoardCenter + Offset, Colors[i], 14, 0.15f, 240.f, 380.f, 260.f, 1.35f);
    }
}
