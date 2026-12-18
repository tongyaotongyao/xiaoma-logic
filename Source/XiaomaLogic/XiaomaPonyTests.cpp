#if WITH_DEV_AUTOMATION_TESTS

#include "XiaomaBoardActor.h"
#include "XiaomaHerdsman.h"
#include "XiaomaPalette.h"
#include "Algo/Count.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/AnimationAsset.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXiaomaPonyFlightTest,
    "XiaomaLogic.Animation.PonyFlight",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXiaomaPonyFlightTest::RunTest(const FString& Parameters)
{
    TArray<FXiaomaLevel> Levels;
    FString Error;
    if (!FXiaomaPuzzle::LoadLevels(Levels, Error) || Levels.IsEmpty())
    {
        AddError(Error);
        return false;
    }
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    AXiaomaBoardActor* Board = World->SpawnActor<AXiaomaBoardActor>();
    const FXiaomaLevel& Level = Levels[0];
    Board->BuildBoard(Level);
    TInlineComponentArray<UStaticMeshComponent*> Meshes(Board);
    TArray<UStaticMeshComponent*> CakeTiles;
    CakeTiles.Init(nullptr, FXiaomaPuzzle::CellCount);
    int32 CakeTileCount = 0;
    for (UStaticMeshComponent* Mesh : Meshes)
    {
        auto* Material = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
        if (Material && Material->Parent && Material->Parent->GetFName() == TEXT("M_OverflowCakeTile"))
        {
            ++CakeTileCount;
            TestTrue(TEXT("The visible piece uses the overflow mesh"), Mesh->IsVisible()
                && Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetFName() == TEXT("SM_OverflowCakeTile"));
            TestEqual(TEXT("Cake decoration has no collision"), Mesh->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
            const UStaticMeshComponent* Tile = Cast<UStaticMeshComponent>(Mesh->GetAttachParent());
            const int32 Index = Tile ? Board->FindCell(Tile) : INDEX_NONE;
            if (TestTrue(TEXT("The original tile still identifies the cell"), CakeTiles.IsValidIndex(Index)))
            {
                TestTrue(TEXT("The original tile keeps its visibility trace"), !Tile->IsVisible()
                    && Tile->GetCollisionResponseToChannel(ECC_Visibility) == ECR_Block);
                TestEqual(TEXT("The cake inherits the original tile size"), Mesh->GetComponentScale(),
                    FVector(1.075f, 1.075f, 0.15f));
                CakeTiles[Index] = Mesh;
            }
        }
    }
    TestEqual(TEXT("All cells receive exactly one overflow cake"), CakeTileCount, FXiaomaPuzzle::CellCount);
    TArray<uint8> Cells;
    Cells.Init(0, FXiaomaPuzzle::CellCount);
    if (Levels.IsValidIndex(1))
    {
        const FXiaomaLevel& NextLevel = Levels[1];
        Board->RefreshBoard(NextLevel, Cells);
        for (int32 Index = 0; Index < CakeTiles.Num(); ++Index)
        {
            if (const auto* Piece = CakeTiles[Index])
            {
                auto* Material = CastChecked<UMaterialInstanceDynamic>(Piece->GetMaterial(0));
                const int32 Region = NextLevel.Regions[Index];
                TestTrue(TEXT("Cake colors follow the new region layout"),
                    Material->K2_GetVectorParameterValue(TEXT("FlavorColor")).Equals(XiaomaPalette::Regions[Region]));
                TestEqual(TEXT("Cake patterns follow the new region layout"),
                    Material->K2_GetScalarParameterValue(TEXT("CakeRegion")), static_cast<float>(Region));
            }
        }
    }
    Board->RefreshBoard(Level, Cells);
    if (const auto* Piece = CakeTiles[0])
    {
        if (const UStaticMesh* Mesh = Piece->GetStaticMesh())
        {
            const FBox Bounds = Mesh->GetBoundingBox();
            TestTrue(TEXT("Overflow icing stays within the original tile footprint"),
                Bounds.Min.X >= -50.1 && Bounds.Min.Y >= -50.1
                && Bounds.Max.X <= 50.1 && Bounds.Max.Y <= 50.1);
            TestTrue(TEXT("The cake mesh retains its surface and recipe UVs"), Mesh->GetNumTexCoords(0) >= 2);
        }
        FHitResult TileHit;
        const FVector Center = Piece->GetComponentLocation();
        TestTrue(TEXT("Visibility traces through the icing still hit the original cell"),
            World->LineTraceSingleByChannel(TileHit, Center + FVector(0.f, 0.f, 30.f),
                Center - FVector(0.f, 0.f, 15.f), ECC_Visibility)
            && Board->FindCell(TileHit.GetComponent()) == 0);
        auto* Material = CastChecked<UMaterialInstanceDynamic>(Piece->GetMaterial(0));
        const FLinearColor RestColor = Material->K2_GetVectorParameterValue(TEXT("Color"));
        const double RestZ = Piece->GetComponentLocation().Z;
        float RestSurface = 0.f;
        float AdjacentRestSurface = 0.f;
        TestTrue(TEXT("Adjacent tiles have support surfaces"),
            Board->TryGetSettledCellSurfaceZ(0, RestSurface)
            && Board->TryGetSettledCellSurfaceZ(1, AdjacentRestSurface));
        Board->SetHighlightedCell(0);
        TestTrue(TEXT("Highlight brightens the visible cake"), Material->K2_GetVectorParameterValue(TEXT("Color"))
            .Equals(FMath::Lerp(RestColor, FLinearColor::White, 0.28f)));
        TestEqual(TEXT("The visible cake rises with the collision tile"), Piece->GetComponentLocation().Z, RestZ + 5.0, 0.01);
        float SettledSurface = 0.f;
        TestTrue(TEXT("The highlighted tile has a support surface 5 cm higher"),
            Board->TryGetSettledCellSurfaceZ(0, SettledSurface)
            && FMath::IsNearlyEqual(SettledSurface, RestSurface + 5.f, 0.01f));
        Board->Tick(0.12f);
        TestEqual(TEXT("The visible tile dips 4.5 cm halfway through its bounce"),
            Piece->GetComponentLocation().Z, RestZ + 0.5, 0.01);
        float BounceSurface = 0.f;
        TestTrue(TEXT("The support surface stays fixed at the deepest point of the dip"),
            Board->TryGetSettledCellSurfaceZ(0, BounceSurface)
            && FMath::IsNearlyEqual(BounceSurface, SettledSurface, 0.01f));
        Board->Tick(0.12f);
        TestEqual(TEXT("The visible tile rebounds to its highlighted height"),
            Piece->GetComponentLocation().Z, RestZ + 5.0, 0.01);

        Board->SetHighlightedCell(1);
        Board->Tick(0.12f);
        float AdjacentSurface = 0.f;
        TestTrue(TEXT("Moving the highlight preserves the adjacent tile's raised support during the bounce"),
            Board->TryGetSettledCellSurfaceZ(1, AdjacentSurface)
            && FMath::IsNearlyEqual(AdjacentSurface, AdjacentRestSurface + 5.f, 0.01f));
        const float SupportStep = AdjacentSurface - SettledSurface;
        const float RestStep = AdjacentRestSurface - RestSurface;
        TestTrue(FString::Printf(TEXT("Adjacent support step %.3f cm matches the real tile step %.3f cm"), SupportStep, RestStep),
            FMath::IsNearlyEqual(SupportStep, RestStep, 0.01f) && FMath::Abs(RestStep) > 0.01f
            && FMath::Abs(RestStep) < 1.8f);
        AddInfo(FString::Printf(TEXT("Adjacent support step: %.3f cm (static tile step: %.3f cm)"), SupportStep, RestStep));

        Board->SetHighlightedCell(0);
        Board->StartIntroSequence();
        TestTrue(TEXT("The intro still raises the visible tile"), Piece->GetComponentLocation().Z > RestZ + 100.0);
        float IntroSurface = 0.f;
        TestTrue(TEXT("The support surface stays at the settled height when the intro starts"),
            Board->TryGetSettledCellSurfaceZ(0, IntroSurface) && FMath::IsNearlyEqual(IntroSurface, SettledSurface, 0.01f));
        Board->Tick(0.1f);
        TestTrue(TEXT("The support surface stays fixed while the tile descends"),
            Board->TryGetSettledCellSurfaceZ(0, IntroSurface) && FMath::IsNearlyEqual(IntroSurface, SettledSurface, 0.01f));
        Board->Tick(1.35f);
        TestTrue(TEXT("The actual tile surface agrees when the intro ends"), !Board->IsIntroPlaying()
            && Board->TryGetSettledCellSurfaceZ(0, IntroSurface) && FMath::IsNearlyEqual(IntroSurface, SettledSurface, 0.01f));
        Board->SetHighlightedCell(INDEX_NONE);
    }

    const auto CountVisible = [&Meshes](const FString& Name) -> int32
    {
        return Algo::CountIf(Meshes, [&Name](const UStaticMeshComponent* Mesh)
        {
            return Mesh->IsVisible() && Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetName() == Name;
        });
    };
    const auto CountClickablePonies = [Board, &Meshes]() -> int32
    {
        return Algo::CountIf(Meshes, [Board](const UStaticMeshComponent* Mesh)
        {
            return Board->FindPonyColour(Mesh) != INDEX_NONE;
        });
    };
    const int32 Cell = 0;
    const int32 Colour = Level.Regions[Cell];
    auto* Cloud = FindObjectFast<USceneComponent>(Board, *FString::Printf(TEXT("PonyCloud%d"), Colour));
    const auto* CarrierMesh = Meshes.FindByPredicate([Board, Colour](const UStaticMeshComponent* Mesh)
    {
        return Board->FindPonyColour(Mesh) == Colour;
    });
    if (!TestNotNull(TEXT("Summon cloud"), Cloud) || !TestNotNull(TEXT("Standby pony"), CarrierMesh))
    {
        World->DestroyWorld(false);
        return false;
    }
    const UStaticMeshComponent* Carrier = *CarrierMesh;
    TestEqual(TEXT("Six ponies initially clickable"), CountClickablePonies(), 6);
    const FVector StandbyLocation = Carrier->GetRelativeLocation();
    const auto IsAtStandby = [Carrier, StandbyLocation]()
    {
        const FVector Position = Carrier->GetRelativeLocation();
        return FVector::Dist2D(Position, StandbyLocation) < 0.01f
            && FMath::Abs(Position.Z - StandbyLocation.Z) <= 2.01f;
    };
    for (const float BeforeJump : {0.12f, 0.48f})
    {
        Cells[Cell] = 2;
        Board->RefreshBoard(Level, Cells, true, Cell);
        Board->Tick(BeforeJump);
        Cells[Cell] = 0;
        Board->RefreshBoard(Level, Cells, true, Cell);
        Board->Tick(0.4f);
        TestTrue(TEXT("Canceling before the hop leaves the pony at home with no cloud"),
            IsAtStandby() && !Cloud->IsVisible());
        TestEqual(TEXT("Canceling before the hop restores six clickable ponies"), CountClickablePonies(), 6);
    }
    Board->PetPony(Colour);
    Board->Tick(0.23f);
    TestTrue(TEXT("Petting raises the standby pony"), Carrier->GetRelativeLocation().Z > StandbyLocation.Z);
    Cells[Cell] = 2;
    Board->RefreshBoard(Level, Cells, true, Cell);
    TestTrue(TEXT("Summoning during a petting hop starts from the ground"),
        Carrier->GetRelativeLocation().Equals(StandbyLocation));
    Board->Tick(AXiaomaHerdsman::SummonWindupSeconds * 0.5f);
    TestFalse(TEXT("Cloud waits for the cast"), Cloud->IsVisible());
    Board->Tick(0.22f);
    TestTrue(TEXT("Cloud approaches before the pony moves"), Cloud->IsVisible()
        && Carrier->GetRelativeLocation().Equals(StandbyLocation));
    TestEqual(TEXT("Pony switches to the squint at the hop"), CountVisible(TEXT("Pony_Face_Cloud")), 0);
    const FVector ApproachingCloud = Cloud->GetRelativeLocation();
    Board->Tick(0.17f);
    TestTrue(TEXT("Cloud drifts closer to the pony"),
        FVector::Dist2D(Cloud->GetRelativeLocation(), StandbyLocation) < FVector::Dist2D(ApproachingCloud, StandbyLocation));
    Board->Tick(0.09f);
    TestTrue(TEXT("Pony is still grounded with neutral eyes while crouching"),
        Carrier->GetRelativeLocation().Equals(StandbyLocation) && CountVisible(TEXT("Pony_Face_Cloud")) == 0);
    Board->Tick(0.21f);
    TestTrue(TEXT("Pony leaves the ground and jumps toward the cloud"),
        Carrier->GetRelativeLocation().Z > Cloud->GetRelativeLocation().Z + 30.f
        && FVector::Dist2D(StandbyLocation, Carrier->GetRelativeLocation()) > 10.f);
    TestEqual(TEXT("Pony is squinting during the boarding hop"), CountVisible(TEXT("Pony_Face_Cloud")), 1);
    const FVector MidHop = Carrier->GetRelativeLocation();
    const FVector DockedCloud = Cloud->GetRelativeLocation();
    Cells[Cell] = 0;
    Board->RefreshBoard(Level, Cells, true, Cell);
    Board->Tick(AXiaomaHerdsman::SummonWindupSeconds * 0.5f);
    TestTrue(TEXT("A recall during boarding holds the current pony and cloud positions"),
        Carrier->GetRelativeLocation().Equals(MidHop) && Cloud->GetRelativeLocation().Equals(DockedCloud));
    Cells[Cell] = 2;
    Board->RefreshBoard(Level, Cells, true, Cell);
    Cells[Cell] = 0;
    Board->RefreshBoard(Level, Cells, true, Cell);
    Board->Tick(AXiaomaHerdsman::SummonWindupSeconds * 0.5f);
    TestTrue(TEXT("Repeated reversals during the windup do not rewind the boarding hop"),
        Carrier->GetRelativeLocation().Equals(MidHop) && Cloud->GetRelativeLocation().Equals(DockedCloud));
    Cells[Cell] = 2;
    Board->RefreshBoard(Level, Cells, true, Cell);
    Board->Tick(AXiaomaHerdsman::SummonWindupSeconds + 0.40f);
    TestTrue(TEXT("Pony rides above the cloud"), FVector::Dist2D(Carrier->GetRelativeLocation(), Cloud->GetRelativeLocation()) < 0.1f);
    const FVector EarlierCloud = Cloud->GetRelativeLocation();
    const FVector Dest = Board->GetCellWorldLocation(FIntPoint(0, 0));
    const FVector Direct = (Dest - EarlierCloud).GetSafeNormal2D();
    Board->Tick(0.08f);
    const FVector CloudStep = Cloud->GetRelativeLocation() - EarlierCloud;
    TestTrue(TEXT("Cloud advances directly toward the target without a sideways bend"),
        FVector::DotProduct(CloudStep, Direct) > 0.f
        && FMath::Abs(FVector::CrossProduct(Direct, CloudStep).Z) < 0.01f);
    TestEqual(TEXT("One pony wears its cloud expression"), CountVisible(TEXT("Pony_Face_Cloud")), 1);
    TestEqual(TEXT("Five neutral ponies during flight"), CountVisible(TEXT("Pony_Face_Neutral")), 5);
    TestEqual(TEXT("Carrier cannot be clicked in flight"), CountClickablePonies(), 5);
    const auto* CloudFace = Meshes.FindByPredicate([](const UStaticMeshComponent* Mesh)
    {
        return Mesh->IsVisible() && Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetFName() == TEXT("Pony_Face_Cloud");
    });
    if (TestNotNull(TEXT("Cloud face visible in flight"), CloudFace))
    {
        const FVector PoseBeforeRecall = (*CloudFace)->GetComponentLocation();
        Cells[Cell] = 0;
        Board->RefreshBoard(Level, Cells, true, Cell);
        Board->Tick(AXiaomaHerdsman::SummonWindupSeconds * 0.5f);
        TestTrue(TEXT("Reversing a flight waits for the wand windup"),
            (*CloudFace)->GetComponentLocation().Equals(PoseBeforeRecall));
        const FQuat CloudBeforeTurn = Cloud->GetRelativeRotation().Quaternion();
        Board->Tick(AXiaomaHerdsman::SummonWindupSeconds * 0.5f + 0.016f);
        TestTrue(TEXT("Cloud turns gradually on the first frame of its return"),
            Cloud->GetRelativeRotation().Quaternion().AngularDistance(CloudBeforeTurn) < FMath::DegreesToRadians(12.f));
        float LargestTurn = 0.f;
        for (int32 Frame = 0; Frame < 30; ++Frame)
        {
            const float PreviousYaw = Carrier->GetRelativeRotation().Yaw;
            Board->Tick(0.016f);
            LargestTurn = FMath::Max(LargestTurn, FMath::Abs(FMath::FindDeltaAngleDegrees(
                PreviousYaw, Carrier->GetRelativeRotation().Yaw)));
        }
        TestTrue(TEXT("Pony heading stays continuous throughout the turn"), LargestTurn < 20.f);
        Board->Tick(1.f);
        Board->Tick(0.35f);
        TestTrue(TEXT("The completed return lands at standby and the cloud disperses"),
            IsAtStandby() && !Cloud->IsVisible());
    }
    Cells[Cell] = 2;
    Board->RefreshBoard(Level, Cells, true, Cell);
    Board->Tick(1.2f);
    Board->Tick(1.f);
    TestEqual(TEXT("Landing hands off to the clickable grid pony"), CountClickablePonies(), 6);
    Board->PetPony(Level.Regions[Cell]);
    Board->Tick(0.12f);
    TestEqual(TEXT("Petting produces a happy expression"), CountVisible(TEXT("Pony_Face_Happy")), 1);
    Cells[Cell] = 0;
    Board->RefreshBoard(Level, Cells, true, Cell);
    Board->Tick(0.65f);
    TestEqual(TEXT("Recall carries the pony off the board"), CountClickablePonies(), 5);
    Cells[Cell] = 2;
    Board->RefreshBoard(Level, Cells);
    TestEqual(TEXT("Restoring a board cancels the active flight"), CountClickablePonies(), 6);
    TestEqual(TEXT("Restoring resets faces"), CountVisible(TEXT("Pony_Face_Neutral")), 6);

    Cells[Cell] = 0;
    Board->RefreshBoard(Level, Cells);
    TArray<const UStaticMeshComponent*> WaitingPonies;
    WaitingPonies.Init(nullptr, 6);
    for (const UStaticMeshComponent* Mesh : Meshes)
    {
        const int32 WaitingColour = Board->FindPonyColour(Mesh);
        if (WaitingPonies.IsValidIndex(WaitingColour))
        {
            WaitingPonies[WaitingColour] = Mesh;
        }
    }
    if (!TestFalse(TEXT("All six pasture ponies can be tracked"), WaitingPonies.Contains(nullptr)))
    {
        World->DestroyWorld(false);
        return false;
    }
    UPoseableMeshComponent* GaitBodies[6] = {};
    TArray<USceneComponent*> PonyParts[6];
    const TInlineComponentArray<UPoseableMeshComponent*> PosedBodies(Board);
    TestEqual(TEXT("Only the six waiting pony carriers use the gait mesh"), PosedBodies.Num(), 6);
    const FName GaitBones[4] = {TEXT("leg_front_left"), TEXT("leg_front_right"),
        TEXT("leg_hind_left"), TEXT("leg_hind_right")};
    for (int32 Index = 0; Index < WaitingPonies.Num(); ++Index)
    {
        WaitingPonies[Index]->GetChildrenComponents(true, PonyParts[Index]);
        for (UPoseableMeshComponent* Body : PosedBodies)
        {
            if (Body->GetAttachParent() == WaitingPonies[Index])
            {
                GaitBodies[Index] = Body;
                break;
            }
        }
        if (!TestNotNull(TEXT("Waiting pony uses a poseable body"), GaitBodies[Index]))
        {
            World->DestroyWorld(false);
            return false;
        }
        TestTrue(TEXT("The visible gait body leaves clicking to the original body"),
            !WaitingPonies[Index]->bRenderInMainPass && GaitBodies[Index]->IsVisible()
            && GaitBodies[Index]->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
        for (FName Bone : GaitBones)
        {
            if (!TestTrue(TEXT("The gait body contains all four leg bones"), GaitBodies[Index]->GetBoneIndex(Bone) >= 0))
            {
                World->DestroyWorld(false);
                return false;
            }
        }
    }
    FVector GrazingPositions[6] = {};
    bool bSawDrinking[6] = {};
    bool bSawLegPhases[6] = {};
    bool bRestedWhileDrinking[6] = {};
    bool bStayedClearOfTroughs = true;
    bool bStayedOffBoard = true;
    bool bReachedSideMeadow[6] = {};
    bool bFollowedTerrain = true;
    float LargestPastureStep = 0.f;
    for (int32 Frame = 0; Frame < 1000; ++Frame)
    {
        FVector PreviousPositions[6];
        for (int32 Index = 0; Index < WaitingPonies.Num(); ++Index)
        {
            PreviousPositions[Index] = WaitingPonies[Index]->GetRelativeLocation();
        }
        Board->Tick(0.05f);
        for (int32 Index = 0; Index < WaitingPonies.Num(); ++Index)
        {
            const UStaticMeshComponent* Pony = WaitingPonies[Index];
            const FVector Position = Pony->GetRelativeLocation();
            const FVector PoseScale = Pony->GetRelativeScale3D();
            auto* GaitBody = GaitBodies[Index];
            const FReferenceSkeleton& Skeleton = GaitBody->GetSkinnedAsset()->GetRefSkeleton();
            float MaxSwing = 0.f;
            float MinSwing = 180.f;
            for (FName Bone : GaitBones)
            {
                const int32 BoneIndex = GaitBody->GetBoneIndex(Bone);
                const FQuat Rest = Skeleton.GetRefBonePose()[BoneIndex].GetRotation();
                const FQuat Current = GaitBody->GetBoneSpaceTransforms()[BoneIndex].GetRotation();
                const float Swing = FMath::RadiansToDegrees(Rest.AngularDistance(Current));
                MaxSwing = FMath::Max(MaxSwing, Swing);
                MinSwing = FMath::Min(MinSwing, Swing);
            }
            bSawLegPhases[Index] |= MaxSwing - MinSwing > 10.f
                && FVector::Dist2D(Position, PreviousPositions[Index]) > 0.75f;
            const bool bCrouching = PoseScale.Z < PoseScale.X * 0.90;
            const bool bOnGrass = Index < 3 ? Position.X < -95.f : Position.X > 655.f;
            LargestPastureStep = FMath::Max(LargestPastureStep,
                static_cast<float>(FVector::Dist(Position, PreviousPositions[Index])));
            // Only the two outer paths extend forward, and only from beyond the platform ends.
            bStayedClearOfTroughs &= Position.Y >= 792.f || Position.X < -120.f || Position.X > 680.f;
            FBox PonyBox = Pony->CalcBounds(Pony->GetComponentTransform()).GetBox();
            for (const USceneComponent* Part : PonyParts[Index])
            {
                if (const auto* MeshPart = Cast<UPrimitiveComponent>(Part); MeshPart && MeshPart->IsVisible())
                {
                    PonyBox += MeshPart->CalcBounds(MeshPart->GetComponentTransform()).GetBox();
                }
            }
            bStayedOffBoard &= PonyBox.Max.X < -90.f || PonyBox.Min.X > 650.f
                || PonyBox.Min.Y > 650.f || PonyBox.Max.Y < -90.f;
            bReachedSideMeadow[Index] |= Position.Y < 240.f
                && (Index == 0 ? Position.X < -145.f : Position.X > 705.f);
            if (Position.X < -74.f || Position.X > 634.f)
            {
                bFollowedTerrain &= Position.Z >= -45.01f && Position.Z <= -43.5f;
            }
            else if (Position.X > -26.f && Position.X < 586.f)
            {
                bFollowedTerrain &= Position.Z >= -28.01f && Position.Z <= -26.5f;
            }
            if (bOnGrass && bCrouching && FMath::IsNearlyEqual(Position.Z, -45.0, 0.01))
            {
                GrazingPositions[Index] = Position;
            }
            bSawDrinking[Index] |= Position.Y < 796.f && bCrouching
                && FMath::IsNearlyEqual(Position.Z, -28.0, 0.01)
                && FMath::Abs(FMath::FindDeltaAngleDegrees(Pony->GetRelativeRotation().Yaw, 180.f)) < 2.f;
            bRestedWhileDrinking[Index] |= bSawDrinking[Index] && Position.Y < 796.f && bCrouching
                && MaxSwing < 0.1f;
        }
    }
    for (int32 Index = 0; Index < WaitingPonies.Num(); ++Index)
    {
        TestFalse(FString::Printf(TEXT("Pony %d grazes beyond the platform edge"), Index), GrazingPositions[Index].IsZero());
        TestTrue(FString::Printf(TEXT("Pony %d returns to drink facing the trough"), Index), bSawDrinking[Index]);
        TestTrue(FString::Printf(TEXT("Pony %d walks with staggered leg poses"), Index), bSawLegPhases[Index]);
        TestTrue(FString::Printf(TEXT("Pony %d releases its gait pose while drinking"), Index), bRestedWhileDrinking[Index]);
        AddInfo(FString::Printf(TEXT("Pony %d grazing at %s"), Index, *GrazingPositions[Index].ToString()));
    }
    TestTrue(TEXT("Ponies settle at the height of the meadow and the platform"), bFollowedTerrain);
    TestTrue(FString::Printf(TEXT("The largest walking step is under 6 cm per sample (measured %.2f cm)"),
        LargestPastureStep), LargestPastureStep < 6.f);
    TestTrue(TEXT("Waiting ponies pass in front of the troughs only outside the platform"), bStayedClearOfTroughs);
    TestTrue(TEXT("Waiting pony bounds stay outside the entire board plinth on every sampled step"), bStayedOffBoard);
    TestTrue(TEXT("The outer ponies walk deep into the grass on both sides of the board"),
        bReachedSideMeadow[0] && bReachedSideMeadow[5]);

    const auto IsOnGrass = [Carrier, Colour]()
    {
        const FVector Position = Carrier->GetRelativeLocation();
        return (Colour < 3 ? Position.X < -95.f : Position.X > 655.f)
            && ((Colour != 0 && Colour != 5) || Position.Y < 300.f)
            && FMath::IsNearlyEqual(Position.Z, -45.0, 0.01);
    };
    for (int32 Frame = 0; Frame < 700 && !IsOnGrass(); ++Frame)
    {
        Board->Tick(0.05f);
    }
    const FVector AwayFromHome = Carrier->GetRelativeLocation();
    TestTrue(TEXT("Pony can be interacted with on the meadow"), IsOnGrass());
    Board->RefreshBoard(Level, Cells);
    TestTrue(TEXT("A silent board refresh preserves the pasture position"),
        Carrier->GetRelativeLocation().Equals(AwayFromHome));
    Board->PetPony(Colour);
    Board->Tick(0.23f);
    TestTrue(TEXT("Petting jumps at the pony's pasture position"),
        FVector::Dist2D(Carrier->GetRelativeLocation(), AwayFromHome) < 12.f
        && Carrier->GetRelativeLocation().Z > AwayFromHome.Z);
    Cells[Cell] = 2;
    Board->RefreshBoard(Level, Cells, true, Cell);
    TestTrue(TEXT("Summon starts from the pasture position"),
        FVector::Dist2D(Carrier->GetRelativeLocation(), AwayFromHome) < 2.f);
    Cells[Cell] = 0;
    Board->RefreshBoard(Level, Cells, true, Cell);
    TestTrue(TEXT("Canceling the summon returns the clickable pony to its pasture position"),
        FVector::Dist2D(Carrier->GetRelativeLocation(), AwayFromHome) < 2.f && CountClickablePonies() == 6);
    Cells[Cell] = 2;
    Board->RefreshBoard(Level, Cells, true, Cell);
    Board->Tick(2.2f);
    Cells[Cell] = 0;
    Board->RefreshBoard(Level, Cells, true, Cell);
    Board->Tick(2.2f);
    TestTrue(TEXT("A pony summoned from grass can be recalled to the platform"), IsAtStandby());
    Board->Tick(1.f);
    TestTrue(TEXT("After recall the pony rests at home before leaving again"), IsAtStandby());

    AXiaomaHerdsman* Herdsman = World->SpawnActor<AXiaomaHerdsman>();
    const TInlineComponentArray<USkeletalMeshComponent*> CharacterMeshes(Herdsman);
    USkeletalMeshComponent* const* VisualMesh = CharacterMeshes.FindByPredicate([](const USkeletalMeshComponent* Mesh)
    {
        return Mesh->GetFName() == TEXT("HerdsmanMesh");
    });
    USkeletalMeshComponent* Character = VisualMesh ? *VisualMesh : nullptr;
    TestTrue(TEXT("The normal game path selects Adventurer with its animation set"),
        Character && Character->GetSkeletalMeshAsset()
        && Character->GetSkeletalMeshAsset()->GetFName() == TEXT("Adventurer"));
    TestTrue(TEXT("Adventurer uses the calibrated gameplay scale"),
        Character && Character->GetRelativeScale3D().Equals(FVector(0.96f)));
    Herdsman->TeleportToCell(FIntPoint(2, 2));
    const FVector BeforeWalking = Herdsman->GetActorLocation();
    Herdsman->MoveForwardInput(1.f);
    Herdsman->Tick(0.25f);
    Herdsman->MoveForwardInput(0.f);
    TestEqual(TEXT("Base movement covers 57.5 cm in 0.25 s"),
        FVector::Dist2D(Herdsman->GetActorLocation(), BeforeWalking), 57.5, 0.01);
    if (Character)
    {
        UAnimSingleNodeInstance* Animation = Character->GetSingleNodeInstance();
        if (TestNotNull(TEXT("Adventurer uses a single-node animation instance"), Animation))
        {
            const UAnimationAsset* Run = Animation->GetCurrentAsset();
            TestTrue(TEXT("Full keyboard input plays the full-speed hop"),
                Run && Run->GetFName() == TEXT("RunHopA"));
        }
        TestTrue(TEXT("Adventurer uses the calibrated run cadence"),
            FMath::IsNearlyEqual(Character->GetPlayRate(), 230.f / (230.f * 0.96f), 0.01f));
        const FName RelaxedHands(TEXT("RelaxedHands"));
        const USkeletalMesh* Mesh = Character->GetSkeletalMeshAsset();
        TestTrue(TEXT("The Adventurer mesh contains the relaxed hand shape"),
            Mesh && Mesh->FindMorphTarget(RelaxedHands) != nullptr);
        TestEqual(TEXT("Full keyboard input relaxes both hands"), Character->GetMorphTarget(RelaxedHands), 1.f);
        Character->SetPosition(0.25f * 20.f / 24.f, false);
        const FVector BeforeSlowWalk = Herdsman->GetActorLocation();
        Herdsman->MoveForwardInput(0.4f);
        Herdsman->Tick(0.1f);
        const double ActualWalkSpeed = FVector::Dist2D(Herdsman->GetActorLocation(), BeforeSlowWalk) / 0.1;
        if (Animation)
        {
            const UAnimationAsset* Walk = Animation->GetCurrentAsset();
            TestTrue(TEXT("Partial input plays the slower hop"), Walk && Walk->GetFName() == TEXT("WalkHopA"));
        }
        TestTrue(TEXT("Walk cadence matches actual partial-input displacement"),
            FMath::IsNearlyEqual(Character->GetPlayRate() * 90.0 * 0.96, ActualWalkSpeed, 0.1));
        TestTrue(TEXT("Switching from run to walk preserves the foot phase"),
            FMath::IsNearlyEqual(Character->GetPosition(), 0.25f * 28.f / 24.f, 0.025f));
        TestEqual(TEXT("Slow movement also relaxes both hands"), Character->GetMorphTarget(RelaxedHands), 1.f);
        Herdsman->MoveForwardInput(0.f);
        Herdsman->Tick(0.1f);
        TestTrue(TEXT("Standing still switches back to idle"),
            FMath::IsNearlyEqual(Character->GetPlayRate(), 1.f));
        TestEqual(TEXT("Stopping restores the hand shape for interactions"), Character->GetMorphTarget(RelaxedHands), 0.f);
    }
    TInlineComponentArray<UStaticMeshComponent*> Props(Herdsman);
    UStaticMeshComponent* const* WandHandle = Props.FindByPredicate([](const UStaticMeshComponent* Mesh)
    {
        return Mesh->GetFName() == TEXT("WandHandle");
    });
    if (TestNotNull(TEXT("Wand attached to the casting hand"), WandHandle))
    {
        const USceneComponent* Wand = (*WandHandle)->GetAttachParent();
        TestTrue(TEXT("Wand uses Adventurer's right hand bone"), Wand && Character
            && Wand->GetAttachParent() == Character && Wand->GetAttachSocketName() == TEXT("hand_r"));
        TestFalse(TEXT("Wand hidden when idle"), (*WandHandle)->IsVisible());
        Herdsman->PlaySummonAnim();
        TestTrue(TEXT("Wand visible while casting"), (*WandHandle)->IsVisible());
        if (Character)
        {
            TestTrue(TEXT("Adventurer starts the custom cast at its wind-up"),
                FMath::IsNearlyZero(Character->GetPosition(), 0.01f));
        }
    }
    World->DestroyWorld(false);
    return true;
}

#endif
