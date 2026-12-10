#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XiaomaMeadowDresser.generated.h"

class UInstancedStaticMeshComponent;

/**
 * 使用 InstancedStaticMesh 高效铺设棋盘四周茂密草坪、三叶草群、蕨类、花簇与泥土小路石板，
 * 并通过轻量波浪风动让周围花草随风自然摇曳。
 */
UCLASS()
class XIAOMALOGIC_API AXiaomaMeadowDresser : public AActor
{
    GENERATED_BODY()

public:
    AXiaomaMeadowDresser();
    virtual void Tick(float DeltaSeconds) override;
    void ApplyQualityPreset(int32 Preset);
    /** 切换春日粉白花瓣（false，默认）与秋日金黄落叶（true）变体 */
    void SetUseAutumnLeaves(bool bAutumn);

protected:
    virtual void BeginPlay() override;

private:
    struct FWindGroup
    {
        UPROPERTY()
        TObjectPtr<UInstancedStaticMeshComponent> ISMC = nullptr;
        TArray<FTransform> BaseTransforms;
        float AmplitudeDeg = 3.2f;
    };

    struct FButterfly
    {
        UPROPERTY()
        TObjectPtr<UStaticMeshComponent> BodyMesh = nullptr;
        UPROPERTY()
        TObjectPtr<UStaticMeshComponent> LeftWing = nullptr;
        UPROPERTY()
        TObjectPtr<UStaticMeshComponent> RightWing = nullptr;
        FVector Center;
        float RadiusX = 320.f;
        float RadiusY = 260.f;
        float BaseZ = 120.f;
        float Speed = 0.45f;
        float Phase = 0.f;
        float WingScale = 0.36f;
    };

    struct FFallingPetal
    {
        FVector SpawnOrigin;
        float FallSpeed = 48.f;
        float DriftX = 18.f;
        float DriftY = -14.f;
        float SwirlRadius = 26.f;
        float SwirlSpeed = 1.6f;
        float Phase = 0.f;
        float BaseScale = 0.44f;
        float CycleHeight = 420.f;
    };

    TArray<FWindGroup> WindGroups;
    TArray<FTransform> PollenBases;
    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> PollenISMC;
    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> PetalISMC;
    TArray<FFallingPetal> FallingPetals;
    int32 ActivePetalCount = 40;
    bool bUseAutumnLeaves = false;
    TArray<FButterfly> Butterflies;
    float WindAccum = 0.f;

    void PopulateMeadow();
};
