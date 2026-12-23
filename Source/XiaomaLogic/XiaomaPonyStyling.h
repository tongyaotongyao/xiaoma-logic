#pragma once

#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace XiaomaPonyStyling
{
inline FVector HeadScale(int32 Colour)
{
    // Scale the head and its child expression together around the existing pivot.
    static const FVector Scales[] = {
        FVector(1.13, 1.05, 1.07), // Blue
        FVector(1.08, 1.07, 0.96), // Brown
        FVector(1.17, 0.98, 1.04), // Pink
        FVector(1.03, 1.10, 1.04), // Red
        FVector(1.15, 1.01, 1.06), // Yellow
        FVector(1.04, 1.03, 1.03), // Mint
    };
    return Scales[Colour];
}

inline void Clear(TArray<UStaticMeshComponent*>& Parts)
{
    for (UStaticMeshComponent* Part : Parts)
    {
        if (IsValid(Part))
        {
            Part->DestroyComponent();
        }
    }
    Parts.Reset();
}

// Call when assigning a split-mesh appearance, with one Parts array per pony.
// Body is the root of the pony's visuals, including the standby gait mesh.
// Locations are in local centimeters with +Y toward the nose. Sphere scale
// assumes the engine's 100 cm sphere. The pony supplies its own world scale.
inline void Apply(int32 Colour, UStaticMeshComponent* Head, UStaticMeshComponent* Body,
    UStaticMesh* Sphere, UMaterialInterface* BaseMaterial, TArray<UStaticMeshComponent*>& Parts)
{
    Clear(Parts);
    if (!Head || !Body || !Sphere || !BaseMaterial || Colour < 0 || Colour >= 6)
    {
        return;
    }

    AActor* Owner = Body->GetOwner();
    if (!Owner || Head->GetOwner() != Owner)
    {
        return;
    }

    auto Tint = [Owner, BaseMaterial](FColor ColourValue)
    {
        UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(BaseMaterial, Owner);
        Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(ColourValue));
        return Material;
    };

    auto Add = [&](USceneComponent* Parent, UMaterialInterface* Material, const FVector& Location,
        const FVector& Scale, const FRotator& Rotation = FRotator::ZeroRotator)
    {
        UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Owner);
        Part->SetupAttachment(Parent);
        Part->SetRelativeLocation(Location);
        Part->SetRelativeRotation(Rotation);
        Part->SetRelativeScale3D(Scale);
        Part->SetStaticMesh(Sphere);
        Part->SetMaterial(0, Material);
        Part->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false);
        Part->SetCastShadow(false);
        Part->PrimaryComponentTick.bCanEverTick = false;
        Part->SetVisibility(Body->IsVisible() && Parent->IsVisible());
        Part->SetHiddenInGame(Body->bHiddenInGame || Parent->bHiddenInGame);
        Owner->AddInstanceComponent(Part);
        Part->RegisterComponent();
        Parts.Add(Part);
    };

    switch (Colour)
    {
    case 1: // Brown: a pair of rounded saddle bags with brass clasps.
    {
        auto* Leather = Tint(FColor(126, 72, 50));
        auto* Brass = Tint(FColor(251, 196, 104));
        for (const float Side : {-1.f, 1.f})
        {
            Add(Body, Leather, FVector(Side * 37, -10, 85), FVector(0.12, 0.35, 0.28));
            Add(Body, Brass, FVector(Side * 47, -8, 90), FVector(0.026, 0.10, 0.09));
        }
        break;
    }
    case 2: // Pink: a horizontal bow just above the forelock.
    {
        auto* Ribbon = Tint(FColor(251, 154, 201));
        auto* Knot = Tint(FColor(255, 221, 234));
        Add(Head, Ribbon, FVector(-11, 27, 47), FVector(0.25, 0.12, 0.17), FRotator(-22, 0, 0));
        Add(Head, Ribbon, FVector(11, 27, 47), FVector(0.25, 0.12, 0.17), FRotator(22, 0, 0));
        Add(Head, Knot, FVector(0, 31, 46), FVector(0.12, 0.11, 0.13));
        break;
    }
    case 4: // Yellow: a four-petal sunburst facing forward and upward.
    {
        auto* Petal = Tint(FColor(255, 223, 121));
        auto* Center = Tint(FColor(224, 131, 43));
        const FVector Flower(0, 31, 49);
        Add(Head, Petal, Flower + FVector(-9, 0, 0), FVector(0.17, 0.10, 0.13));
        Add(Head, Petal, Flower + FVector(9, 0, 0), FVector(0.17, 0.10, 0.13));
        Add(Head, Petal, Flower + FVector(0, -5, 8), FVector(0.13, 0.13, 0.16));
        Add(Head, Petal, Flower + FVector(0, 5, -8), FVector(0.13, 0.13, 0.16));
        Add(Head, Center, Flower + FVector(0, 4, 3), FVector(0.15, 0.12, 0.14));
        break;
    }
    case 5: // Mint: a small sprout with two unequal leaves.
    {
        auto* Jade = Tint(FColor(52, 160, 112));
        auto* Leaf = Tint(FColor(148, 223, 139));
        Add(Head, Jade, FVector(-7, 17, 55), FVector(0.17, 0.11, 0.31), FRotator(37, 0, 0));
        Add(Head, Leaf, FVector(8, 22, 50), FVector(0.16, 0.10, 0.25), FRotator(-49, 0, 0));
        break;
    }
    default:
        break;
    }
}
}
