#include "XiaomaStele.h"

#include "XiaomaMaterials.h"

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
        Loc.Z = BaseMarkerZ + FMath::Sin(HoverPhase) * 2.f;
        MarkerMesh->SetRelativeLocation(Loc);

        FRotator Rot = MarkerMesh->GetRelativeRotation();
        Rot.Yaw = FMath::Fmod(Rot.Yaw + DeltaTime * 34.f, 360.f);
        MarkerMesh->SetRelativeRotation(Rot);
    }
}

void AXiaomaStele::SetupStele(const FXiaomaSteleDef& InDef, const FVector& WorldLocation)
{
    Def = InDef;
    bHasBeenRead = false;
    HoverPhase = static_cast<float>((InDef.Cell.X * 7 + InDef.Cell.Y * 13) % 10) * 0.6f;
    SetActorLocation(WorldLocation);

    for (UStaticMeshComponent* Part : PlaqueParts)
    {
        Part->DestroyComponent();
    }
    PlaqueParts.Reset();

    UStaticMesh* Rounded = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Board/Tile.Tile"));
    if (!Rounded)
    {
        Rounded = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    }
    UMaterialInterface* Base = XiaomaMaterials::LoadStylizedBase();
    if (!Rounded || !Base)
    {
        return;
    }

    const FBoxSphereBounds Bounds = Rounded->GetBounds();
    const FVector SourceSize = (Bounds.BoxExtent * 2.f).ComponentMax(FVector(0.1f));
    auto MakeFinish = [this, Base](FColor Colour, float Roughness = 0.82f)
    {
        UMaterialInstanceDynamic* Finish = UMaterialInstanceDynamic::Create(Base, this);
        Finish->SetVectorParameterValue(TEXT("Color"), FLinearColor(Colour));
        Finish->SetScalarParameterValue(TEXT("RoughnessBase"), Roughness);
        Finish->SetScalarParameterValue(TEXT("SpecularBase"), 0.18f);
        return Finish;
    };
    auto FitPart = [&](UStaticMeshComponent* Part, FVector Center, FVector Size, UMaterialInterface* Finish,
        FRotator Rotation = FRotator::ZeroRotator)
    {
        const FVector Scale = Size / SourceSize;
        Part->SetStaticMesh(Rounded);
        Part->SetRelativeTransform(FTransform(Rotation,
            Center - Rotation.RotateVector(Bounds.Origin * Scale), Scale));
        Part->SetMaterial(0, Finish);
    };
    auto AddPart = [&](FVector Center, FVector Size, UMaterialInterface* Finish,
        FRotator Rotation = FRotator::ZeroRotator)
    {
        UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
        Part->SetupAttachment(SceneRoot);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        FitPart(Part, Center, Size, Finish, Rotation);
        AddInstanceComponent(Part);
        Part->RegisterComponent();
        PlaqueParts.Add(Part);
    };

    constexpr float FloorTop = 8.f;
    constexpr float RearOffset = 22.f;
    UMaterialInterface* Stone = MakeFinish(FColor(167, 150, 119));
    UMaterialInterface* Wood = MakeFinish(FColor(151, 103, 66));
    UMaterialInterface* Maple = MakeFinish(FColor(209, 159, 99));
    UMaterialInterface* Parchment = MakeFinish(FColor(244, 223, 173));
    UMaterialInterface* InscriptionMaterial = MakeFinish(FColor(124, 103, 65));

    FitPart(StandMesh, FVector(0.f, RearOffset, FloorTop + 3.f), FVector(38.f, 24.f, 6.f), Stone);
    for (float Side : {-1.f, 1.f})
    {
        AddPart(FVector(Side * 12.f, RearOffset, 25.f), FVector(7.f, 9.f, 25.f), Wood);
    }

    const FRotator Slant(0.f, 0.f, -29.f);
    const FVector PlaqueCenter(0.f, RearOffset, 39.f);
    AddPart(PlaqueCenter, FVector(48.f, 32.f, 5.f), Maple, Slant);
    AddPart(PlaqueCenter + Slant.RotateVector(FVector(0.f, 0.f, 2.9f)),
        FVector(40.f, 25.f, 1.5f), Parchment, Slant);
    for (int32 Line = 0; Line < 3; ++Line)
    {
        AddPart(PlaqueCenter + Slant.RotateVector(FVector(Line == 2 ? -5.f : 0.f, 5.f - Line * 5.f, 3.9f)),
            FVector(Line == 2 ? 18.f : 28.f, 1.5f, 0.55f), InscriptionMaterial, Slant);
    }

    UStaticMesh* Star = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Props/HintStar.HintStar"));
    if (!Star)
    {
        Star = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    }
    if (Star)
    {
        const FBoxSphereBounds MarkerBounds = Star->GetBounds();
        const float Scale = 7.5f / FMath::Max(1.f, MarkerBounds.BoxExtent.GetMax());
        BaseMarkerZ = 63.f - MarkerBounds.Origin.Z * Scale;
        MarkerMesh->SetStaticMesh(Star);
        MarkerMesh->SetRelativeTransform(FTransform(FRotator::ZeroRotator,
            FVector(0.f, RearOffset, BaseMarkerZ), FVector(Scale)));
        MarkerMesh->SetMaterial(0, MakeFinish(FColor(249, 208, 119), 0.60f));
        MarkerMesh->SetCastShadow(false);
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
            const float OldScale = MarkerMesh->GetRelativeScale3D().Z;
            const float NewScale = OldScale * 0.65f;
            if (const UStaticMesh* Mesh = MarkerMesh->GetStaticMesh())
            {
                BaseMarkerZ += Mesh->GetBounds().Origin.Z * (OldScale - NewScale);
                FVector Location = MarkerMesh->GetRelativeLocation();
                Location.Z = BaseMarkerZ + FMath::Sin(HoverPhase) * 2.f;
                MarkerMesh->SetRelativeLocation(Location);
            }
            MarkerMesh->SetRelativeScale3D(FVector(NewScale));
        }
    }
    return true;
}
