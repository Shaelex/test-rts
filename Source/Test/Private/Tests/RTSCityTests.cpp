#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "NavigationSystem.h"
#include "RTSGameMode.h"
#include "RTSPlayerController.h"
#include "RTSSoldier.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"

namespace
{
    class FVerifyCityMovement final : public IAutomationLatentCommand
    {
    public:
        explicit FVerifyCityMovement(FAutomationTestBase* InTest) : Test(InTest) {}

        bool Update() override
        {
            const FVector GroundTarget(-260, 1100, 0);
            const FVector RoofTarget(-210, 795, 414);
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
            ARTSSoldier* Soldier = Mode ? Mode->GetSoldier() : nullptr;
            ARTSPlayerController* Player = World ? Cast<ARTSPlayerController>(World->GetFirstPlayerController()) : nullptr;
            UNavigationSystemV1* Navigation = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
            const APawn* CameraPawn = Player ? Player->GetPawn() : nullptr;
            const UCameraComponent* Camera = CameraPawn ? CameraPawn->FindComponentByClass<UCameraComponent>() : nullptr;
            FNavLocation NavGoal;
            if (Soldier && Camera && Navigation &&
                Navigation->ProjectPointToNavigation(GroundTarget, NavGoal, FVector(28, 28, 55)))
            {
                if (!bMoveOrdered)
                {
                    const FVector ViewDirection = Camera->GetForwardVector();
                    if (!Test->TestTrue(TEXT("Accept the movement order behind the building"),
                        Player->OrderMoveAlongRay(GroundTarget - ViewDirection * 3500.0, ViewDirection)))
                    {
                        return true;
                    }

                    Test->TestFalse(TEXT("Reject a movement order on a roof"),
                        Player->OrderMoveAlongRay(RoofTarget - ViewDirection * 3500.0, ViewDirection));
                    bMoveOrdered = true;
                }
                if (FVector::Dist2D(Soldier->GetActorLocation(), GroundTarget) < 70.0)
                {
                    Test->AddInfo(TEXT("The soldier reached the ground point beyond the building after the roof order was rejected."));
                    return true;
                }
            }

            if (FPlatformTime::Seconds() - StartTime > 20.0)
            {
                Test->AddError(bMoveOrdered ? TEXT("Soldier did not reach the ground point.") :
                    TEXT("The city, soldier, or navigable destination did not become ready."));
                return true;
            }
            return false;
        }

    private:
        FAutomationTestBase* Test;
        const double StartTime = FPlatformTime::Seconds();
        bool bMoveOrdered = false;
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSCityMovementTest, "Project.RTS.City.Movement",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRTSCityMovementTest::RunTest(const FString& Parameters)
{
    if (!AutomationOpenMap(TEXT("/Game/Maps/RTS_City")))
    {
        return false;
    }

    ADD_LATENT_AUTOMATION_COMMAND(FVerifyCityMovement(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
