#include "XiaomaHerdsman.h"
#include "XiaomaBoardActor.h"
#include "XiaomaFX.h"
#include "XiaomaGameMode.h"
#include "XiaomaMaterials.h"

#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
constexpr float HerdsmanCellStep = 112.f;
constexpr float BoardMinXY = -36.f;
constexpr float BoardMaxXY = 5.f * HerdsmanCellStep + 36.f;
constexpr float HerdsmanPlaneZ = 52.f;
/** 冰上滑行比走路快一点，读起来才像"打滑"，又不至于看不清自己停在哪 */
constexpr float IceSpeedScale = 1.2f;
constexpr float SummonTurnDuration = 0.64f;
constexpr float SummonDuration = 0.98f;
// Frame 31 is the Adventurer cast's forward accent in the 74-frame clip.
constexpr float AdventurerSummonAccentPhase = 31.f / 74.f;
// The authored B take releases on frame 44 and settles on frame 58 at 24 fps.
constexpr float WandCastReleaseTime = 43.f / 24.f;
constexpr float WandCastEndTime = 57.f / 24.f;
constexpr float WandCastPlayRate = 1.6f;
const FName WandGripSocket(TEXT("WandGrip"));
const FName WandGripMorph(TEXT("WandGripRight"));
constexpr float OriginalSpringMeshScale = 0.48f;
constexpr float SpringVisualMultiplier = 2.f;
// Planted-foot speeds from the custom clips baked by prepare_adventurer_herdsman.py.
constexpr float AdventurerWalkSpeed = 90.f;
constexpr float AdventurerRunSpeed = 230.f;
constexpr float DefaultVisualOffsetZ = -44.f;
// Ground speed of the planted foot in the KayKit clips before any visual enlargement.
constexpr float WalkClipSpeed = 54.f;
constexpr float RunClipSpeed = 110.f;

/**
 * 世界轴输入 → 格子增量。
 * 棋盘映射是「列号每加一世界 X 减一格、行号每加一世界 Y 减一格」，
 * 所以沿世界 +X 走等于列号 -1、沿世界 +Y 走等于行号 -1。
 * 这两个轴很容易写反（写反后箱子会朝左手的垂直方向跑），集中在这里换算。
 */
FIntPoint WorldAxisToCellDelta(int32 WorldX, int32 WorldY)
{
    return FIntPoint(-WorldY, -WorldX);
}
}

AXiaomaHerdsman::AXiaomaHerdsman()
{
    PrimaryActorTick.bCanEverTick = true;

    GetCapsuleComponent()->InitCapsuleSize(22.f, 44.f);
    GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    bUseControllerRotationYaw = false;
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->GravityScale = 0.f;
        Move->MaxWalkSpeed = BaseMoveSpeed;
        Move->MaxAcceleration = 2400.f;
        Move->BrakingDecelerationWalking = 2400.f;
        Move->bOrientRotationToMovement = false;
    }

    VisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("VisualRoot"));
    VisualRoot->SetupAttachment(RootComponent);
    VisualRoot->SetRelativeLocation(FVector(0.f, 0.f, DefaultVisualOffsetZ));

    HerdsmanMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("HerdsmanMesh"));
    HerdsmanMesh->SetupAttachment(VisualRoot);
    HerdsmanMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    HerdsmanMesh->SetCastShadow(true);

    BuildVisuals();
}

void AXiaomaHerdsman::BuildVisuals()
{
    UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
    UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    UMaterialInterface* BaseMat = XiaomaMaterials::LoadStylizedBase();

    const auto LoadClips = [this](const TCHAR* Directory, const USkeleton* HopSkeleton = nullptr)
    {
        const auto LoadClip = [Directory](const TCHAR* Name)
        {
            const FString ObjectPath = FString::Printf(TEXT("%s/%s.%s"), Directory, Name, Name);
            return LoadObject<UAnimSequence>(nullptr, *ObjectPath);
        };
        const auto LoadGait = [&LoadClip, HopSkeleton](const TCHAR* HopName, const TCHAR* OriginalName)
        {
            UAnimSequence* Hop = HopSkeleton ? LoadClip(HopName) : nullptr;
            return Hop && Hop->GetSkeleton() == HopSkeleton ? Hop : LoadClip(OriginalName);
        };
        IdleAnim = LoadClip(TEXT("Idle"));
        WalkAnim = LoadGait(TEXT("WalkHopA"), TEXT("Walking_A"));
        RunAnim = LoadGait(TEXT("RunHopA"), TEXT("Running_A"));
        SlideAnim = LoadClip(TEXT("Jump_Idle"));
        InteractAnim = LoadClip(TEXT("Interact"));
        SummonAnim = LoadClip(TEXT("Spellcast_Summon"));
        HitAnim = LoadClip(TEXT("Hit_A"));
        CelebrateAnim = LoadClip(TEXT("Cheer"));
    };

    const auto LoadCompatibleCharacter = [this, &LoadClips](const TCHAR* MeshPath, const TCHAR* Directory,
        bool bPreferHopGaits = false)
    {
        USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, MeshPath);
        if (!Mesh || !Mesh->GetSkeleton())
        {
            return static_cast<USkeletalMesh*>(nullptr);
        }
        LoadClips(Directory, bPreferHopGaits ? Mesh->GetSkeleton() : nullptr);
        for (const UAnimSequence* Clip : {IdleAnim.Get(), WalkAnim.Get(), RunAnim.Get(), SlideAnim.Get(),
            InteractAnim.Get(), SummonAnim.Get(), HitAnim.Get(), CelebrateAnim.Get()})
        {
            if (!Clip || Clip->GetSkeleton() != Mesh->GetSkeleton())
            {
                return static_cast<USkeletalMesh*>(nullptr);
            }
        }
        return Mesh;
    };
    USkeletalMesh* CharacterMesh = LoadCompatibleCharacter(
        TEXT("/Game/Characters/Adventurer/Adventurer.Adventurer"), TEXT("/Game/Characters/Adventurer"), true);
    const bool bUsingAdventurer = CharacterMesh != nullptr;
    bUsingAdventurerRig = bUsingAdventurer;
    if (!CharacterMesh)
    {
        CharacterMesh = LoadCompatibleCharacter(
            TEXT("/Game/Characters/Spring/Spring.Spring"), TEXT("/Game/Characters/Spring"));
    }
    const bool bUsingCustomRig = CharacterMesh != nullptr;
    if (!CharacterMesh)
    {
        CharacterMesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Ranger1.Ranger1"));
        LoadClips(TEXT("/Game/Characters"));
    }
    if (CharacterMesh && HerdsmanMesh)
    {
        HerdsmanMesh->SetSkeletalMesh(CharacterMesh);
        HerdsmanMesh->SetRelativeLocation(FVector::ZeroVector);
        if (bUsingAdventurer && HerdsmanMesh->DoesSocketExist(WandGripSocket)
            && CharacterMesh->FindMorphTarget(WandGripMorph))
        {
            UAnimSequence* WandCast = LoadObject<UAnimSequence>(nullptr,
                TEXT("/Game/Characters/Adventurer/Spellcast_WandB.Spellcast_WandB"));
            if (WandCast && WandCast->GetSkeleton() == CharacterMesh->GetSkeleton()
                && WandCast->GetPlayLength() >= WandCastEndTime - KINDA_SMALL_NUMBER)
            {
                SummonAnim = WandCast;
                bUsingWandCast = true;
            }
        }

        float YawFix = -90.f;
        const FReferenceSkeleton& RefSkel = CharacterMesh->GetRefSkeleton();
        auto GetCompLoc = [&RefSkel](const FName& BoneName, FVector& OutLoc) -> bool
        {
            int32 Idx = RefSkel.FindBoneIndex(BoneName);
            if (Idx == INDEX_NONE) return false;
            FTransform Acc = FTransform::Identity;
            while (Idx != INDEX_NONE)
            {
                Acc = Acc * RefSkel.GetRefBonePose()[Idx];
                Idx = RefSkel.GetParentIndex(Idx);
            }
            OutLoc = Acc.GetLocation();
            return true;
        };
        FVector FootLoc = FVector::ZeroVector;
        FVector ToesLoc = FVector::ZeroVector;
        if ((GetCompLoc(TEXT("foot_l"), FootLoc) && GetCompLoc(TEXT("toes_l"), ToesLoc)) ||
            (GetCompLoc(TEXT("foot.l"), FootLoc) && GetCompLoc(TEXT("toes.l"), ToesLoc)))
        {
            FVector Dir = ToesLoc - FootLoc;
            Dir.Z = 0.f;
            if (!Dir.IsNearlyZero())
            {
                const float MeshForwardYaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
                YawFix = -MeshForwardYaw;
                UE_LOG(LogTemp, Display, TEXT("HERDSMAN_FORWARD_CHECK: foot=(%.2f,%.2f) toes=(%.2f,%.2f) MeshForwardYaw=%.1f YawFix=%.1f"),
                    FootLoc.X, FootLoc.Y, ToesLoc.X, ToesLoc.Y, MeshForwardYaw, YawFix);
            }
        }

        HerdsmanMesh->SetRelativeRotation(FRotator(0.f, YawFix, 0.f));
        const float VisualMultiplier = bUsingCustomRig ? SpringVisualMultiplier : 1.f;
        GaitStrideMultiplier = VisualMultiplier;
        const float BaseMeshScale = bUsingCustomRig ? OriginalSpringMeshScale : 0.38f;
        HerdsmanMesh->SetRelativeScale3D(FVector(BaseMeshScale * VisualMultiplier));
        HerdsmanMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);

        const FBoxSphereBounds Bounds = CharacterMesh->GetBounds();
        UE_LOG(LogTemp, Display, TEXT("HERDSMAN_ASSET_CHECK: Mesh=%s Scale=%.2f OriginZ=%.2f Extent=(%.2f,%.2f,%.2f) Idle=%.2f Walk=%.2f Run=%.2f Slide=%.2f Interact=%.2f Hit=%.2f Cheer=%.2f Summon=%s CloudDelay=%.3f"),
            *CharacterMesh->GetName(), HerdsmanMesh->GetRelativeScale3D().X, Bounds.Origin.Z,
            Bounds.BoxExtent.X, Bounds.BoxExtent.Y, Bounds.BoxExtent.Z,
            IdleAnim ? IdleAnim->GetPlayLength() : -1.f,
            WalkAnim ? WalkAnim->GetPlayLength() : -1.f,
            RunAnim ? RunAnim->GetPlayLength() : -1.f,
            SlideAnim ? SlideAnim->GetPlayLength() : -1.f,
            InteractAnim ? InteractAnim->GetPlayLength() : -1.f,
            HitAnim ? HitAnim->GetPlayLength() : -1.f,
            CelebrateAnim ? CelebrateAnim->GetPlayLength() : -1.f, *GetNameSafe(SummonAnim.Get()), GetSummonWindupSeconds());

        FName WandBone(TEXT("handslot_r"));
        if (bUsingCustomRig)
        {
            WandBone = HerdsmanMesh->DoesSocketExist(TEXT("hand_r")) ? FName(TEXT("hand_r")) : FName(TEXT("hand.r"));
        }
        if (bUsingWandCast)
        {
            WandBone = WandGripSocket;
        }
        if (Cylinder && Cone && BaseMat && HerdsmanMesh->DoesSocketExist(WandBone))
        {
            Wand = CreateDefaultSubobject<USceneComponent>(TEXT("Wand"));
            Wand->SetupAttachment(HerdsmanMesh, WandBone);
            if (bUsingAdventurer && !bUsingWandCast)
            {
                Wand->SetRelativeScale3D(FVector(0.62f));
            }
            Wand->SetVisibility(false);
            auto AddWandPart = [this, BaseMat](const TCHAR* Name, UStaticMesh* Shape, const FVector& Offset,
                const FVector& Scale, const FRotator& Rotation, const FColor Colour)
            {
                UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
                Part->SetupAttachment(Wand);
                Part->SetStaticMesh(Shape);
                Part->SetRelativeTransform(FTransform(Rotation, Offset, Scale));
                Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Part->SetVisibility(false);
                UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(BaseMat, this);
                Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(Colour));
                Part->SetMaterial(0, Material);
            };
            if (bUsingWandCast)
            {
                AddWandPart(TEXT("WandHandle"), Cylinder, FVector(0.f, 0.f, 8.3f),
                    FVector(0.021f, 0.021f, 0.30f), FRotator::ZeroRotator, FColor(128, 75, 52));
                const FColor Brass(221, 158, 69);
                AddWandPart(TEXT("WandPommel"), Cylinder, FVector(0.f, 0.f, -4.2f),
                    FVector(0.028f, 0.028f, 0.017f), FRotator::ZeroRotator, Brass);
                AddWandPart(TEXT("WandCollar"), Cylinder, FVector(0.f, 0.f, 22.f),
                    FVector(0.026f, 0.026f, 0.017f), FRotator::ZeroRotator, Brass);
                AddWandPart(TEXT("WandGemTop"), Cone, FVector(0.f, 0.f, 27.6f),
                    FVector(0.056f, 0.056f, 0.038f), FRotator::ZeroRotator, FColor(168, 105, 235));
                AddWandPart(TEXT("WandGemBottom"), Cone, FVector(0.f, 0.f, 23.8f),
                    FVector(0.056f, 0.056f, 0.038f), FRotator(180.f, 0.f, 0.f), FColor(134, 65, 196));
            }
            else
            {
                AddWandPart(TEXT("WandHandle"), Cylinder, FVector(0.f, 0.f, 22.f),
                    FVector(0.062f, 0.062f, 0.65f), FRotator::ZeroRotator, FColor(128, 75, 52));
                AddWandPart(TEXT("WandGemTop"), Cone, FVector(0.f, 0.f, 59.f),
                    FVector(0.16f, 0.16f, 0.14f), FRotator::ZeroRotator, FColor(255, 210, 102));
                AddWandPart(TEXT("WandGemBottom"), Cone, FVector(0.f, 0.f, 50.f),
                    FVector(0.16f, 0.16f, 0.10f), FRotator(180.f, 0.f, 0.f), FColor(255, 179, 80));
            }
        }

        UpdateAnimationState(0.f);
    }
}

FVector AXiaomaHerdsman::CellToWorld(FIntPoint Cell)
{
    return FVector((5 - Cell.Y) * HerdsmanCellStep, (5 - Cell.X) * HerdsmanCellStep, HerdsmanPlaneZ);
}

bool AXiaomaHerdsman::IsBlockedAt(const FVector& Location) const
{
    return CellBlocked ? CellBlocked(WorldToRawCell(Location)) : false;
}

bool AXiaomaHerdsman::CanEnterOrPush(const FVector& TargetLocation, FIntPoint StepDelta)
{
    if (!IsBlockedAt(TargetLocation))
    {
        return true;
    }
    // 挡路的如果是木箱，问 GameMode 能不能推开；推开了这一帧就照常前进
    if (!CellPush.IsBound() || (StepDelta.X == 0 && StepDelta.Y == 0))
    {
        return false;
    }
    const bool bPushed = CellPush.Execute(WorldToRawCell(TargetLocation), StepDelta);
    if (bPushed)
    {
        PlayInteractAnim();
    }
    return bPushed;
}

FIntPoint AXiaomaHerdsman::WorldToRawCell(const FVector& Location)
{
    const int32 Row = FMath::Clamp(FMath::RoundToInt(5.f - Location.Y / HerdsmanCellStep), 0, 5);
    const int32 Col = FMath::Clamp(FMath::RoundToInt(5.f - Location.X / HerdsmanCellStep), 0, 5);
    return FIntPoint(Row, Col);
}

void AXiaomaHerdsman::TeleportToCell(FIntPoint Cell)
{
    CurrentCell = FIntPoint(FMath::Clamp(Cell.X, 0, 5), FMath::Clamp(Cell.Y, 0, 5));
    // 传送不是"走过来"：来路跟着对齐，否则下一步会拿传送前那一格当上桥格
    PreviousCell = CurrentCell;
    SetActorLocation(CellToWorld(CurrentCell));
    PendingInput = FVector2D::ZeroVector;
    // 死亡重生、撤销、读档都是直接把主角搬回格心，别把上一段的滑行状态带过来
    bSliding = false;
    SlideDir = FVector2D::ZeroVector;
    if (AnimState == EHerdsmanAnimState::Summon)
    {
        StopSummon();
        UpdateAnimationState(0.f);
    }
}

void AXiaomaHerdsman::PlayInteractAnim()
{
    InteractAnimRemaining = 0.55f;
}

float AXiaomaHerdsman::GetSummonWindupSeconds() const
{
    return bUsingWandCast ? WandCastReleaseTime / WandCastPlayRate : SummonWindupSeconds;
}

void AXiaomaHerdsman::PlaySummonAnim()
{
    if (!SummonAnim)
    {
        PlayInteractAnim();
        return;
    }
    StopSummon();
    InteractAnimRemaining = 0.f;
    SummonAnimRemaining = bUsingWandCast ? WandCastEndTime / WandCastPlayRate : SummonDuration;
    UpdateAnimationState(0.f);
}

void AXiaomaHerdsman::UpdateSummonPose()
{
    if (bUsingWandCast)
    {
        HerdsmanMesh->SetPosition(WandCastEndTime - SummonAnimRemaining * WandCastPlayRate, false);
        return;
    }

    const float Elapsed = SummonDuration - SummonAnimRemaining;
    const float Turn = FMath::SmoothStep(0.f, SummonTurnDuration, Elapsed);
    VisualRoot->SetRelativeRotation(FRotator(0.f, 360.f * Turn, 0.f));

    const float RecoveryDuration = SummonDuration - SummonWindupSeconds;
    const float ReleasePhase = Elapsed < SummonWindupSeconds
        ? 0.5f * Elapsed / SummonWindupSeconds
        : 0.5f + 0.5f * (Elapsed - SummonWindupSeconds) / RecoveryDuration;
    const float Lift = FMath::Square(FMath::Sin(PI * ReleasePhase));
    if (Wand)
    {
        // Swing the tip up and across the body around the grip on the right hand.
        const float Sweep = FMath::Sin(2.f * PI * ReleasePhase);
        const float Roll = 36.f * Sweep * FMath::Square(Sweep) - 62.f * Lift;
        Wand->SetRelativeRotation(FRotator(54.f * Lift, 0.f, Roll));
    }

    // Retiming keeps the staff's forward accent aligned with cloud release.
    const float AccentPhase = bUsingAdventurerRig ? AdventurerSummonAccentPhase : 0.5f;
    const float ClipPhase = ReleasePhase < 0.5f
        ? FMath::Lerp(0.f, AccentPhase, 2.f * ReleasePhase)
        : FMath::Lerp(AccentPhase, 1.f, 2.f * ReleasePhase - 1.f);
    HerdsmanMesh->SetPosition(ClipPhase * SummonAnim->GetPlayLength(), false);
}

void AXiaomaHerdsman::StopSummon(bool bKeepFacing)
{
    SummonAnimRemaining = 0.f;
    if (AnimState != EHerdsmanAnimState::Summon)
    {
        return;
    }

    if (bKeepFacing)
    {
        // An interrupted turn hands its current heading back to locomotion.
        SetActorRotation(GetActorQuat() * VisualRoot->GetRelativeRotation().Quaternion());
    }
    VisualRoot->SetRelativeRotation(FRotator::ZeroRotator);
    if (Wand)
    {
        Wand->SetRelativeRotation(FRotator::ZeroRotator);
        Wand->SetVisibility(false, true);
    }
    if (bUsingWandCast)
    {
        HerdsmanMesh->SetMorphTarget(WandGripMorph, 0.f);
    }
    AnimState = EHerdsmanAnimState::None;
}

void AXiaomaHerdsman::PlayHitAnim()
{
    StopSummon();
    HitAnimRemaining = 0.65f;
    AXiaomaParticleBurst::SpawnBurst(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, 48.f),
        FLinearColor(1.0f, 0.78f, 0.22f), 14, 0.11f, 160.f, 180.f, 400.f, 0.55f);
}

void AXiaomaHerdsman::PlayCelebrateAnim()
{
    StopSummon();
    bCelebrating = true;
    AnimState = EHerdsmanAnimState::None;
    UpdateAnimationState(0.f);
}

void AXiaomaHerdsman::ClearCelebrateAnim()
{
    bCelebrating = false;
    InteractAnimRemaining = 0.f;
    StopSummon();
    HitAnimRemaining = 0.f;
    AnimState = EHerdsmanAnimState::None;
    UpdateAnimationState(0.f);
}

void AXiaomaHerdsman::UpdateAnimationState(float GroundSpeed)
{
    if (!HerdsmanMesh || !HerdsmanMesh->GetSkeletalMeshAsset())
    {
        return;
    }
    EHerdsmanAnimState Desired = EHerdsmanAnimState::Idle;
    if (bCelebrating && CelebrateAnim)
    {
        Desired = EHerdsmanAnimState::Celebrate;
    }
    else if (SummonAnimRemaining > 0.f && SummonAnim)
    {
        Desired = EHerdsmanAnimState::Summon;
    }
    else if (HitAnimRemaining > 0.f && HitAnim && (!bUsingAdventurerRig || GroundSpeed < 1.f))
    {
        Desired = EHerdsmanAnimState::Hit;
    }
    else if (InteractAnimRemaining > 0.f && InteractAnim && (!bUsingAdventurerRig || GroundSpeed < 1.f))
    {
        Desired = EHerdsmanAnimState::Interact;
    }
    else if (bSliding && SlideAnim)
    {
        Desired = EHerdsmanAnimState::Slide;
    }
    else if (GroundSpeed >= 1.f)
    {
        const float RunThreshold = bUsingAdventurerRig
            ? (AnimState == EHerdsmanAnimState::Run ? 132.f : 151.f) : 88.f;
        Desired = (GroundSpeed >= RunThreshold && RunAnim) ? EHerdsmanAnimState::Run : EHerdsmanAnimState::Walk;
    }

    const bool bLocomotion = Desired == EHerdsmanAnimState::Walk || Desired == EHerdsmanAnimState::Run;
    const bool bRunning = Desired == EHerdsmanAnimState::Run;
    const float ReferenceSpeed = bUsingAdventurerRig
        ? (bRunning ? AdventurerRunSpeed : AdventurerWalkSpeed) * HerdsmanMesh->GetRelativeScale3D().X
        : (bRunning ? RunClipSpeed : WalkClipSpeed) * GaitStrideMultiplier;
    const float MatchedRate = GroundSpeed / ReferenceSpeed;
    const float GaitRate = bUsingAdventurerRig ? MatchedRate : FMath::Clamp(MatchedRate, 0.1f, 2.5f);
    if (Desired == AnimState)
    {
        if (bLocomotion)
        {
            HerdsmanMesh->SetPlayRate(GaitRate);
        }
        return;
    }
    if (Wand)
    {
        Wand->SetVisibility(Desired == EHerdsmanAnimState::Summon, true);
    }
    if (bUsingAdventurerRig)
    {
        HerdsmanMesh->SetMorphTarget(TEXT("RelaxedHands"), bLocomotion ? 1.f : 0.f);
    }
    // Both clips start with the same foot landing. Preserve that phase when changing gait.
    const UAnimSequence* PreviousGait = AnimState == EHerdsmanAnimState::Run ? RunAnim.Get()
        : AnimState == EHerdsmanAnimState::Walk ? WalkAnim.Get() : nullptr;
    const float GaitPhase = bUsingAdventurerRig && bLocomotion && PreviousGait
        ? HerdsmanMesh->GetPosition() / PreviousGait->GetPlayLength() : 0.f;
    AnimState = Desired;
    switch (Desired)
    {
    case EHerdsmanAnimState::Celebrate:
        HerdsmanMesh->PlayAnimation(CelebrateAnim, true);
        HerdsmanMesh->SetPlayRate(1.0f);
        break;
    case EHerdsmanAnimState::Hit:
        HerdsmanMesh->PlayAnimation(HitAnim, false);
        HerdsmanMesh->SetPlayRate(1.2f);
        break;
    case EHerdsmanAnimState::Interact:
        HerdsmanMesh->PlayAnimation(InteractAnim, false);
        HerdsmanMesh->SetPlayRate(1.6f);
        break;
    case EHerdsmanAnimState::Summon:
        HerdsmanMesh->PlayAnimation(SummonAnim, false);
        if (bUsingWandCast)
        {
            HerdsmanMesh->SetMorphTarget(WandGripMorph, 1.f);
        }
        // Use the same clock as the cloud release, including across retries.
        HerdsmanMesh->SetPlayRate(0.f);
        UpdateSummonPose();
        break;
    case EHerdsmanAnimState::Slide:
        HerdsmanMesh->PlayAnimation(SlideAnim, true);
        HerdsmanMesh->SetPlayRate(1.0f);
        break;
    case EHerdsmanAnimState::Run:
        HerdsmanMesh->PlayAnimation(RunAnim, true);
        HerdsmanMesh->SetPosition(GaitPhase * RunAnim->GetPlayLength(), false);
        HerdsmanMesh->SetPlayRate(GaitRate);
        break;
    case EHerdsmanAnimState::Walk:
        if (WalkAnim)
        {
            HerdsmanMesh->PlayAnimation(WalkAnim, true);
            HerdsmanMesh->SetPosition(GaitPhase * WalkAnim->GetPlayLength(), false);
            HerdsmanMesh->SetPlayRate(GaitRate);
        }
        break;
    default:
        if (IdleAnim)
        {
            HerdsmanMesh->PlayAnimation(IdleAnim, true);
            HerdsmanMesh->SetPlayRate(1.0f);
        }
        break;
    }
}

void AXiaomaHerdsman::SetMovementEnabled(bool bEnabled)
{
    bMovementEnabled = bEnabled;
    if (!bEnabled)
    {
        PendingInput = FVector2D::ZeroVector;
        // 死亡、暂停、结算时不能还带着惯性往前滑
        bSliding = false;
        SlideDir = FVector2D::ZeroVector;
    }
}

void AXiaomaHerdsman::SetSpeedBoost(float DurationSeconds)
{
    BoostRemaining = FMath::Max(BoostRemaining, DurationSeconds);
}

void AXiaomaHerdsman::MoveForwardInput(float Value)
{
    PendingInput.Y = Value;
}

void AXiaomaHerdsman::MoveRightInput(float Value)
{
    PendingInput.X = Value;
}

void AXiaomaHerdsman::UpdateCurrentCell()
{
    const FVector Loc = GetActorLocation();
    const FIntPoint Raw = WorldToRawCell(Loc);
    if (Raw == CurrentCell)
    {
        return;
    }
    // 使用约 12% 缓冲带防止在格子交界处来回抖动触发步数
    const FVector CurrentCenter = CellToWorld(CurrentCell);
    const float Dx = FMath::Abs(Loc.X - CurrentCenter.X);
    const float Dy = FMath::Abs(Loc.Y - CurrentCenter.Y);
    if (Dx > HerdsmanCellStep * 0.62f || Dy > HerdsmanCellStep * 0.62f)
    {
        // 先记来路再赋值：广播期间各机关读 PreviousCell 拿到的都是"进入这一格之前"的位置
        PreviousCell = CurrentCell;
        CurrentCell = Raw;
        OnCellChanged.ExecuteIfBound(CurrentCell);
    }
}

void AXiaomaHerdsman::SyncCurrentCellNow()
{
    const FIntPoint Raw = WorldToRawCell(GetActorLocation());
    if (Raw == CurrentCell)
    {
        return;
    }
    PreviousCell = CurrentCell;
    CurrentCell = Raw;
    OnCellChanged.ExecuteIfBound(CurrentCell);
}

bool AXiaomaHerdsman::IsIceAt(FIntPoint Cell) const
{
    return IceCell ? IceCell(Cell) : false;
}

void AXiaomaHerdsman::BeginSlide(FVector2D Dir, const FVector& Location)
{
    // 斜着踩上冰面也只能滑一个轴：先看输入哪个分量更大；正好 45° 时看玩家
    // 已经越过格心更多的那一轴，免得贴着格子边走反而横着滑出去
    bool bSlideAlongX;
    if (!FMath::IsNearlyEqual(FMath::Abs(Dir.X), FMath::Abs(Dir.Y), 0.15f))
    {
        bSlideAlongX = FMath::Abs(Dir.X) > FMath::Abs(Dir.Y);
    }
    else
    {
        const FVector Center = CellToWorld(WorldToRawCell(Location));
        bSlideAlongX = FMath::Abs(Location.X - Center.X) >= FMath::Abs(Location.Y - Center.Y);
    }
    SlideDir = bSlideAlongX ? FVector2D(FMath::Sign(Dir.X), 0.f) : FVector2D(0.f, FMath::Sign(Dir.Y));
    bSliding = !SlideDir.IsNearlyZero();
    if (bSliding)
    {
        // 先让 GameMode 存下“踩上冰面”这一刻的快照，玩家按 Z 才有得退
        OnSlideBegin.ExecuteIfBound();
    }
}

void AXiaomaHerdsman::EndSlide()
{
    if (!bSliding)
    {
        return;
    }
    bSliding = false;
    SlideDir = FVector2D::ZeroVector;
    SyncCurrentCellNow();
}

void AXiaomaHerdsman::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);

    const bool bCasting = AnimState == EHerdsmanAnimState::Summon;
    if (bCasting)
    {
        SummonAnimRemaining -= DeltaSeconds;
        if (SummonAnimRemaining <= 0.f)
        {
            StopSummon(false);
        }
        else
        {
            UpdateSummonPose();
        }
    }
    if (BoostRemaining > 0.f)
    {
        BoostRemaining = FMath::Max(0.f, BoostRemaining - DeltaSeconds);
    }
    if (InteractAnimRemaining > 0.f)
    {
        InteractAnimRemaining = FMath::Max(0.f, InteractAnimRemaining - DeltaSeconds);
    }
    if (HitAnimRemaining > 0.f)
    {
        HitAnimRemaining = FMath::Max(0.f, HitAnimRemaining - DeltaSeconds);
    }

    const float Speed = BaseMoveSpeed * (bSliding ? IceSpeedScale : 1.f)
        * (BoostRemaining > 0.f ? 1.5f : 1.f);
    FVector2D Dir = bMovementEnabled && !bCasting ? PendingInput : FVector2D::ZeroVector;
    if (Dir.SizeSquared() > 1.f)
    {
        Dir.Normalize();
    }
    // 滑行期间玩家的输入不生效：方向锁死在踩上冰面那一刻
    if (bSliding && !bCasting)
    {
        Dir = SlideDir;
    }

    float GroundSpeed = 0.f;
    if (!Dir.IsNearlyZero())
    {
        const FVector Loc = GetActorLocation();
        FVector Next = Loc;

        // 滑行时不推箱：冰面上撞到木箱就停下，免得一口气推好几格
        const bool bAllowPush = !bSliding;
        auto CanStep = [this, bAllowPush](const FVector& Target, FIntPoint StepDelta)
        {
            return bAllowPush ? CanEnterOrPush(Target, StepDelta) : !IsBlockedAt(Target);
        };

        // 分轴推进：某一轴被机关挡住时，另一轴仍可沿墙滑行
        const int32 StepX = FMath::RoundToInt(FMath::Sign(Dir.X));
        const int32 StepY = FMath::RoundToInt(FMath::Sign(Dir.Y));
        const FVector TryX(Loc.X + Dir.X * Speed * DeltaSeconds, Loc.Y, HerdsmanPlaneZ);
        if (CanStep(TryX, WorldAxisToCellDelta(StepX, 0)))
        {
            Next.X = FMath::Clamp(TryX.X, BoardMinXY, BoardMaxXY);
        }
        const FVector TryY(Next.X, Loc.Y + Dir.Y * Speed * DeltaSeconds, HerdsmanPlaneZ);
        if (CanStep(TryY, WorldAxisToCellDelta(0, StepY)))
        {
            Next.Y = FMath::Clamp(TryY.Y, BoardMinXY, BoardMaxXY);
        }

        const bool bMoved = !Next.Equals(Loc, 0.01f);
        if (bMoved)
        {
            GroundSpeed = FVector::Dist2D(Next, Loc) / FMath::Max(DeltaSeconds, UE_SMALL_NUMBER);
            Next.Z = HerdsmanPlaneZ;
            SetActorLocation(Next);
        }
        else if (bSliding)
        {
            // 顶死了：滑行到此为止，玩家重新拿回控制权
            EndSlide();
        }

        const FVector Displacement = bMoved ? Next - Loc : FVector(Dir.X, Dir.Y, 0.f);
        const float TargetYaw = FMath::RadiansToDegrees(FMath::Atan2(Displacement.Y, Displacement.X));
        const FRotator NewRot = FMath::RInterpTo(GetActorRotation(), FRotator(0.f, TargetYaw, 0.f), DeltaSeconds, 14.f);
        SetActorRotation(NewRot);

        if (bMoved)
        {
            DustAccum += DeltaSeconds;
            if (bSliding)
            {
                if (DustAccum >= 0.14f)
                {
                    DustAccum = 0.f;
                    AXiaomaParticleBurst::SpawnBurst(GetWorld(), Next - FVector(0.f, 0.f, 40.f),
                        FLinearColor(0.62f, 0.88f, 1.0f), 4, 0.07f, 65.f, 80.f, 220.f, 0.32f);
                }
            }
            else if (DustAccum >= 0.22f)
            {
                DustAccum = 0.f;
                AXiaomaParticleBurst::SpawnFootstepDust(GetWorld(), Next - FVector(0.f, 0.f, 40.f));
            }
            UpdateCurrentCell();

            if (IsIceAt(WorldToRawCell(Next)))
            {
                if (!bSliding)
                {
                    BeginSlide(Dir, Next);
                }
            }
            else if (bSliding)
            {
                EndSlide();
            }
        }
    }

    if (bUsingAdventurerRig)
    {
        const AXiaomaGameMode* Game = GetWorld()->GetAuthGameMode<AXiaomaGameMode>();
        const AXiaomaBoardActor* Board = Game ? Game->GetBoard() : nullptr;
        float SurfaceZ;
        float TargetOffset = DefaultVisualOffsetZ;
        if (Board && Board->TryGetSettledCellSurfaceZ(GetCurrentCellIndex(), SurfaceZ))
        {
            TargetOffset = SurfaceZ - GetActorLocation().Z;
        }
        const float Offset = FMath::FInterpTo(VisualRoot->GetRelativeLocation().Z, TargetOffset, DeltaSeconds, 28.f);
        VisualRoot->SetRelativeLocation(FVector(0.f, 0.f, Offset));
    }
    UpdateAnimationState(GroundSpeed);
}
