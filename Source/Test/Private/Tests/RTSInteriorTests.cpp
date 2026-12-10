#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "RTSDestructionEffects.h"
#include "RTSDestructionManager.h"
#include "RTSGameMode.h"
#include "RTSMasonryBuilding.h"
#include "RTSPlayerController.h"
#include "RTSShockwave.h"
#include "RTSSoldier.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"

namespace
{
    class FVerifyBuildingInterior final : public IAutomationLatentCommand
    {
    public:
        explicit FVerifyBuildingInterior(FAutomationTestBase* InTest) : Test(InTest) {}

        bool Update() override
        {
            UWorld* World = AutomationCommon::GetAnyGameWorld();
            ARTSGameMode* GameMode = World ? World->GetAuthGameMode<ARTSGameMode>() : nullptr;
            ARTSSoldier* Soldier = GameMode ? GameMode->GetSoldier() : nullptr;
            ARTSPlayerController* Player = World ? Cast<ARTSPlayerController>(World->GetFirstPlayerController()) : nullptr;
            if (FPlatformTime::Seconds() - StartTime > 12.0)
            {
                Test->AddError(TEXT("Timed out waiting for the district interior or navigation."));
                return true;
            }
            if (!Player || !Soldier)
            {
                return false;
            }
            if (VerifyCollapseAt > 0.0)
            {
                if (World->GetTimeSeconds() < VerifyCollapseAt)
                {
                    return false;
                }
                Test->TestTrue(TEXT("A detached upper slab falls and stops accepting move orders"), Landing.IsValid() &&
                    !Landing->ComponentHasTag(TEXT("RTSMoveSurface")) && Landing->GetComponentLocation().Z < LandingZ - 12.0);
                Test->AddInfo(FString::Printf(TEXT("Landing height %.1f -> %.1f, walkable tag after hit: %d."), LandingZ,
                    Landing.IsValid() ? Landing->GetComponentLocation().Z : -999.0,
                    Landing.IsValid() && Landing->ComponentHasTag(TEXT("RTSMoveSurface"))));
                Test->TestTrue(TEXT("The stairs fall after losing their upper landing"), TopStair.IsValid() &&
                    TopStair->GetComponentLocation().Z < TopStairZ - 12.0);
                const ARTSDestructionEffects* Effects = GameMode->GetDestructionEffects();
                Test->TestTrue(TEXT("The soot mark stays after the explosion effect"), Effects && Effects->GetSootMarkCount() > 0);
                return true;
            }
            if (UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))
            {
                return false;
            }
            if (UPrimitiveComponent* Body = MovingFurniture.Get())
            {
                if (World->GetTimeSeconds() < VerifyFurnitureAt)
                {
                    return false;
                }
                Test->TestTrue(TEXT("The wave moves a real piece of furniture away from the impulse"),
                    FVector::DotProduct(Body->GetComponentLocation() - FurnitureStart, FVector(0, -1, 0)) > 3.0);
                ARTSDestructionEffects* Effects = GameMode->GetDestructionEffects();
                Test->TestTrue(TEXT("Unshielded wood catches fire"), Effects && Effects->GetActiveFireCount() > 0);
                if (Effects)
                {
                    Effects->PlayExplosion(FRTSBlast{FVector(1000, 0, 2)});
                }
                const FVector LandingPoint(-939, 912, 0);
                FHitResult Hit;
                World->LineTraceSingleByChannel(Hit, LandingPoint + FVector(0, 0, 295),
                    LandingPoint + FVector(0, 0, 194), ECC_Visibility);
                Landing = Hit.GetComponent();
                if (!Test->TestTrue(TEXT("The upper stair landing has its own slab"), Landing.IsValid() &&
                    Landing->ComponentHasTag(TEXT("RTSInteriorDeck"))))
                {
                    return true;
                }
                LandingZ = Landing->GetComponentLocation().Z;
                TInlineComponentArray<UStaticMeshComponent*> Pieces(Hit.GetActor());
                for (UStaticMeshComponent* Piece : Pieces)
                {
                    if (Piece->ComponentHasTag(TEXT("RTSInteriorStairPiece")) && Piece->GetComponentLocation().Z > TopStairZ)
                    {
                        TopStairZ = Piece->GetComponentLocation().Z;
                        TopStair = Piece;
                    }
                }
                if (!Test->TestTrue(TEXT("The landing accepts a test impact"), GameMode->GetDestructionManager()->QueueBlast(
                    FRTSBlast{Hit.ImpactPoint, Hit.ImpactNormal})))
                {
                    return true;
                }
                VerifyCollapseAt = World->GetTimeSeconds() + 0.5;
                return false;
            }

            const FVector Sidewalk(-1180, 488, 13);
            const FVector Ground(-1180, 820, 5);
            const FVector UpstairsXY(-944, 830, 0);
            ARTSMasonryBuilding* Building = GameMode->FindInterior(Ground);
            if (!Test->TestNotNull(TEXT("The west residential block has a walkable interior"), Building))
            {
                return true;
            }
            FHitResult DeckHit;
            World->LineTraceSingleByChannel(DeckHit, UpstairsXY + FVector(0, 0, 349),
                UpstairsXY + FVector(0, 0, 121), ECC_Visibility);
            UPrimitiveComponent* Deck = DeckHit.GetComponent();
            if (!Test->TestTrue(TEXT("A separate upper deck has gameplay collision"),
                Deck && Deck->ComponentHasTag(TEXT("RTSMoveSurface")) && DeckHit.GetActor() == Building))
            {
                Test->AddInfo(FString::Printf(TEXT("Upper deck trace hit %s at %s."),
                    *GetNameSafe(Deck), *DeckHit.ImpactPoint.ToString()));
                return true;
            }

            const FVector Upper = DeckHit.ImpactPoint + FVector(0, 0, 1);

            UStaticMeshComponent* Roof = nullptr;
            TInlineComponentArray<UStaticMeshComponent*> Pieces(Building);
            for (UStaticMeshComponent* Piece : Pieces)
            {
                if (Piece->ComponentHasTag(TEXT("RTSRoofSection")))
                {
                    Roof = Piece;
                    break;
                }
            }
            if (!Test->TestNotNull(TEXT("The building retains its physical roof"), Roof))
            {
                return true;
            }
            const auto PutSoldierAt = [Soldier](const FVector& Feet)
            {
                Soldier->SetActorLocation(Feet + FVector(0, 0, Soldier->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()),
                    false, nullptr, ETeleportType::TeleportPhysics);
            };
            const FVector FromAbove(0, 0, 1100);
            if (!bClimbing)
            {
                const auto Reachable = [World, Soldier](const FVector& From, const FVector& To)
                {
                    const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(World, From, To, Soldier);
                    return Path && Path->IsValid() && !Path->IsPartial();
                };
                Test->TestTrue(TEXT("The doorway connects the sidewalk to the interior"), Reachable(Sidewalk, Ground));
                Test->TestTrue(TEXT("Navigation can plan a path from the interior to the upper floor"), Reachable(Ground, Upper));
                PutSoldierAt(Ground);
                Test->TestTrue(TEXT("A move order goes through the cutaway onto the ground floor"),
                    Player->OrderMoveAlongRay(Ground + FVector(68, 0, 0) + FromAbove, -FVector::UpVector));
                const FVector LowRayOrigin = Ground + FVector(405, 0, 80);
                const FVector LowRayTarget = Ground + FVector(55, 0, -6);
                FHitResult WallHit;
                World->LineTraceSingleByChannel(WallHit, LowRayOrigin, LowRayTarget, ECC_Visibility);
                Test->TestTrue(TEXT("A low translucent wall remains physically present"),
                    WallHit.GetActor() == Building && Building->GetWallPanelIndex(WallHit.GetComponent()) != INDEX_NONE);
                Test->TestTrue(TEXT("The command ray passes through a low translucent wall"),
                    Player->OrderMoveAlongRay(LowRayOrigin, (LowRayTarget - LowRayOrigin).GetSafeNormal()));
                Test->TestEqual(TEXT("The ground floor is selected"), Building->GetCutawayFloor(), 0);
                Test->TestTrue(TEXT("Roof and upper deck are translucent while physically present"),
                    Roof->GetMaterial(0)->GetFName() == TEXT("M_InteriorCutaway") &&
                    CastChecked<UStaticMeshComponent>(Deck)->GetMaterial(0)->GetFName() == TEXT("M_InteriorCutaway") &&
                    Roof->GetCollisionEnabled() != ECollisionEnabled::NoCollision);
                if (!Test->TestTrue(TEXT("The soldier accepts the stair movement order"), Soldier->MoveToGroundPoint(Upper)))
                {
                    return true;
                }
                bClimbing = true;
                return false;
            }
            if (Soldier->GetActorLocation().Z - Soldier->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() < Upper.Z - 7.0)
            {
                return false;
            }
            Player->OrderMoveAlongRay(Upper + FVector(-38, 0, 0) + FromAbove, -FVector::UpVector);
            Test->TestEqual(TEXT("The upper floor is selected when the soldier reaches it"), Building->GetCutawayFloor(), 1);
            Test->TestTrue(TEXT("The occupied deck returns to an opaque floor"),
                CastChecked<UStaticMeshComponent>(Deck)->GetMaterial(0)->GetFName() != TEXT("M_InteriorCutaway"));

            PutSoldierAt(Sidewalk);
            Test->TestFalse(TEXT("The closed roof rejects move orders after exit"),
                Player->OrderMoveAlongRay(Roof->GetComponentLocation() + FromAbove, -FVector::UpVector));
            Test->TestEqual(TEXT("The roof resets when the soldier leaves"), Building->GetCutawayFloor(), INDEX_NONE);
            Test->TestTrue(TEXT("The closed roof uses its original material"), Roof->GetMaterial(0)->GetFName() == TEXT("M_RoofFelt"));

            TInlineComponentArray<UPrimitiveComponent*> Components(Building);
            UPrimitiveComponent** Candidate = Components.FindByPredicate([](UPrimitiveComponent* Body)
            {
                return Body->ComponentHasTag(TEXT("RTSPhysicsFurniture")) &&
                    !Body->ComponentHasTag(TEXT("RTSUpperFurniture")) && Body->GetMass() < 25.0f;
            });
            if (!Test->TestTrue(TEXT("The coffee table is simulated as one body"),
                Candidate && (*Candidate)->IsSimulatingPhysics()))
            {
                return true;
            }
            MovingFurniture = *Candidate;
            FurnitureStart = (*Candidate)->GetComponentLocation();
            const FVector WaveOrigin = FurnitureStart + FVector(0, 74, 0);
            World->SpawnActor<ARTSShockwave>()->Launch(FRTSBlast{ WaveOrigin }, nullptr);
            VerifyFurnitureAt = World->GetTimeSeconds() + 0.30;
            return false;
        }

    private:
        FAutomationTestBase* Test;
        const double StartTime = FPlatformTime::Seconds();
        bool bClimbing = false;
        TWeakObjectPtr<UPrimitiveComponent> MovingFurniture;
        FVector FurnitureStart = FVector::ZeroVector;
        double VerifyFurnitureAt = 0.0;
        double VerifyCollapseAt = 0.0;
        TWeakObjectPtr<UPrimitiveComponent> Landing;
        TWeakObjectPtr<UStaticMeshComponent> TopStair;
        double LandingZ = 0.0;
        double TopStairZ = 0.0;
    };

    class FVerifyInteriorFireSpread final : public IAutomationLatentCommand
    {
    public:
        explicit FVerifyInteriorFireSpread(FAutomationTestBase* InTest) : Test(InTest) {}

        bool Update() override
        {
            if (FPlatformTime::Seconds() - StartTime > 18.0)
            {
                Test->AddError(TEXT("Interior fire spread did not complete."));
                return true;
            }
            UWorld* World = AutomationCommon::GetAnyGameWorld();
            ARTSGameMode* GameMode = World ? World->GetAuthGameMode<ARTSGameMode>() : nullptr;
            ARTSDestructionEffects* Effects = GameMode ? GameMode->GetDestructionEffects() : nullptr;
            if (!Effects)
            {
                return false;
            }
            if (IgnitionTime < 0.0)
            {
                ARTSMasonryBuilding* Building = GameMode->FindInterior(FVector(-1180, 820, 5));
                if (!Test->TestNotNull(TEXT("The test building has a wooden interior"), Building))
                {
                    return true;
                }
                for (const TWeakObjectPtr<UPrimitiveComponent>& Entry : Building->GetBurnableInteriors())
                {
                    UPrimitiveComponent* Item = Entry.Get();
                    if (Item && Item->ComponentHasTag(TEXT("RTSInteriorStairPiece")) &&
                        (!Stair.IsValid() || Item->GetComponentLocation().Z < Stair->GetComponentLocation().Z))
                    {
                        Stair = Item;
                    }
                    if (Item && Item->ComponentHasTag(TEXT("RTSPhysicsFurniture")) &&
                        !Item->ComponentHasTag(TEXT("RTSUpperFurniture")))
                    {
                        if (Item->GetMass() < 25.0f)
                        {
                            Source = Item;
                        }
                        else if (!Target.IsValid())
                        {
                            Target = Item;
                        }
                    }
                }
                if (!Test->TestTrue(TEXT("The test can track two wooden objects and a stair section"),
                    Source.IsValid() && Target.IsValid() && Stair.IsValid()))
                {
                    return true;
                }
                Source->SetSimulatePhysics(false);
                Target->SetSimulatePhysics(false);
                Source->SetWorldLocation(FVector(-1340, 805, 48));
                Target->SetWorldLocation(FVector(-1230, 800, 54));
                Effects->IgniteFurniture(*Source);
                IgnitionTime = World->GetTimeSeconds();
                return false;
            }

            const double Elapsed = World->GetTimeSeconds() - IgnitionTime;
            if (!bCheckedSpread && Elapsed >= 2.0)
            {
                Test->TestTrue(TEXT("An adjacent wooden object catches fire without a second blast"),
                    Target.IsValid() && Target->ComponentHasTag(TEXT("RTSBurningWood")));
                Test->TestTrue(TEXT("An adjacent wooden staircase catches fire"),
                    Stair.IsValid() && Stair->ComponentHasTag(TEXT("RTSBurningWood")));
                bCheckedSpread = true;
            }
            if (Elapsed < 7.7)
            {
                return false;
            }
            Test->TestTrue(TEXT("Burned-out wood and a burned stair are replaced by charred fragments"),
                (!Source.IsValid() || !Source->IsRegistered()) && (!Stair.IsValid() || !Stair->IsRegistered()) &&
                Effects->GetCharredPieceCount() >= 10);
            return true;
        }

    private:
        FAutomationTestBase* Test;
        const double StartTime = FPlatformTime::Seconds();
        TWeakObjectPtr<UPrimitiveComponent> Source;
        TWeakObjectPtr<UPrimitiveComponent> Target;
        TWeakObjectPtr<UPrimitiveComponent> Stair;
        double IgnitionTime = -1.0;
        bool bCheckedSpread = false;
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSInteriorTest, "Project.RTS.District.Interior",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRTSInteriorTest::RunTest(const FString& Parameters)
{
    if (!AutomationOpenMap(TEXT("/Game/Maps/RTS_District")))
    {
        return false;
    }

    ADD_LATENT_AUTOMATION_COMMAND(FVerifyBuildingInterior(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSInteriorFireSpreadTest, "Project.RTS.District.FireSpread",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRTSInteriorFireSpreadTest::RunTest(const FString& Parameters)
{
    if (!AutomationOpenMap(TEXT("/Game/Maps/RTS_District")))
    {
        return false;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FVerifyInteriorFireSpread(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
