#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XiaomaFX.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;

/**
 * 轻量风格化 3D 卡通粒子爆发器（星光/烟尘/小马召唤/爱心光点），
 * 使用单个 InstancedStaticMesh 驱动，零外部 Niagara 编译依赖且打包 100% 稳定可见。
 */
UCLASS()
class XIAOMALOGIC_API AXiaomaParticleBurst : public AActor
{
    GENERATED_BODY()

public:
    AXiaomaParticleBurst();
    virtual void Tick(float DeltaSeconds) override;

    static void SpawnBurst(UWorld* World, const FVector& Origin, const FLinearColor& Color,
        int32 Count, float BaseScale, float SpeedXY, float SpeedZ, float Gravity, float Lifetime, float RimStrength = 0.85f);

    /** 主角移动脚下白色卡通小烟尘 */
    static void SpawnFootstepDust(UWorld* World, const FVector& Location);
    /** 召唤小马落地彩色星光/云雾爆发 */
    static void SpawnPonySummonFX(UWorld* World, const FVector& Location, const FLinearColor& PonyColor);
    /** 轻抚小马头顶粉金爱心光点 */
    static void SpawnHeartPetFX(UWorld* World, const FVector& Location);
    /** 宝箱金色星光粒子 */
    static void SpawnChestSparkleFX(UWorld* World, const FVector& Location);
    /** 过关彩纸喷发庆祝粒子 */
    static void SpawnConfettiCelebration(UWorld* World, const FVector& BoardCenter);

private:
    struct FParticleItem
    {
        FVector Pos;
        FVector Vel;
        FRotator Rot;
        float InitialScale = 0.1f;
    };

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> ISMC;

    UPROPERTY()
    TObjectPtr<UMaterialInstanceDynamic> BurstMaterial;

    TArray<FParticleItem> Items;
    float PeakRimStrength = 0.85f;
    float Elapsed = 0.f;
    float MaxLife = 0.7f;
    float Grav = 320.f;

    void InitBurst(const FLinearColor& Color, int32 Count, float BaseScale,
        float SpeedXY, float SpeedZ, float InGravity, float InLifetime, float RimStrength);
};
