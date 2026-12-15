#if WITH_DEV_AUTOMATION_TESTS

#include "XiaomaBoardActor.h"
#include "XiaomaHerdsman.h"
#include "Algo/Count.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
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
    TArray<uint8> Cells;
    Cells.Init(0, FXiaomaPuzzle::CellCount);
    Board->RefreshBoard(Level, Cells);

    TInlineComponentArray<UStaticMeshComponent*> Meshes(Board);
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

    AXiaomaHerdsman* Herdsman = World->SpawnActor<AXiaomaHerdsman>();
    Herdsman->TeleportToCell(FIntPoint(2, 2));
    const FVector BeforeWalking = Herdsman->GetActorLocation();
    Herdsman->MoveForwardInput(1.f);
    Herdsman->Tick(0.25f);
    Herdsman->MoveForwardInput(0.f);
    TestEqual(TEXT("Base movement covers 57.5 cm in 0.25 s"),
        FVector::Dist2D(Herdsman->GetActorLocation(), BeforeWalking), 57.5, 0.01);
    TInlineComponentArray<UStaticMeshComponent*> Props(Herdsman);
    UStaticMeshComponent* const* WandHandle = Props.FindByPredicate([](const UStaticMeshComponent* Mesh)
    {
        return Mesh->GetFName() == TEXT("WandHandle");
    });
    if (TestNotNull(TEXT("Wand attached to the casting hand"), WandHandle))
    {
        TestFalse(TEXT("Wand hidden when idle"), (*WandHandle)->IsVisible());
        Herdsman->PlaySummonAnim();
        TestTrue(TEXT("Wand visible while casting"), (*WandHandle)->IsVisible());
    }
    World->DestroyWorld(false);
    return true;
}

#endif
