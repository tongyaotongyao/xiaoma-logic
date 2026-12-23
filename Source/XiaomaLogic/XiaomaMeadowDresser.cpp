#include "XiaomaMeadowDresser.h"
#include "XiaomaMaterials.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RandomStream.h"

AXiaomaMeadowDresser::AXiaomaMeadowDresser()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickInterval = 1.f / 30.f;
    USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent = Root;
}

void AXiaomaMeadowDresser::BeginPlay()
{
    Super::BeginPlay();
    PopulateMeadow();
}

void AXiaomaMeadowDresser::PopulateMeadow()
{
    TArray<UHierarchicalInstancedStaticMeshComponent*> StaticGroups;
    auto CreateISMC = [this, &StaticGroups](const TCHAR* MeshPath, bool bCastShadow) -> UInstancedStaticMeshComponent*
    {
        UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, MeshPath);
        if (!Mesh)
        {
            return nullptr;
        }
        UHierarchicalInstancedStaticMeshComponent* ISMC = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
        ISMC->bAutoRebuildTreeOnInstanceChanges = false;
        ISMC->SetStaticMesh(Mesh);
        ISMC->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        ISMC->SetCanEverAffectNavigation(false);
        ISMC->SetCastShadow(bCastShadow);
        // Thin grass and flowers provide little occlusion for their depth-pass cost.
        ISMC->bUseAsOccluder = bCastShadow;
        ISMC->SetupAttachment(RootComponent);
        ISMC->RegisterComponent();
        AddInstanceComponent(ISMC);
        StaticGroups.Add(ISMC);
        return ISMC;
    };

    // 全局统一吉卜力翠绿风格化植被：短草、拂风草、三叶草、蕨类、花簇、风格化灌木与真树木铺满整个全局背景
    UInstancedStaticMeshComponent* QGrassShort = CreateISMC(TEXT("/Game/Quaternius/Nature/Grass_Common_Short.Grass_Common_Short"), false);
    UInstancedStaticMeshComponent* QGrassWispy = CreateISMC(TEXT("/Game/Quaternius/Nature/Grass_Wispy_Short.Grass_Wispy_Short"), false);
    UInstancedStaticMeshComponent* PHGrass = CreateISMC(TEXT("/Game/PolyHaven/grass_medium_02.grass_medium_02"), false);
    UInstancedStaticMeshComponent* QFern = CreateISMC(TEXT("/Game/Quaternius/Nature/Fern_1.Fern_1"), false);
    UInstancedStaticMeshComponent* Clover = CreateISMC(TEXT("/Game/Quaternius/Nature/Clover_1.Clover_1"), false);
    UInstancedStaticMeshComponent* QBush = CreateISMC(TEXT("/Game/Quaternius/Nature/Bush_Common.Bush_Common"), true);
    UInstancedStaticMeshComponent* QBushFlw = CreateISMC(TEXT("/Game/Quaternius/Nature/Bush_Common_Flowers.Bush_Common_Flowers"), true);

    UInstancedStaticMeshComponent* QTree1 = CreateISMC(TEXT("/Game/Quaternius/Nature/CommonTree_1.CommonTree_1"), true);
    UInstancedStaticMeshComponent* QTree2 = CreateISMC(TEXT("/Game/Quaternius/Nature/CommonTree_2.CommonTree_2"), true);
    UInstancedStaticMeshComponent* QTree3 = CreateISMC(TEXT("/Game/Quaternius/Nature/CommonTree_3.CommonTree_3"), true);

    // 已做 Color Dilation 去白边的野花簇
    UInstancedStaticMeshComponent* FlowerA = CreateISMC(TEXT("/Game/Quaternius/Nature/Flower_3_Group.Flower_3_Group"), false);
    UInstancedStaticMeshComponent* FlowerB = CreateISMC(TEXT("/Game/Quaternius/Nature/Flower_4_Group.Flower_4_Group"), false);

    UInstancedStaticMeshComponent* PathRound = CreateISMC(TEXT("/Game/Quaternius/Nature/RockPath_Round_Small_1.RockPath_Round_Small_1"), false);
    UInstancedStaticMeshComponent* PathSquare = CreateISMC(TEXT("/Game/Quaternius/Nature/RockPath_Square_Small_1.RockPath_Square_Small_1"), false);

    UInstancedStaticMeshComponent* TreePool[] = { QTree1, QTree2, QTree3 };

    constexpr float GroundZ = -45.0f;
    FRandomStream Rng(20261207);

    // 严格剔除遮罩：绝不允许任何植被长进棋盘、石板路、马厩木台、农舍、手推车或水井
    auto IsExcluded = [](float X, float Y) -> bool
    {
        if (X >= -95.f && X <= 655.f && Y >= -95.f && Y <= 655.f)
        {
            return true;
        }
        if (X >= 120.f && X <= 440.f && Y >= 630.f && Y <= 725.f)
        {
            return true;
        }
        if (X >= -90.f && X <= 650.f && Y >= 715.f && Y <= 920.f)
        {
            return true;
        }
        if (X >= -155.f && X <= 815.f && Y >= 920.f && Y <= 1520.f)
        {
            return true;
        }
        // 左侧手推车 (-595, 165) 与右侧水井 (1140, 115) 周边净空，防止树枝穿入推车或水井
        if (FVector2D::Distance(FVector2D(X, Y), FVector2D(-595.f, 165.f)) < 190.f)
        {
            return true;
        }
        if (FVector2D::Distance(FVector2D(X, Y), FVector2D(1140.f, 115.f)) < 180.f)
        {
            return true;
        }
        return false;
    };

    // Continue the flower beds into the two fence returns. The center and both pony lanes stay clear.
    FRandomStream BedRandom(20261222);
    for (const float CenterX : {-294.f, 854.f})
    {
        for (int32 Index = 0; Index < 22; ++Index)
        {
            const float X = CenterX + BedRandom.FRandRange(-37.f, 37.f);
            const float Y = 680.f + BedRandom.FRandRange(-29.f, 23.f);
            UInstancedStaticMeshComponent* Plant = Index % 3 == 0 ? FlowerA : (Index % 3 == 1 ? FlowerB : QFern);
            if (Plant)
            {
                const float Scale = BedRandom.FRandRange(0.35f, 0.55f);
                Plant->AddInstance(FTransform(FRotator(0.f, BedRandom.FRandRange(0.f, 360.f), 0.f),
                    FVector(X, Y, GroundZ), FVector(Scale)));
            }
        }
    }

    // Two low beds frame the stone path in the foreground of the open apron.
    for (const float CenterX : {38.f, 522.f})
    {
        for (int32 Index = 0; Index < 18; ++Index)
        {
            const float X = CenterX + BedRandom.FRandRange(-38.f, 38.f);
            const float Y = BedRandom.FRandRange(683.f, 716.f);
            UInstancedStaticMeshComponent* Plant = Index % 4 == 0 ? FlowerA : QGrassShort;
            if (Plant)
            {
                const float Scale = BedRandom.FRandRange(0.29f, 0.41f);
                Plant->AddInstance(FTransform(FRotator(0.f, BedRandom.FRandRange(0.f, 360.f), 0.f),
                    FVector(X, Y, GroundZ), FVector(Scale)));
            }
        }
    }

    // =========================================================================
    // 第一圈：贴边精修环（0 ~ 1.5m）—— 棋盘底座四边、马厩脚下点缀低矮草簇与三叶草
    // =========================================================================
    for (int32 Side = 0; Side < 4; ++Side)
    {
        for (int32 k = 0; k < 56; ++k)
        {
            float X = 0.f;
            float Y = 0.f;
            if (Side == 0)
            {
                X = Rng.FRandRange(-145.f, -97.f);
                Y = Rng.FRandRange(-105.f, 675.f);
            }
            else if (Side == 1)
            {
                X = Rng.FRandRange(657.f, 705.f);
                Y = Rng.FRandRange(-105.f, 675.f);
            }
            else if (Side == 2)
            {
                X = Rng.FRandRange(-115.f, 675.f);
                Y = Rng.FRandRange(-145.f, -97.f);
            }
            else
            {
                const bool bLeft = (k % 2 == 0);
                X = bLeft ? Rng.FRandRange(-165.f, -92.f) : Rng.FRandRange(652.f, 735.f);
                Y = Rng.FRandRange(660.f, 920.f);
            }
            if (PHGrass)
            {
                const float S = Rng.FRandRange(0.0068f, 0.0102f);
                PHGrass->AddInstance(FTransform(
                    FRotator(Rng.FRandRange(-3.f, 3.f), Rng.FRandRange(0.f, 360.f), Rng.FRandRange(-3.f, 3.f)),
                    FVector(X, Y, GroundZ - 1.f),
                    FVector(S, S, S * Rng.FRandRange(0.70f, 0.98f))));
            }
            if (Clover && k % 3 == 0)
            {
                const float CS = Rng.FRandRange(0.42f, 0.65f);
                Clover->AddInstance(FTransform(FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), FVector(X, Y, GroundZ), FVector(CS)));
            }
        }
    }

    // =========================================================================
    // 第二圈：庭院 + 全局背景铺满与棋盘周围同风格的茂盛植物（短草+拂风草+三叶草+蕨类+野花）
    // =========================================================================
    int32 YardGrassSpawned = 0;
    for (int32 i = 0; i < 4000 && YardGrassSpawned < 2200; ++i)
    {
        const float X = Rng.FRandRange(-410.f, 970.f);
        const float Y = Rng.FRandRange(-185.f, 925.f);
        if (IsExcluded(X, Y) || !PHGrass)
        {
            continue;
        }
        const float XY = Rng.FRandRange(0.0072f, 0.0115f);
        const float ZScale = Rng.FRandRange(0.0062f, 0.0098f);
        PHGrass->AddInstance(FTransform(
            FRotator(Rng.FRandRange(-4.f, 4.f), Rng.FRandRange(0.f, 360.f), Rng.FRandRange(-4.f, 4.f)),
            FVector(X, Y, GroundZ - 1.f),
            FVector(XY, XY, ZScale)));
        ++YardGrassSpawned;
    }

    // 全局背景高密度铺满（图二/图三同款风格化植被铺满整个远景视野，彻底消除空旷绿地）
    int32 OuterGrassSpawned = 0;
    for (int32 i = 0; i < 5600 && OuterGrassSpawned < 3600; ++i)
    {
        const float X = Rng.FRandRange(-1900.f, 2450.f);
        const float Y = Rng.FRandRange(-1250.f, 2450.f);
        if (IsExcluded(X, Y))
        {
            continue;
        }
        if (X > -395.f && X < 955.f && Y > -170.f && Y < 925.f)
        {
            continue;
        }
        const int32 Kind = OuterGrassSpawned % 5;
        if (Kind < 2 && QGrassShort)
        {
            const float GS = Rng.FRandRange(0.65f, 1.05f);
            QGrassShort->AddInstance(FTransform(
                FRotator(Rng.FRandRange(-4.f, 4.f), Rng.FRandRange(0.f, 360.f), Rng.FRandRange(-4.f, 4.f)),
                FVector(X, Y, GroundZ),
                FVector(GS, GS, GS * Rng.FRandRange(0.62f, 0.88f))));
        }
        else if (Kind == 2 && QGrassWispy)
        {
            const float WS = Rng.FRandRange(0.68f, 1.10f);
            QGrassWispy->AddInstance(FTransform(
                FRotator(Rng.FRandRange(-4.f, 4.f), Rng.FRandRange(0.f, 360.f), Rng.FRandRange(-4.f, 4.f)),
                FVector(X, Y, GroundZ),
                FVector(WS, WS, WS * Rng.FRandRange(0.65f, 0.90f))));
        }
        else if (Kind == 3 && Clover)
        {
            const float CS = Rng.FRandRange(0.60f, 0.95f);
            Clover->AddInstance(FTransform(FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), FVector(X, Y, GroundZ), FVector(CS)));
        }
        else if (QFern)
        {
            const float FS = Rng.FRandRange(0.55f, 0.90f);
            QFern->AddInstance(FTransform(FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), FVector(X, Y, GroundZ), FVector(FS)));
        }
        ++OuterGrassSpawned;
    }

    // 全局背景额外散布风格化野花与花灌木，与庭院边沿呼应
    for (int32 bg = 0; bg < 180; ++bg)
    {
        const float X = Rng.FRandRange(-1800.f, 2350.f);
        const float Y = Rng.FRandRange(-900.f, 2350.f);
        if (IsExcluded(X, Y) || (X > -450.f && X < 1010.f && Y > -220.f && Y < 950.f))
        {
            continue;
        }
        if (bg % 3 == 0)
        {
            UInstancedStaticMeshComponent* Flw = (bg % 6 == 0) ? FlowerB : FlowerA;
            if (Flw)
            {
                const float FS = Rng.FRandRange(0.50f, 0.82f);
                Flw->AddInstance(FTransform(FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), FVector(X, Y, GroundZ), FVector(FS)));
            }
        }
        else if (QBush && QBushFlw)
        {
            UInstancedStaticMeshComponent* B = (bg % 2 == 0) ? QBushFlw : QBush;
            const float BS = Rng.FRandRange(0.65f, 1.05f);
            B->AddInstance(FTransform(FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), FVector(X, Y, GroundZ), FVector(BS)));
        }
    }

    // 野花、蕨类与三叶草集中点缀在木栅栏脚下（左右/转角/房前），丰富底层植物色彩
    for (int32 f = 0; f < 96; ++f)
    {
        float X = 0.f;
        float Y = 0.f;
        const int32 Zone = f % 4;
        if (Zone == 0)
        {
            X = Rng.FRandRange(-440.f, -325.f);
            Y = Rng.FRandRange(-90.f, 640.f);
        }
        else if (Zone == 1)
        {
            X = Rng.FRandRange(885.f, 1005.f);
            Y = Rng.FRandRange(-90.f, 640.f);
        }
        else if (Zone == 2)
        {
            const bool bLeft = ((f / 4) % 2 == 0);
            X = bLeft ? Rng.FRandRange(-370.f, -110.f) : Rng.FRandRange(675.f, 935.f);
            Y = Rng.FRandRange(610.f, 915.f);
        }
        else
        {
            const bool bLeft = ((f / 4) % 2 == 0);
            X = bLeft ? Rng.FRandRange(-390.f, -35.f) : Rng.FRandRange(595.f, 955.f);
            Y = Rng.FRandRange(-215.f, -120.f);
        }
        if (IsExcluded(X, Y))
        {
            continue;
        }
        UInstancedStaticMeshComponent* Flw = (f % 3 == 0) ? FlowerB : FlowerA;
        if (Flw)
        {
            const float FS = Rng.FRandRange(0.42f, 0.68f);
            Flw->AddInstance(FTransform(FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), FVector(X, Y, GroundZ), FVector(FS)));
        }
        if (QFern && f % 2 == 0)
        {
            const float FrS = Rng.FRandRange(0.45f, 0.70f);
            QFern->AddInstance(FTransform(FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), FVector(X + 20.f, Y - 16.f, GroundZ), FVector(FrS)));
        }
        if (Clover && f % 2 == 1)
        {
            const float CS = Rng.FRandRange(0.45f, 0.72f);
            Clover->AddInstance(FTransform(FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), FVector(X - 18.f, Y + 14.f, GroundZ), FVector(CS)));
        }
    }

    // =========================================================================
    // 第三圈：栅栏之外的风格化真树木环绕框景（绝不侵入栅栏内、推车/水井或相机到棋盘视野）
    // =========================================================================
    for (int32 t = 0; t < 48; ++t)
    {
        const float Angle = (static_cast<float>(t) / 48.f) * 2.f * PI + Rng.FRandRange(-0.04f, 0.04f);
        const float RadX = Rng.FRandRange(1320.f, 2080.f);
        const float RadY = Rng.FRandRange(1260.f, 1980.f);
        const float X = 280.f + RadX * FMath::Cos(Angle);
        const float Y = 450.f + RadY * FMath::Sin(Angle);
        if (IsExcluded(X, Y))
        {
            continue;
        }
        if (X > -620.f && X < 1180.f && Y > -480.f && Y < 1580.f)
        {
            continue;
        }
        if (Y < -250.f && X > -560.f && X < 1120.f)
        {
            continue;
        }
        UInstancedStaticMeshComponent* Tree = TreePool[t % 3];
        if (Tree)
        {
            const float TS = Rng.FRandRange(0.82f, 1.15f);
            Tree->AddInstance(FTransform(FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), FVector(X, Y, GroundZ - 2.f), FVector(TS)));
        }
    }

    // 马厩与棋盘之间的暖泥土踏脚石
    struct FStoneSpot { float X; float Y; float Yaw; float Scale; bool bSquare; };
    const FStoneSpot Stones[] = {
        {170.f, 678.f, 15.f,  0.46f, false},
        {235.f, 692.f, -22.f, 0.52f, true},
        {295.f, 672.f, 40.f,  0.54f, false},
        {355.f, 695.f, 12.f,  0.48f, true},
        {410.f, 676.f, -35.f, 0.45f, false},
    };
    for (const FStoneSpot& St : Stones)
    {
        UInstancedStaticMeshComponent* Target = St.bSquare ? PathSquare : PathRound;
        if (Target)
        {
            Target->AddInstance(FTransform(FRotator(0.f, St.Yaw, 0.f), FVector(St.X, St.Y, GroundZ + 2.f), FVector(St.Scale, St.Scale, St.Scale * 0.6f)));
        }
    }

    // Fill the ground visible between the rear trees in the overview.
    FRandomStream BackdropRng(20261216);
    int32 BackdropPlants = 0;
    for (int32 Row = 0; Row < 4; ++Row)
    {
        for (int32 Cluster = 0; Cluster < 25; ++Cluster)
        {
            const float X = -1430.f + Cluster * 146.f + (Row % 2) * 66.f;
            const float Y = 1460.f + Row * 265.f;
            UInstancedStaticMeshComponent* Plants[] = {
                QGrassShort, QFern, Cluster % 3 == 0 ? QBushFlw : QBush,
                (Cluster + Row) % 2 == 0 ? FlowerA : FlowerB
            };
            for (UInstancedStaticMeshComponent* Plant : Plants)
            {
                const float PlantX = X + BackdropRng.FRandRange(-75.f, 75.f);
                const float PlantY = Y + BackdropRng.FRandRange(-95.f, 95.f);
                if (Plant && !IsExcluded(PlantX, PlantY))
                {
                    const float Scale = BackdropRng.FRandRange(0.85f, 1.15f);
                    Plant->AddInstance(FTransform(FRotator(0.f, BackdropRng.FRandRange(0.f, 360.f), 0.f),
                        FVector(PlantX, PlantY, GroundZ), FVector(Scale)));
                    ++BackdropPlants;
                }
            }
        }
    }

    struct FWagonBounds
    {
        FBox LocalBox;
        FMatrix WorldToLocal;
    };
    TArray<FWagonBounds> WagonBounds;
    for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
    {
        const UStaticMeshComponent* Component = It->GetStaticMeshComponent();
        const UStaticMesh* Mesh = Component ? Component->GetStaticMesh() : nullptr;
        if (Mesh && Mesh->GetFName() == TEXT("Prop_Wagon"))
        {
            WagonBounds.Add({Mesh->GetBoundingBox(), Component->GetComponentTransform().ToInverseMatrixWithScale()});
        }
    }
    int32 WagonPlantsRemoved = 0;
    for (UHierarchicalInstancedStaticMeshComponent* Group : StaticGroups)
    {
        if (Group != PathRound && Group != PathSquare && Group != QTree1 && Group != QTree2 && Group != QTree3)
        {
            TArray<int32> Intersections;
            const FBox PlantBounds = Group->GetStaticMesh()->GetBoundingBox();
            for (int32 Index = Group->GetInstanceCount() - 1; Index >= 0; --Index)
            {
                FTransform WorldTransform;
                if (Group->GetInstanceTransform(Index, WorldTransform, true)
                    && WagonBounds.ContainsByPredicate([&](const FWagonBounds& Wagon)
                    {
                        const FMatrix PlantToWagon = WorldTransform.ToMatrixWithScale() * Wagon.WorldToLocal;
                        return Wagon.LocalBox.Intersect(PlantBounds.TransformBy(PlantToWagon));
                    }))
                {
                    Intersections.Add(Index);
                }
            }
            if (!Intersections.IsEmpty())
            {
                Group->RemoveInstances(Intersections, true);
                WagonPlantsRemoved += Intersections.Num();
            }
        }
        Group->bAutoRebuildTreeOnInstanceChanges = true;
        Group->BuildTreeIfOutdated(false, true);
    }
    UE_LOG(LogTemp, Display, TEXT("MEADOW_WAGON_CLEARANCE wagons=%d removed_plants=%d"),
        WagonBounds.Num(), WagonPlantsRemoved);

    UE_LOG(LogTemp, Display, TEXT("MEADOW_DENSITY yard=%d outer=%d backdrop=%d"),
        YardGrassSpawned, OuterGrassSpawned, BackdropPlants);

    // =========================================================================
    // 环境氛围动效：48 颗飘浮暖金花粉光点 + 3 只外围盘旋小蝴蝶
    // =========================================================================
    UStaticMesh* SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UMaterialInterface* StylizedMat = XiaomaMaterials::LoadStylizedBase();

    if (SphereMesh && StylizedMat)
    {
        PollenISMC = NewObject<UInstancedStaticMeshComponent>(this);
        PollenISMC->SetStaticMesh(SphereMesh);
        PollenISMC->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        PollenISMC->SetCastShadow(false);
        PollenISMC->SetupAttachment(RootComponent);
        PollenISMC->RegisterComponent();
        AddInstanceComponent(PollenISMC);

        UMaterialInstanceDynamic* PollenMat = UMaterialInstanceDynamic::Create(StylizedMat, this);
        PollenMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.90f, 0.45f));
        PollenMat->SetScalarParameterValue(TEXT("RimStrength"), 0.95f);
        PollenISMC->SetMaterial(0, PollenMat);

        PollenBases.SetNum(48);
        for (int32 p = 0; p < 48; ++p)
        {
            const float X = Rng.FRandRange(-260.f, 820.f);
            const float Y = Rng.FRandRange(-160.f, 880.f);
            const float Z = Rng.FRandRange(55.f, 225.f);
            const float S = Rng.FRandRange(0.032f, 0.060f);
            PollenBases[p] = FTransform(FRotator::ZeroRotator, FVector(X, Y, Z), FVector(S));
            PollenISMC->AddInstance(PollenBases[p]);
        }
    }

    // 升级后的风格化蝴蝶：上下双翅带尾突 + 细身触角，3 种柔和花纹材质
    {
        UStaticMesh* WingAsset = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Props/ButterflyWingL.ButterflyWingL"));
        UStaticMesh* BodyAsset = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Props/ButterflyBody.ButterflyBody"));
        const TCHAR* WingMatPaths[3] = {
            TEXT("/Game/Materials/MI_Butterfly_Yellow.MI_Butterfly_Yellow"),
            TEXT("/Game/Materials/MI_Butterfly_SkyBlue.MI_Butterfly_SkyBlue"),
            TEXT("/Game/Materials/MI_Butterfly_PinkWhite.MI_Butterfly_PinkWhite")
        };
        const FVector Centers[3] = {
            FVector(-140.f, 260.f, 118.f),
            FVector(710.f, 340.f, 128.f),
            FVector(280.f, 690.f, 114.f)
        };
        for (int32 b = 0; b < 3; ++b)
        {
            FButterfly Bf;
            Bf.Center = Centers[b];
            Bf.RadiusX = 140.f + b * 25.f;
            Bf.RadiusY = 175.f - b * 18.f;
            Bf.BaseZ = Centers[b].Z;
            Bf.Speed = 0.48f + b * 0.10f;
            Bf.Phase = b * 2.1f;
            Bf.WingScale = 0.36f + (b == 1 ? 0.04f : 0.f);

            UMaterialInterface* WingMat = LoadObject<UMaterialInterface>(nullptr, WingMatPaths[b]);
            if (!WingMat && StylizedMat)
            {
                WingMat = StylizedMat;
            }

            if (BodyAsset)
            {
                UStaticMeshComponent* BodyComp = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("ButterflyBody_%d"), b));
                BodyComp->SetStaticMesh(BodyAsset);
                BodyComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                BodyComp->SetCastShadow(false);
                BodyComp->SetupAttachment(RootComponent);
                BodyComp->RegisterComponent();
                AddInstanceComponent(BodyComp);
                Bf.BodyMesh = BodyComp;
            }

            auto MakeWing = [&](const TCHAR* Name) -> UStaticMeshComponent*
            {
                UStaticMeshComponent* W = NewObject<UStaticMeshComponent>(this, Name);
                W->SetStaticMesh(WingAsset ? WingAsset : CubeMesh);
                if (WingMat)
                {
                    W->SetMaterial(0, WingMat);
                }
                W->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                W->SetCastShadow(false);
                W->SetupAttachment(RootComponent);
                W->RegisterComponent();
                AddInstanceComponent(W);
                return W;
            };
            Bf.LeftWing = MakeWing(*FString::Printf(TEXT("ButterflyL_%d"), b));
            Bf.RightWing = MakeWing(*FString::Printf(TEXT("ButterflyR_%d"), b));
            Butterflies.Add(Bf);
        }
    }

    // 新增轻量级飘落花瓣 / 落叶系统（40 片，严格避开棋盘正上方核心区域以免遮挡视线）
    if (UStaticMesh* PetalMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Props/Petal3D.Petal3D")))
    {
        PetalISMC = NewObject<UInstancedStaticMeshComponent>(this, TEXT("FallingPetalISMC"));
        PetalISMC->SetStaticMesh(PetalMesh);
        PetalISMC->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        PetalISMC->SetCastShadow(false);
        PetalISMC->SetupAttachment(RootComponent);
        PetalISMC->RegisterComponent();
        AddInstanceComponent(PetalISMC);
        SetUseAutumnLeaves(bUseAutumnLeaves);

        FallingPetals.Reset();
        constexpr int32 TotalPetals = 40;
        for (int32 i = 0; i < TotalPetals; ++i)
        {
            // 在棋盘四周草地与木台上空采样，剔除棋盘正上方 [-90, 670] x [-90, 670] 核心区
            float PX = 0.f;
            float PY = 0.f;
            for (int32 Attempt = 0; Attempt < 24; ++Attempt)
            {
                PX = Rng.FRandRange(-520.f, 1080.f);
                PY = Rng.FRandRange(-420.f, 1060.f);
                const bool bOverBoard = (PX > -90.f && PX < 670.f && PY > -90.f && PY < 670.f);
                if (!bOverBoard)
                {
                    break;
                }
            }
            FFallingPetal P;
            P.SpawnOrigin = FVector(PX, PY, Rng.FRandRange(340.f, 520.f));
            P.FallSpeed = Rng.FRandRange(38.f, 62.f);
            P.DriftX = Rng.FRandRange(14.f, 28.f);
            P.DriftY = Rng.FRandRange(-20.f, -8.f);
            P.SwirlRadius = Rng.FRandRange(18.f, 36.f);
            P.SwirlSpeed = Rng.FRandRange(1.2f, 2.2f);
            P.Phase = Rng.FRandRange(0.f, 6.283f);
            P.BaseScale = Rng.FRandRange(0.36f, 0.56f);
            P.CycleHeight = P.SpawnOrigin.Z - 16.f;
            FallingPetals.Add(P);
            PetalISMC->AddInstance(FTransform(FRotator::ZeroRotator, P.SpawnOrigin, FVector(P.BaseScale)));
        }
    }
}

void AXiaomaMeadowDresser::SetUseAutumnLeaves(bool bAutumn)
{
    bUseAutumnLeaves = bAutumn;
    if (!PetalISMC)
    {
        return;
    }
    const TCHAR* MatPath = bUseAutumnLeaves
        ? TEXT("/Game/Materials/MI_Falling_AutumnLeaf.MI_Falling_AutumnLeaf")
        : TEXT("/Game/Materials/MI_Falling_SpringPetal.MI_Falling_SpringPetal");
    if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, MatPath))
    {
        PetalISMC->SetMaterial(0, Mat);
    }
}

void AXiaomaMeadowDresser::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const float Time = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;

    // 花粉光点缓慢漂浮
    if (PollenISMC && PollenISMC->IsVisible() && PollenBases.Num() > 0)
    {
        TArray<FTransform, TInlineAllocator<48>> PUpdated;
        PUpdated.SetNumUninitialized(PollenBases.Num());
        for (int32 i = 0; i < PollenBases.Num(); ++i)
        {
            const FVector Base = PollenBases[i].GetLocation();
            const float Ph = Time * 0.9f + i * 0.7f;
            const FVector Pos = Base + FVector(FMath::Sin(Ph) * 18.f, FMath::Cos(Ph * 0.8f) * 18.f, FMath::Sin(Ph * 1.3f) * 14.f);
            PUpdated[i] = FTransform(FRotator::ZeroRotator, Pos, PollenBases[i].GetScale3D());
        }
        PollenISMC->BatchUpdateInstancesTransforms(0, MakeArrayView(PUpdated), false, false, false);
    }

    // 蝴蝶沿椭圆/8字轨迹飞舞与自然舒展扇翅（带蝶身触角 + 镜像双翅）
    for (const FButterfly& Bf : Butterflies)
    {
        if (!Bf.LeftWing || !Bf.RightWing)
        {
            continue;
        }
        const float T = Time * Bf.Speed + Bf.Phase;
        const FVector Pos(
            Bf.Center.X + FMath::Sin(T) * Bf.RadiusX,
            Bf.Center.Y + FMath::Sin(T * 2.f) * (Bf.RadiusY * 0.55f),
            Bf.BaseZ + FMath::Sin(T * 3.1f) * 18.f);
        const float VelX = FMath::Cos(T) * Bf.RadiusX * Bf.Speed;
        const float VelY = FMath::Cos(T * 2.f) * Bf.RadiusY * 1.1f * Bf.Speed;
        const float HeadingYaw = FMath::RadiansToDegrees(FMath::Atan2(VelY, VelX));
        const float Flap = 8.f + FMath::Sin(Time * 16.f + Bf.Phase) * 34.f;
        const float S = Bf.WingScale;

        if (Bf.BodyMesh)
        {
            Bf.BodyMesh->SetRelativeLocationAndRotation(Pos, FRotator(6.f, HeadingYaw, 0.f));
            Bf.BodyMesh->SetRelativeScale3D(FVector(S));
        }
        // 左翅向 -Y 展开，右翅通过 Y 负缩放精确对称向 +Y 展开，枢轴居中贴合蝶身
        Bf.LeftWing->SetRelativeLocationAndRotation(Pos, FRotator(6.f, HeadingYaw, Flap));
        Bf.LeftWing->SetRelativeScale3D(FVector(S, S, S));
        Bf.RightWing->SetRelativeLocationAndRotation(Pos, FRotator(6.f, HeadingYaw, -Flap));
        Bf.RightWing->SetRelativeScale3D(FVector(S, -S, S));
    }

    // 轻量级春日花瓣 / 秋日落叶飘落（斜向微风 + 螺旋摆动 + 落地渐隐）
    if (PetalISMC && FallingPetals.Num() > 0)
    {
        TArray<FTransform, TInlineAllocator<40>> Updated;
        Updated.SetNumUninitialized(FallingPetals.Num());
        for (int32 i = 0; i < FallingPetals.Num(); ++i)
        {
            const FFallingPetal& P = FallingPetals[i];
            const float CycleDur = FMath::Max(1.f, P.CycleHeight / P.FallSpeed);
            const float LocalT = FMath::Fmod(Time + P.Phase * 2.5f, CycleDur);
            const float Progress = LocalT / CycleDur; // 0(高空) -> 1(落地)
            const float Z = P.SpawnOrigin.Z - Progress * P.CycleHeight;
            const float SwirlAng = LocalT * P.SwirlSpeed + P.Phase;
            const float X = P.SpawnOrigin.X + P.DriftX * LocalT + FMath::Sin(SwirlAng) * P.SwirlRadius;
            const float Y = P.SpawnOrigin.Y + P.DriftY * LocalT + FMath::Cos(SwirlAng * 0.85f) * P.SwirlRadius;
            const FRotator Rot(
                FMath::Sin(SwirlAng * 1.4f) * 32.f,
                FMath::RadiansToDegrees(SwirlAng * 1.1f),
                FMath::Cos(SwirlAng * 1.2f) * 26.f);
            // 顶部淡入 8% 与落地前渐隐 15%
            float Fade = 1.f;
            if (Progress < 0.08f)
            {
                Fade = Progress / 0.08f;
            }
            else if (Progress > 0.85f)
            {
                Fade = FMath::Clamp((1.f - Progress) / 0.15f, 0.f, 1.f);
            }
            Updated[i] = FTransform(Rot, FVector(X, Y, Z), FVector(P.BaseScale * Fade));
        }
        PetalISMC->BatchUpdateInstancesTransforms(0, MakeArrayView(Updated), false, false, false);
    }
}
