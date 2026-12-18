#if WITH_DEV_AUTOMATION_TESTS

#include "XiaomaStele.h"
#include "XiaomaBoardActor.h"
#include "XiaomaBridge.h"
#include "XiaomaGate.h"
#include "XiaomaIceField.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXiaomaStelePresentationTest, "XiaomaLogic.Presentation.Stele",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXiaomaStelePresentationTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    AXiaomaStele* Stele = World->SpawnActor<AXiaomaStele>();
    FXiaomaSteleDef Def;
    Def.Cell = FIntPoint(1, 2);
    Def.Text = TEXT("Board guide");
    const FVector CellCenter(112.f, 224.f, 0.f);
    Stele->SetupStele(Def, CellCenter);

    const TInlineComponentArray<UStaticMeshComponent*> Meshes(Stele);
    UStaticMeshComponent* Marker = nullptr;
    FBox VisualBox(ForceInit);
    for (UStaticMeshComponent* Mesh : Meshes)
    {
        if (Mesh->GetStaticMesh())
        {
            VisualBox += Mesh->CalcBounds(Mesh->GetComponentTransform()).GetBox();
        }
        TestEqual(TEXT("The guide leaves gameplay traces clear"), Mesh->GetCollisionEnabled(),
            ECollisionEnabled::NoCollision);
        if (Mesh->GetFName() == TEXT("MarkerMesh"))
        {
            Marker = Mesh;
        }
    }
    TestTrue(TEXT("All board-guide geometry stays inside the tile"), VisualBox.IsValid
        && VisualBox.Min.X >= CellCenter.X - 56.f && VisualBox.Max.X <= CellCenter.X + 56.f
        && VisualBox.Min.Y >= CellCenter.Y - 56.f && VisualBox.Max.Y <= CellCenter.Y + 56.f
        && FMath::IsNearlyEqual(VisualBox.Min.Z, 8.0, 0.2) && VisualBox.Max.Z < 80.f);
    TestEqual(TEXT("The guide preserves the configured text"), Stele->GetText(), Def.Text);
    TestFalse(TEXT("Reading from a different cell is rejected"), Stele->TryInteract(FIntPoint::ZeroValue));
    if (TestNotNull(TEXT("Reading marker exists"), Marker) && TestTrue(TEXT("Reading marker has a mesh"), Marker->GetStaticMesh() != nullptr))
    {
        const FVector UnreadScale = Marker->GetRelativeScale3D();
        TestTrue(TEXT("The guide can be read from its cell"), Stele->TryInteract(Def.Cell) && Stele->WasRead());
        TestTrue(TEXT("The marker stays visible after reading"), Marker->IsVisible());
        const FVector ReadScale = Marker->GetRelativeScale3D();
        TestTrue(TEXT("Reading reduces marker size"), ReadScale.X < UnreadScale.X);
        TestTrue(TEXT("Reading a second time leaves the marker legible"),
            Stele->TryInteract(Def.Cell) && Marker->GetRelativeScale3D().Equals(ReadScale));
    }
    World->DestroyWorld(false);
    return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXiaomaBoardMechanismsTest, "XiaomaLogic.Presentation.BoardMechanisms",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXiaomaBoardMechanismsTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    AXiaomaBoardActor* Board = World->SpawnActor<AXiaomaBoardActor>();
    const FIntPoint Cell(1, 1);
    const FIntPoint Neighbour(1, 2);
    const FVector Center = Board->GetCellWorldLocation(Cell);

    AXiaomaBridge* Bridge = World->SpawnActor<AXiaomaBridge>();
    Bridge->SetupBridge(Cell, Center, Board, false);
    FBox Deck(ForceInit);
    for (const UStaticMeshComponent* Mesh : TInlineComponentArray<UStaticMeshComponent*>(Bridge))
    {
        if (Mesh->IsVisible() && Mesh->GetStaticMesh())
        {
            Deck += Mesh->CalcBounds(Mesh->GetComponentTransform()).GetBox();
        }
    }
    TestTrue(TEXT("The bridge rests on the tile and fits between its edges"), Deck.IsValid
        && FMath::IsNearlyEqual(Deck.Min.Z, Center.Z + 8.0, 1.1)
        && Deck.Min.X >= Center.X - 56.0 && Deck.Max.X <= Center.X + 56.0
        && Deck.Min.Y >= Center.Y - 56.0 && Deck.Max.Y <= Center.Y + 56.0);
    Bridge->OnHerdsmanEnterCell(Cell);
    TestFalse(TEXT("A bridge is passable while occupied"), Bridge->BlocksCell(Cell));
    Bridge->OnHerdsmanEnterCell(Neighbour);
    TestTrue(TEXT("A bridge blocks passage after collapse"), Bridge->IsCollapsed() && Bridge->BlocksCell(Cell));

    AXiaomaGate* Gate = World->SpawnActor<AXiaomaGate>();
    FXiaomaGateDef GateDef;
    GateDef.SwitchCell = Neighbour;
    Gate->SetupGate(GateDef, {Cell}, Board);
    TestTrue(TEXT("The closed fence still blocks the enclosed tile"), Gate->BlocksCell(Cell) && !Gate->BlocksCell(Neighbour));
    Gate->OnHerdsmanEnterCell(Neighbour);
    TestTrue(TEXT("The pressure plate still opens the fence"), Gate->IsOpen() && !Gate->BlocksCell(Cell));

    AXiaomaIceField* Ice = World->SpawnActor<AXiaomaIceField>();
    Ice->SetupIce({Cell, Neighbour, FIntPoint(2, 1), FIntPoint(4, 4)}, Board);
    int32 Links = 0;
    for (const UStaticMeshComponent* Mesh : TInlineComponentArray<UStaticMeshComponent*>(Ice))
    {
        if (Mesh->GetName().StartsWith(TEXT("IceLink")))
        {
            ++Links;
            const FBox Link = Mesh->CalcBounds(Mesh->GetComponentTransform()).GetBox();
            TestTrue(TEXT("Ice strips are recessed below the ice discs"), Link.Max.Z < Center.Z + 13.0);
        }
    }
    TestEqual(TEXT("Only adjacent ice tiles are connected"), Links, 2);
    World->DestroyWorld(false);
    return true;
}

#endif
