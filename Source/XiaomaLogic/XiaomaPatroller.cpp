#include "XiaomaPatroller.h"

#include "XiaomaBoardActor.h"
#include "XiaomaFX.h"
#include "XiaomaHerdsman.h"
#include "XiaomaMaterials.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
/** 撞人后短暂免疫，避免主角被弹回起点后又被同一只连扣 */
constexpr float HitCooldownSeconds = 1.0f;
/**
 * 可走区间的宽度下限（单位格）。
 * 一个格被 X 封住后，剩下的空间可能只有半格——这种宽度下往返会变成原地打转，
 * 看起来比停住更怪，所以直接判定为「无路可走」。
 */
constexpr float MinTravelSpan = 0.75f;
/** 判断「某个 X 墙在当前位置的哪一侧」时的浮点容差 */
constexpr float BoundaryEpsilon = 1e-3f;
constexpr float PatrollerAttackSeconds = 0.65f;
constexpr float PatrollerSoleZ = 8.f;
}

AXiaomaPatroller::AXiaomaPatroller()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;

    SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent = SceneRoot;

    FaceRoot = CreateDefaultSubobject<USceneComponent>(TEXT("FaceRoot"));
    FaceRoot->SetupAttachment(SceneRoot);
}

void AXiaomaPatroller::SetupPatroller(const FXiaomaPatrolDef& InDef, const AXiaomaBoardActor* InBoard,
    AXiaomaHerdsman* InHerdsman)
{
    Def = InDef;
    Board = InBoard;
    Herdsman = InHerdsman;

    BuildVisuals();
    ResetToStart();
    SetActorTickEnabled(Def.Path.Num() >= 2);
}

void AXiaomaPatroller::SetPatrolEnabled(bool bEnabledIn)
{
    bPatrolEnabled = bEnabledIn;
    SetActorTickEnabled(bPatrolEnabled && Def.Path.Num() >= 2);
    UpdateVisualPose(0.f);
}

FVector AXiaomaPatroller::CellLocation(FIntPoint Cell) const
{
    if (Board.IsValid())
    {
        return Board->GetCellWorldLocation(Cell);
    }
    return GetActorLocation();
}

void AXiaomaPatroller::BuildVisuals()
{
    UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UMaterialInterface* BaseMaterial = XiaomaMaterials::LoadStylizedBase();
    if (!Sphere || !BaseMaterial)
    {
        return;
    }

    auto MakeMaterial = [this, BaseMaterial](FColor Colour, float Roughness = 0.78f)
    {
        UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(BaseMaterial, this);
        Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(Colour));
        Material->SetScalarParameterValue(TEXT("RoughnessBase"), Roughness);
        Material->SetScalarParameterValue(TEXT("SpecularBase"), 0.18f);
        return Material;
    };

    UMaterialInterface* Fur = MakeMaterial(FColor(159, 116, 151));
    UMaterialInterface* Paw = MakeMaterial(FColor(122, 79, 115));
    UMaterialInterface* Cream = MakeMaterial(FColor(247, 217, 182));
    UMaterialInterface* Eyes = MakeMaterial(FColor(52, 32, 48), 0.38f);
    UMaterialInterface* Leaf = MakeMaterial(FColor(140, 153, 89));

    auto AddPart = [&](USceneComponent* Parent, FVector Position, FVector Size, UMaterialInterface* Material,
        FRotator Rotation = FRotator::ZeroRotator, bool bShadow = false)
    {
        UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
        Part->SetupAttachment(Parent);
        Part->SetStaticMesh(Sphere);
        Part->SetRelativeLocation(Position);
        Part->SetRelativeRotation(Rotation);
        Part->SetRelativeScale3D(Size * 0.01f);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCastShadow(bShadow);
        Part->SetMaterial(0, Material);
        AddInstanceComponent(Part);
        Part->RegisterComponent();
        return Part;
    };

    // A rounded woodland sprite with a light muzzle and a leaf tuft readable from above.
    AddPart(FaceRoot, FVector(0.f, 0.f, 27.f), FVector(38.f, 41.f, 40.f), Fur, FRotator::ZeroRotator, true);
    AddPart(FaceRoot, FVector(1.f, 0.f, 41.f), FVector(42.f, 46.f, 32.f), Fur, FRotator::ZeroRotator, true);
    AddPart(FaceRoot, FVector(19.f, 0.f, 34.f), FVector(14.f, 26.f, 13.f), Cream);
    AddPart(FaceRoot, FVector(25.f, 0.f, 37.f), FVector(7.f, 9.f, 5.f), Paw);
    AddPart(FaceRoot, FVector(-1.f, -1.f, 56.f), FVector(23.f, 9.f, 5.f), Leaf, FRotator(20.f, 28.f, 0.f));
    AddPart(FaceRoot, FVector(-4.f, 4.f, 57.f), FVector(18.f, 8.f, 4.f), Leaf, FRotator(24.f, -28.f, 0.f));

    for (int32 Side = 0; Side < 2; ++Side)
    {
        const float Sign = Side == 0 ? -1.f : 1.f;
        AddPart(FaceRoot, FVector(-1.f, Sign * 20.f, 48.f), FVector(15.f, 12.f, 24.f), Fur,
            FRotator(0.f, 0.f, -Sign * 28.f), true);
        AddPart(FaceRoot, FVector(4.f, Sign * 22.f, 51.f), FVector(6.f, 7.f, 13.f), Cream,
            FRotator(0.f, 0.f, -Sign * 28.f));
        AddPart(FaceRoot, FVector(17.f, Sign * 10.f, 43.f), FVector(11.f, 9.f, 10.f), Eyes);
        AddPart(FaceRoot, FVector(21.f, Sign * 9.f, 46.f), FVector(3.f, 3.f, 3.f), Cream);
        Feet[Side] = AddPart(SceneRoot, FVector(5.f, Sign * 12.f, PatrollerSoleZ + 5.f),
            FVector(21.f, 16.f, 10.f), Paw, FRotator::ZeroRotator, true);
    }
}

void AXiaomaPatroller::ResetToStart()
{
    TravelDistance = 0.f;
    MoveDirection = 1;
    HitCooldown = 0.f;
    AttackAnimRemaining = 0.f;
    StepPhase = 0.f;
    RecomputeBounds();
    UpdateTransform();
    UpdateVisualPose(0.f);
}

void AXiaomaPatroller::UpdateVisualPose(float DeltaSeconds)
{
    const bool bMoving = bPatrolEnabled && !bStalled;
    if (bMoving)
    {
        StepPhase = FMath::Fmod(StepPhase + DeltaSeconds * Def.Speed * 16.f, 2.f * PI);
    }
    const float Stride = bMoving ? FMath::Sin(StepPhase) : 0.f;
    const float Pounce = FMath::Sin(PI * AttackAnimRemaining / PatrollerAttackSeconds);
    FaceRoot->SetRelativeLocation(FVector(4.f * Pounce, 0.f, 1.8f * FMath::Abs(Stride)));
    FaceRoot->SetRelativeRotation(FRotator(-9.f * Pounce, 0.f, 5.f * Stride));
    for (int32 Side = 0; Side < 2; ++Side)
    {
        if (Feet[Side])
        {
            const float Sign = Side == 0 ? -1.f : 1.f;
            const float Swing = Sign * Stride;
            Feet[Side]->SetRelativeLocation(FVector(5.f + 7.f * Swing, Sign * 12.f,
                PatrollerSoleZ + 5.f + 4.f * FMath::Max(0.f, Swing)));
        }
    }
}

void AXiaomaPatroller::UpdateTransform()
{
    if (Def.Path.Num() < 2)
    {
        return;
    }
    const float Total = static_cast<float>(Def.Path.Num() - 1);
    const float Clamped = FMath::Clamp(TravelDistance, 0.f, Total);
    const int32 SegmentIndex = FMath::Clamp(FMath::FloorToInt(Clamped), 0, Def.Path.Num() - 2);
    const float Alpha = Clamped - SegmentIndex;

    const FIntPoint From = Def.Path[SegmentIndex];
    const FIntPoint To = Def.Path[SegmentIndex + 1];
    SetActorLocation(FMath::Lerp(CellLocation(From), CellLocation(To), Alpha));

    // 格子坐标是 (行, 列)，世界坐标 X 随列减小、Y 随行减小，所以方向要取反
    const FIntPoint Delta = MoveDirection >= 0 ? (To - From) : (From - To);
    if (Delta.X != 0 || Delta.Y != 0)
    {
        const float WorldDeltaX = -static_cast<float>(Delta.Y);
        const float WorldDeltaY = -static_cast<float>(Delta.X);
        const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(WorldDeltaY, WorldDeltaX));
        SetActorRotation(FRotator(0.f, Yaw, 0.f));
    }
}

bool AXiaomaPatroller::IsMarked(int32 Index) const
{
    if (!Def.Path.IsValidIndex(Index) || BoardCells.Num() != FXiaomaPuzzle::CellCount)
    {
        return false;
    }
    const FIntPoint Cell = Def.Path[Index];
    const int32 CellIndex = Cell.X * FXiaomaPuzzle::Size + Cell.Y;
    return BoardCells.IsValidIndex(CellIndex) && BoardCells[CellIndex] == 1;
}

void AXiaomaPatroller::RecomputeBounds()
{
    const int32 Last = Def.Path.Num() - 1;
    MinTravel = 0.f;
    MaxTravel = static_cast<float>(Last);
    bStalled = false;

    if (Last < 1)
    {
        bStalled = true;
        return;
    }

    // 被 X 标记的格整格不可进入，等价于「格心 ± 半格」这段行程是墙。
    // 从当前位置向两侧各找最近的一道墙，它们之间的部分就是它能活动的范围。
    // 注意不能用「每帧试探紧接着要踏入的那一格」：那种判定在端点附近会出现
    // 「掉头后又马上撞回端点」的极限环，表现为每帧翻转一次的抽搐。
    int32 LeftWall = INDEX_NONE;
    int32 RightWall = INDEX_NONE;
    for (int32 Index = 0; Index < Def.Path.Num(); ++Index)
    {
        if (!IsMarked(Index))
        {
            continue;
        }
        if (static_cast<float>(Index) + 0.5f <= TravelDistance + BoundaryEpsilon)
        {
            LeftWall = Index;
        }
        else if (RightWall == INDEX_NONE)
        {
            RightWall = Index;
        }
    }
    if (LeftWall != INDEX_NONE)
    {
        MinTravel = static_cast<float>(LeftWall) + 0.5f;
    }
    if (RightWall != INDEX_NONE)
    {
        MaxTravel = static_cast<float>(RightWall) - 0.5f;
    }

    // X 正好落在脚下（撞人冷却期间玩家放的）：推回最近的可站位置
    if (TravelDistance > MaxTravel)
    {
        TravelDistance = MaxTravel;
    }
    if (TravelDistance < MinTravel)
    {
        TravelDistance = MinTravel;
    }

    // 剩下的空间不足一格：往返只会变成原地打转，干脆停住
    if (MaxTravel - MinTravel < MinTravelSpan)
    {
        bStalled = true;
    }
}

void AXiaomaPatroller::Advance(float DeltaSeconds)
{
    if (bStalled)
    {
        return;
    }
    TravelDistance += MoveDirection * Def.Speed * DeltaSeconds;

    // 撞到区间边界就折返：把越过的那一段折回来，位置不会钉在界上反复触发
    if (TravelDistance >= MaxTravel)
    {
        TravelDistance = MaxTravel - (TravelDistance - MaxTravel);
        MoveDirection = -1;
    }
    else if (TravelDistance <= MinTravel)
    {
        TravelDistance = MinTravel + (MinTravel - TravelDistance);
        MoveDirection = 1;
    }
    TravelDistance = FMath::Clamp(TravelDistance, MinTravel, MaxTravel);
}

void AXiaomaPatroller::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bPatrolEnabled || Def.Path.Num() < 2 || !Board.IsValid())
    {
        return;
    }
    if (HitCooldown > 0.f)
    {
        HitCooldown = FMath::Max(0.f, HitCooldown - DeltaSeconds);
    }
    if (AttackAnimRemaining > 0.f)
    {
        AttackAnimRemaining = FMath::Max(0.f, AttackAnimRemaining - DeltaSeconds);
    }

    // 停住时位置与朝向一律不动；撞人判定仍要做，站着也是一只捣蛋鬼
    if (!bStalled)
    {
        Advance(DeltaSeconds);
        UpdateTransform();
    }
    UpdateVisualPose(DeltaSeconds);
    CheckHerdsmanHit();
}

void AXiaomaPatroller::CheckHerdsmanHit()
{
    if (HitCooldown > 0.f || !Herdsman.IsValid())
    {
        return;
    }
    if (GetCurrentCell() != Herdsman->GetCurrentCell())
    {
        return;
    }
    HitCooldown = HitCooldownSeconds;
    AttackAnimRemaining = PatrollerAttackSeconds;
    UpdateVisualPose(0.f);
    AXiaomaParticleBurst::SpawnBurst(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, 45.f),
        FLinearColor(0.75f, 0.14f, 0.28f), 20, 0.14f, 220.f, 240.f, 520.f, 0.55f);
    OnHitHerdsman.ExecuteIfBound(this);
}

FIntPoint AXiaomaPatroller::GetCurrentCell() const
{
    if (Def.Path.Num() == 0)
    {
        return FIntPoint(-1, -1);
    }
    if (Def.Path.Num() == 1)
    {
        return Def.Path[0];
    }
    const float Total = static_cast<float>(Def.Path.Num() - 1);
    const float Clamped = FMath::Clamp(TravelDistance, 0.f, Total);
    const int32 SegmentIndex = FMath::Clamp(FMath::FloorToInt(Clamped), 0, Def.Path.Num() - 2);
    const float Alpha = Clamped - SegmentIndex;
    // 走过半格才算进到下一格，避免贴边来回跳
    const int32 CellIndex = Alpha < 0.5f ? SegmentIndex : SegmentIndex + 1;
    return Def.Path.IsValidIndex(CellIndex) ? Def.Path[CellIndex] : Def.Path.Last();
}

void AXiaomaPatroller::OnBoardChanged(const FXiaomaLevel& Level, const TArray<uint8>& Cells)
{
    // 召唤小马、用提示星也会走到这里，那些并不影响 X 路障；
    // 只有标记真的变了才重算可走区间，免得停住的捣蛋鬼被无谓地唤醒又立刻停回去。
    if (Cells == BoardCells)
    {
        return;
    }
    BoardCells = Cells;
    RecomputeBounds();
    UpdateTransform();
    UpdateVisualPose(0.f);
}

void AXiaomaPatroller::LoadState(const TArray<uint8>& In)
{
    // 撤销与读档都让捣蛋鬼从路线起点重新走（策划案 4 节）
    ResetToStart();
}
