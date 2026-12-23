#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XiaomaPuzzle.h"
#include "XiaomaBoardActor.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UPrimitiveComponent;
class UStaticMesh;
class UMaterialInterface;
class UPoseableMeshComponent;
class USkeletalMesh;

UCLASS()
class XIAOMALOGIC_API AXiaomaBoardActor : public AActor
{
    GENERATED_BODY()

public:
    AXiaomaBoardActor();
    void BuildBoard(const FXiaomaLevel& Level);
    void RefreshBoard(const FXiaomaLevel& Level, const TArray<uint8>& Cells, bool bAnimate = false,
        int32 AnimatedCell = INDEX_NONE, float CastWindup = -1.f);
    int32 FindCell(const UPrimitiveComponent* Component) const;

    /** 根据点击组件查找是哪一匹小马（0~5），未命中返回 INDEX_NONE */
    int32 FindPonyColour(const UPrimitiveComponent* Component) const;

    /** 设置当前主角所在格高亮 */
    void SetHighlightedCell(int32 Index);

    /** 触发某色待命小马摇头拒绝动画 */
    void RejectStandbyPony(int32 ColourIndex);
    bool RequestRestingPonyExit(int32 ColourIndex);

    /** 触发某色小马被轻抚后的欢呼跳跃 */
    void PetPony(int32 ColourIndex);

    /** 获取指定格子的世界坐标（供机关和道具定位） */
    FVector GetCellWorldLocation(FIntPoint Cell) const;
    bool TryGetSettledCellSurfaceZ(int32 Index, float& SurfaceZ) const;

    void Celebrate();
    void StartIntroSequence();
    void SkipIntroSequence();
    bool IsIntroPlaying() const { return bIntroPlaying; }
    void FlashCell(int32 Index, bool bError);
    virtual void Tick(float DeltaSeconds) override;

private:
    FVector GetStandbyLocation(int32 ColourIndex) const;
    void UpdatePasturePony(int32 Colour, float DeltaSeconds);
    void BuildPastureProps(UStaticMesh* Cube, UMaterialInterface* BaseMaterial);
    void AddPonyGait(int32 Colour, USkeletalMesh* Mesh);
    void PosePonyLegs(int32 Colour, const FVector (&Hooves)[4], float Blend = 1.f);
    void PosePonyJump(int32 Colour, float Tuck, float Push, float Blend = 1.f);

    struct FPonyLeg
    {
        int32 Bone = INDEX_NONE;
        FTransform Rest;
        FTransform Parent;
        FVector Hoof;
    };

    struct FPonyGait
    {
        FPonyLeg Legs[4];
        FVector Offsets[4] = {};
        bool bAtRest = true;
    };
    TArray<FPonyGait> PonyGaits;

    UPROPERTY()
    TArray<TObjectPtr<UPoseableMeshComponent>> PonyGaitMeshes;

    struct FPasturePony
    {
        float Elapsed = 0.f;
        FVector GroundPosition = FVector::ZeroVector;
        FRotator Facing = FRotator::ZeroRotator;
        float LandingRest = 0.f;
        FVector ExitStart = FVector::ZeroVector;
        float ExitStartYaw = 0.f;
        float ExitElapsed = 0.f;
        float ExitDuration = 0.f;
    };
    TArray<FPasturePony> PasturePonies;
    void SetPonyAppearance(UStaticMeshComponent* Pony, int32 Colour);
    void SetPonyExpression(UStaticMeshComponent* Pony, int32 Expression, FRotator HeadRotation);
    void PosePonyHop(UStaticMeshComponent* Pony, const FVector& Rest, float Phase, float Height, const FRotator& RestRotation, bool bStandby = false);
    void UpdatePonyFlight(int32 Colour, float DeltaSeconds);

    struct FPonyAppearance
    {
        UStaticMesh* Body = nullptr;
        UStaticMesh* Head = nullptr;
    };

    struct FPonyFace
    {
        UStaticMeshComponent* Head = nullptr;
        UStaticMeshComponent* Expression = nullptr;
        int32 StyleColour = INDEX_NONE;
        TArray<UStaticMeshComponent*> StyleParts;
    };

    struct FPonyFlight
    {
        int32 TargetCell = INDEX_NONE;
        float Elapsed = -1.f;
        float CastWindup = 0.f;
        float CloudRemaining = 0.f;
        FVector CloudReleaseScale = FVector::OneVector;
        bool bStandbyVisible = true;
        bool bSkipBoarding = false;
        FVector Start = FVector::ZeroVector;
        FVector End = FVector::ZeroVector;
        FVector BoardingDirection = FVector::ZeroVector;
        float DockDistance = 0.f;
        float BoardingElapsed = 0.f;
        FVector RideStart = FVector::ZeroVector;
        float RideStartHeight = 0.f;
        FRotator RideCloudRotation = FRotator::ZeroRotator;
        FRotator RidePonyRotation = FRotator::ZeroRotator;
        FRotator RideHeadRotation = FRotator::ZeroRotator;
        FVector RideHooves[4] = {};
        float StartYaw = 0.f;
        float StartScale = 1.f;
    };

    TArray<FPonyAppearance> PonyAppearances;
    TMap<UStaticMeshComponent*, FPonyFace> PonyFaces;
    UPROPERTY()
    TArray<TObjectPtr<UStaticMesh>> ExpressionMeshes;
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> Clouds;
    TArray<FPonyFlight> PonyFlights;
    TArray<float> LandingTime;

    UPROPERTY()
    TObjectPtr<USceneComponent> SceneRoot;

    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> Tiles;

    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> Ponies;

    /** 上侧待命区的 6 匹小马（按色区 0~5 排列） */
    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> StandbyPonies;

    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> MarkStrokesA;

    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> MarkStrokesB;

    UPROPERTY()
    TArray<TObjectPtr<UMaterialInstanceDynamic>> TileMaterials;

    UPROPERTY()
    TObjectPtr<UMaterialInstanceDynamic> MarkMaterial;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> PonyStyleMaterial;

    UPROPERTY()
    TObjectPtr<UStaticMesh> FallbackPonyMesh;

    TArray<float> HopTime;
    TArray<FVector> PonyRestPositions;
    TArray<FLinearColor> TileColours;
    TArray<int32> RegionAtCell;

    TArray<float> StandbyRejectTime;
    TArray<float> StandbyHopTime;
    TArray<float> TileBaseZ;
    float GetSettledTileZ(int32 Index) const;
    TArray<float> TileBounceTime;
    TArray<float> MarkPopTime;

    int32 HighlightedCell = INDEX_NONE;
    int32 FlashIndex = INDEX_NONE;
    float FlashRemaining = 0.f;
    FLinearColor FlashColour;
    bool bIntroPlaying = false;
    float IntroElapsed = 0.f;
};
