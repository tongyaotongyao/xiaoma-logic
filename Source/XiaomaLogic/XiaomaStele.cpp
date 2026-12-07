#include "XiaomaStele.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

AXiaomaStele::AXiaomaStele()
{
    PrimaryActorTick.bCanEverTick = false;
    SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent = SceneRoot;

    BaseMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BaseMesh"));
    BaseMesh->SetupAttachment(SceneRoot);
    BaseMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    SlabMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SlabMesh"));
    SlabMesh->SetupAttachment(SceneRoot);
    SlabMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    MarkMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MarkMesh"));
    MarkMesh->SetupAttachment(SceneRoot);
    MarkMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AXiaomaStele::SetupStele(const FXiaomaSteleDef& InDef, const FVector& WorldLocation)
{
    Def = InDef;
    SetActorLocation(WorldLocation);

    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UMaterialInterface* BaseMaterial = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !Sphere || !BaseMaterial)
    {
        return;
    }

    BaseMesh->SetStaticMesh(Cube);
    BaseMesh->SetRelativeLocation(FVector(0.f, 0.f, 13.f));
    BaseMesh->SetRelativeScale3D(FVector(0.50f, 0.46f, 0.16f));

    SlabMesh->SetStaticMesh(Cube);
    SlabMesh->SetRelativeLocation(FVector(0.f, 0.f, 47.f));
    SlabMesh->SetRelativeScale3D(FVector(0.15f, 0.11f, 0.52f));

    MarkMesh->SetStaticMesh(Sphere);
    MarkMesh->SetRelativeLocation(FVector(0.f, -8.f, 52.f));
    MarkMesh->SetRelativeScale3D(FVector(0.075f));

    auto SetColour = [this, BaseMaterial](UStaticMeshComponent* Component, const FColor& Colour)
    {
        UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(BaseMaterial, this);
        Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(Colour));
        Component->SetMaterial(0, Material);
    };
    SetColour(BaseMesh, FColor(92, 104, 103));
    SetColour(SlabMesh, FColor(142, 153, 148));
    SetColour(MarkMesh, FColor(246, 197, 84));
}
