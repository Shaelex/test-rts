#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "RTSBullet.h"
#include "RTSGameMode.h"
#include "RTSPlayerController.h"
#include "RTSSoldier.h"
#include "RTSSquad.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"

namespace
{
    AStaticMeshActor* SpawnBlock(UWorld& World, const FVector& Location, const FRotator& Rotation, const FVector& Size)
    {
        AStaticMeshActor* Block = World.SpawnActor<AStaticMeshActor>(Location, Rotation);
        if (Block)
        {
            Block->SetMobility(EComponentMobility::Movable);
            Block->GetStaticMeshComponent()->SetStaticMesh(
                LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
            Block->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
            Block->SetActorScale3D(Size / 100.0);
        }
        return Block;
    }

    // Flies a rifle round straight down for one long step and reports whether it is still in the air.
    // A vertical shot cannot meet any soldier other than the one below it.
    bool DropBullet(UWorld& World, const FVector& Start, ERTSTeam Team)
    {
        ARTSBullet* Bullet = World.SpawnActor<ARTSBullet>(Start, FRotator::ZeroRotator);
        if (!Bullet)
        {
            return false;
        }
        Bullet->Launch(-FVector::UpVector, Team);
        Bullet->Tick(0.05f);
        const bool bFlying = IsValid(Bullet) && !Bullet->IsActorBeingDestroyed();
        if (bFlying)
        {
            Bullet->Destroy();
        }
        return bFlying;
    }

    class FVerifySquadBattle final : public IAutomationLatentCommand
    {
    public:
        explicit FVerifySquadBattle(FAutomationTestBase* InTest) : Test(InTest) {}

        bool Update() override
        {
            UWorld* World = nullptr;
            for (const FWorldContext& Context : GEngine->GetWorldContexts())
            {
                if (Context.WorldType == EWorldType::PIE)
                {
                    World = Context.World();
                    break;
                }
            }

            const ARTSGameMode* Mode = World ? World->GetAuthGameMode<ARTSGameMode>() : nullptr;
            ARTSPlayerController* Player = World ? Cast<ARTSPlayerController>(World->GetFirstPlayerController()) : nullptr;
            UNavigationSystemV1* Navigation = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
            // The battle needs a walkable way across the whole town, from one squad to the other.
            const UNavigationPath* Way = Mode && Player && Player->GetPawn() && Navigation && Mode->GetSoldiers().Num() > 0
                ? UNavigationSystemV1::FindPathToLocationSynchronously(World, FVector(-4450, 60, 0), FVector(4450, 60, 0))
                : nullptr;
            const bool bReady = Way && Way->IsValid() && !Way->IsPartial();

            if (bReady && !bRulesChecked)
            {
                bRulesChecked = true;
                return CheckRules(*World, *Mode, *Player);
            }
            if (bRulesChecked)
            {
                const ARTSSoldier* Chaser = Polish.IsValidIndex(0) ? Polish[0].Get() : nullptr;
                bool bAdvanced = false;
                for (int32 Index = 1; Index < Russian.Num(); ++Index)
                {
                    const ARTSSoldier* Enemy = Russian[Index].Get();
                    bAdvanced |= Enemy && Enemy->GetActorLocation().X < RussianStartX[Index] - 300.0;
                }
                if (bAdvanced && Chaser && Chaser->GetActorLocation().X > ChaserStartX + 200.0)
                {
                    Test->AddInfo(TEXT("The enemy squad advanced and the player's rifleman went after his target."));
                    return true;
                }
            }

            if (FPlatformTime::Seconds() - StartTime > 60.0)
            {
                Test->AddError(bRulesChecked ? TEXT("The enemy squad or the attacking rifleman did not advance.") :
                    TEXT("The squad map, its soldiers or the navigation did not become ready."));
                return true;
            }
            return false;
        }

    private:
        // Returns true when the test has to stop.
        bool CheckRules(UWorld& World, const ARTSGameMode& Mode, ARTSPlayerController& Player)
        {
            for (ARTSSoldier* Soldier : Mode.GetSoldiers())
            {
                (Soldier->GetTeam() == ERTSTeam::Poland ? Polish : Russian).Add(Soldier);
                Test->TestEqual(TEXT("Every rifleman starts with three health points"), Soldier->GetHealth(), 3);
            }
            if (!Test->TestEqual(TEXT("Three Polish riflemen"), Polish.Num(), 3) ||
                !Test->TestEqual(TEXT("Three Russian riflemen"), Russian.Num(), 3))
            {
                return true;
            }
            Test->TestTrue(TEXT("The squads start on opposite sides of the town"),
                Polish[0]->GetActorLocation().X < -4000.0 && Russian[0]->GetActorLocation().X > 4000.0);
            Test->TestTrue(TEXT("The player commands the Polish squad"), Mode.GetPlayerTeam() == ERTSTeam::Poland);

            const FVector Above(0, 0, 3000);
            const FVector Down = -FVector::UpVector;
            TArray<ARTSSoldier*> Selected;
            Test->TestTrue(TEXT("A click selects one Polish rifleman"),
                Player.SelectAlongRay(Polish[0]->GetActorLocation() + Above, Down) == Polish[0].Get() && Polish[0]->IsSelected());
            Test->TestNull(TEXT("A click on an enemy selects nobody"),
                Player.SelectAlongRay(Russian[0]->GetActorLocation() + Above, Down));
            Player.GetSelectedSoldiers(Selected);
            Test->TestTrue(TEXT("A click away from the squad clears the selection"), Selected.IsEmpty() && !Polish[0]->IsSelected());
            Test->TestFalse(TEXT("No order is accepted without a selection"), Player.OrderMoveAlongRay(FVector(-4450, 60, 3000), Down));

            Player.SelectAlongRay(Polish[1]->GetActorLocation() + Above, Down);
            Player.SelectAlongRay(Polish[2]->GetActorLocation() + Above, Down, true);
            Player.GetSelectedSoldiers(Selected);
            Test->TestEqual(TEXT("Shift adds a second rifleman to the selection"), Selected.Num(), 2);
            Test->TestTrue(TEXT("The selected riflemen accept a move order"),
                Player.OrderMoveAlongRay(FVector(-4450, 60, 3000), Down) && Polish[1]->IsMoving() && Polish[2]->IsMoving());
            Test->TestFalse(TEXT("The move order leaves the third rifleman in place"), Polish[0]->IsMoving());

            // One round takes one health point; an obstacle on the way stops the round.
            ARTSSoldier* Victim = Russian[0].Get();
            const FVector Muzzle = Victim->GetActorLocation() + FVector(0, 0, 400);
            Test->TestFalse(TEXT("A round stops in the enemy it reaches"), DropBullet(World, Muzzle, ERTSTeam::Poland));
            Test->TestEqual(TEXT("One hit takes one health point"), Victim->GetHealth(), 2);
            Test->TestTrue(TEXT("A round flies past its own side"), DropBullet(World, Muzzle, ERTSTeam::Russia));
            Test->TestEqual(TEXT("Own rounds do no harm"), Victim->GetHealth(), 2);
            AStaticMeshActor* Wall = SpawnBlock(World, Victim->GetActorLocation() + FVector(0, 0, 200), FRotator::ZeroRotator,
                FVector(300, 300, 30));
            Test->TestFalse(TEXT("A round stops on an obstacle"), DropBullet(World, Muzzle, ERTSTeam::Poland));
            Test->TestEqual(TEXT("The obstacle saves the soldier behind it"), Victim->GetHealth(), 2);
            if (Wall)
            {
                Wall->Destroy();
            }
            Victim->ApplyBulletHit();
            Victim->ApplyBulletHit();
            Test->TestTrue(TEXT("The third hit kills"), !Victim->IsAlive() && Mode.CountAlive(ERTSTeam::Russia) == 2);

            Player.SelectAlongRay(Polish[0]->GetActorLocation() + Above, Down);
            Test->TestTrue(TEXT("A right click on an enemy is an attack order"),
                Player.OrderMoveAlongRay(Russian[1]->GetActorLocation() + Above, Down));
            ChaserStartX = Polish[0]->GetActorLocation().X;
            for (const TWeakObjectPtr<ARTSSoldier>& Enemy : Russian)
            {
                RussianStartX.Add(Enemy->GetActorLocation().X);
            }
            return false;
        }

        FAutomationTestBase* Test;
        const double StartTime = FPlatformTime::Seconds();
        TArray<TWeakObjectPtr<ARTSSoldier>> Polish;
        TArray<TWeakObjectPtr<ARTSSoldier>> Russian;
        TArray<double> RussianStartX;
        double ChaserStartX = 0.0;
        bool bRulesChecked = false;
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSSquadBattleTest, "Project.RTS.Squad.Battle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRTSSquadBattleTest::RunTest(const FString& Parameters)
{
    if (!AutomationOpenMap(TEXT("/Game/Maps/SQUAD_3VS4")))
    {
        return false;
    }

    ADD_LATENT_AUTOMATION_COMMAND(FVerifySquadBattle(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSRifleRulesTest, "Project.RTS.Foundation.RifleRules",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRTSRifleRulesTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Transient world"), World))
    {
        return false;
    }

    ARTSSoldier* Pole = World->SpawnActor<ARTSSoldier>(FVector(0, 0, 92), FRotator::ZeroRotator);
    ARTSSoldier* Russian = World->SpawnActor<ARTSSoldier>(FVector(1000, 0, 92), FRotator::ZeroRotator);
    ARTSSoldier* Bystander = World->SpawnActor<ARTSSoldier>(FVector(0, 1000, 92), FRotator::ZeroRotator);
    if (TestTrue(TEXT("Soldiers spawn"), Pole && Russian && Bystander))
    {
        Pole->SetTeam(ERTSTeam::Poland);
        Russian->SetTeam(ERTSTeam::Russia);
        TestTrue(TEXT("Poland and Russia are enemies"), Pole->IsEnemyOf(*Russian) && Russian->IsEnemyOf(*Pole));
        TestFalse(TEXT("A soldier without a team is nobody's enemy"), Pole->IsEnemyOf(*Bystander) || Bystander->IsEnemyOf(*Pole));
        TestFalse(TEXT("A soldier is not his own enemy"), Pole->IsEnemyOf(*Pole));

        const FVector Muzzle = Pole->GetMuzzleLocation();
        const TOptional<double> Hit = Russian->GetBulletHitDistance(Muzzle, Muzzle + FVector(2000, 0, 0));
        TestTrue(TEXT("A straight shot enters the body at its near side"), Hit && FMath::IsNearlyEqual(*Hit, 970.0, 1.0));
        TestFalse(TEXT("A shot one metre to the side misses"),
            Russian->GetBulletHitDistance(Muzzle + FVector(0, 100, 0), Muzzle + FVector(2000, 100, 0)).IsSet());
        TestFalse(TEXT("A shot over the head misses"),
            Russian->GetBulletHitDistance(Muzzle + FVector(0, 0, 120), Muzzle + FVector(2000, 0, 120)).IsSet());
        TestFalse(TEXT("A shot that falls short misses"),
            Russian->GetBulletHitDistance(Muzzle, Muzzle + FVector(900, 0, 0)).IsSet());

        TestEqual(TEXT("A rifleman starts with three health points"), Russian->GetHealth(), ARTSSoldier::MaxHealth);
        Russian->ApplyBulletHit();
        TestTrue(TEXT("One hit takes one point"), Russian->GetHealth() == 2 && Russian->IsAlive());
        TestTrue(TEXT("A hit is remembered as contact"), Russian->GetTimeSinceHit() < 0.1f);
        Russian->ApplyBulletHit();
        Russian->ApplyBulletHit();
        TestTrue(TEXT("Three hits kill"), Russian->GetHealth() == 0 && !Russian->IsAlive());
        Russian->ApplyBulletHit();
        TestEqual(TEXT("Health does not go below zero"), Russian->GetHealth(), 0);
        Russian->SetSelected(true);
        TestFalse(TEXT("A fallen soldier cannot be selected"), Russian->IsSelected());
    }

    World->DestroyWorld(false);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSCoverSpotsTest, "Project.RTS.Foundation.CoverSpots",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRTSCoverSpotsTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Transient world"), World))
    {
        return false;
    }

    // A sandbag wall that runs north-south, as on the squad map.
    AStaticMeshActor* Wall = SpawnBlock(*World, FVector(0, 0, 52), FRotator(0, 90, 0), FVector(320, 56, 104));
    SpawnBlock(*World, FVector(500, 500, 52), FRotator::ZeroRotator, FVector(320, 56, 104));
    if (TestNotNull(TEXT("Wall"), Wall))
    {
        Wall->Tags.Add(TEXT("RTSCover"));
        TArray<TWeakObjectPtr<AActor>> Covers;
        RTSSquad::CollectCovers(*World, Covers);
        TestTrue(TEXT("Only tagged actors are cover"), Covers.Num() == 1 && Covers[0] == Wall);

        const FVector East(2000, 0, 0);
        TArray<RTSSquad::FCoverSpot> Spots;
        RTSSquad::FindCoverSpots(Covers, East, Spots);
        TestEqual(TEXT("A wall 320 cm long shelters three soldiers"), Spots.Num(), 3);
        for (const RTSSquad::FCoverSpot& Spot : Spots)
        {
            TestTrue(TEXT("The spot is on the ground behind the wall, away from the threat"),
                FMath::IsNearlyEqual(Spot.Location.X, -93.0, 1.0) && FMath::IsNearlyZero(Spot.Location.Z, 1.0) &&
                FMath::Abs(Spot.Location.Y) <= 135.0);
            TestTrue(TEXT("The wall shields the spot from the threat"), RTSSquad::IsShielded(Spot, East));
            TestFalse(TEXT("The wall does not shield the spot from behind"), RTSSquad::IsShielded(Spot, -East));
        }

        Spots.Reset();
        RTSSquad::FindCoverSpots(Covers, FVector(0, 2000, 0), Spots);
        TestEqual(TEXT("A wall seen end-on is no cover"), Spots.Num(), 0);
    }

    World->DestroyWorld(false);
    return true;
}

#endif
