#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RTSDestructionManager.h"
#include "RTSGameMode.h"
#include "RTSGrenade.h"
#include "RTSMasonryBuilding.h"
#include "RTSParkedVehicle.h"
#include "RTSPlayerController.h"
#include "RTSShockwave.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "UnrealClient.h"

namespace
{
    class FVerifyDistrict final : public IAutomationLatentCommand
    {
    public:
        explicit FVerifyDistrict(FAutomationTestBase* InTest) : Test(InTest) {}

        bool Update() override
        {
            if (FPlatformTime::Seconds() - StartTime > 12.0)
            {
                Test->AddError(TEXT("The district vehicle test timed out."));
                return true;
            }
            if (bWaitForCapture)
            {
                return !FScreenshotRequest::IsScreenshotRequested();
            }

            UWorld* World = AutomationCommon::GetAnyGameWorld();
            ARTSPlayerController* Player = World ? Cast<ARTSPlayerController>(World->GetFirstPlayerController()) : nullptr;
            const ARTSGameMode* GameMode = World ? World->GetAuthGameMode<ARTSGameMode>() : nullptr;
            ARTSDestructionManager* Destruction = GameMode ? GameMode->GetDestructionManager() : nullptr;
            if (!Player || !Player->GetPawn() || !Destruction)
            {
                return false;
            }
            if (CaptureDamageAt > 0.0)
            {
                if (World->GetTimeSeconds() >= CaptureDamageAt)
                {
                    CaptureRoofPreview(TEXT("Roofs-Damaged.png"));
                    bWaitForCapture = true;
                }
                return false;
            }

            if (!bDirectHitOrdered)
            {
                UCameraComponent* Camera = Player->GetPawn()->FindComponentByClass<UCameraComponent>();
                if (CaptureIntactAt == 0.0)
                {
                    Test->TestTrue(TEXT("The district begins with a wider camera"), Camera && Camera->OrthoWidth > 5200.0f);
                    if (bCaptureRoofs && Camera)
                    {
                        Player->GetPawn()->SetActorLocation(FVector(-1680, 765, 100));
                        Camera->SetOrthoWidth(2550.0f);
                        CaptureIntactAt = World->GetTimeSeconds() + 0.6;
                        return false;
                    }
                }
                if (World->GetTimeSeconds() < CaptureIntactAt)
                {
                    return false;
                }
                if (CaptureIntactAt > 0.0)
                {
                    CaptureRoofPreview(TEXT("Roofs-Intact.png"));
                }
                Test->TestEqual(TEXT("The district enables the tenfold grenade preset"), GameMode->GetGrenadeStrength(), 10.0f);
                int32 Buildings = 0;
                TSet<FName> RoofCoverings;
                bool bMetalRoofSlopes = false;
                for (TActorIterator<ARTSMasonryBuilding> Building(World); Building; ++Building)
                {
                    ++Buildings;
                    TInlineComponentArray<UStaticMeshComponent*> Components(*Building);
                    for (const UStaticMeshComponent* Component : Components)
                    {
                        if (Component->ComponentHasTag(TEXT("RTSRoofSection")) && Component->GetMaterial(0))
                        {
                            RoofCoverings.Add(Component->GetMaterial(0)->GetFName());
                            bMetalRoofSlopes |= Component->ComponentHasTag(TEXT("RTSMetalRoof")) &&
                                Component->GetUpVector().Y < -0.05;
                        }
                    }
                }
                Test->TestEqual(TEXT("The district has ten destructible buildings"), Buildings, 10);
                Test->TestTrue(TEXT("The district has felt, membrane, and ribbed metal coverings"),
                    RoofCoverings.Contains(TEXT("M_RoofFelt")) && RoofCoverings.Contains(TEXT("M_RoofMembrane")) &&
                    RoofCoverings.Contains(TEXT("M_RoofRibbed")));
                Test->TestTrue(TEXT("The metal roof sections form a pitched plane"), bMetalRoofSlopes);

                int32 Vehicles = 0;
                for (TActorIterator<ARTSParkedVehicle> Vehicle(World); Vehicle; ++Vehicle)
                {
                    ++Vehicles;
                    if (FMath::IsNearlyEqual(Vehicle->GetActorLocation().X, 170.0))
                    {
                        Target = *Vehicle;
                    }
                    else if (Vehicle->GetActorLocation().X < 0.0)
                    {
                        DistantVehicle = *Vehicle;
                    }
                }
                Test->TestEqual(TEXT("The district has three parked vehicles"), Vehicles, 3);
                if (!Test->TestNotNull(TEXT("The central vehicle is present"), Target.Get()))
                {
                    return true;
                }
                Grenade = ThrowFromAbove(*Player, Target->GetActorLocation() + FVector(0, 350, 0));
                bDirectHitOrdered = true;
                return !Test->TestNotNull(TEXT("A grenade can land in the street away from the vehicle"), Grenade.Get());
            }

            if (Grenade.IsValid() && !Grenade->HasDetonated())
            {
                return false;
            }

            if (!bWallHitOrdered)
            {
                if (Target.IsValid() && Target->GetHealth() == ARTSParkedVehicle::MaxHealth &&
                    TActorIterator<ARTSShockwave>(World))
                {
                    bSawTravelBeforeDamage = true;
                    return false;
                }
                if (Destruction->GetPendingBlastCount() > 0)
                {
                    return false;
                }
                Test->TestTrue(TEXT("The vehicle stays healthy until the wave travels to it"), bSawTravelBeforeDamage);
                if (!Test->TestTrue(TEXT("The wave wrecks the vehicle once it reaches it"),
                    Target.IsValid() && Target->GetHealth() == 0.0f))
                {
                    return true;
                }

                Test->TestTrue(TEXT("A distant vehicle stays at full health"),
                    DistantVehicle.IsValid() && DistantVehicle->GetHealth() == ARTSParkedVehicle::MaxHealth);
                BrokenBeforeWallHit = Destruction->GetBrokenPanelCount();
                bWallHitOrdered = true;
                return !Test->TestTrue(TEXT("Queue a tenfold detonation in front of the building"),
                    Destruction->QueueBlast(FRTSBlast{ FVector(0, 525, 72), -FVector::YAxisVector, GameMode->GetGrenadeStrength() }));
            }

            if (Destruction->GetPendingBlastCount() > 0)
            {
                return false;
            }
            if (!bMetalHitOrdered)
            {
                Test->TestTrue(TEXT("The test blast reaches more wall sections than a standard grenade"),
                    Destruction->GetBrokenPanelCount() - BrokenBeforeWallHit > 3);
                FHitResult Hit;
                World->LineTraceSingleByChannel(Hit, FVector(-2250, 800, 700), FVector(-2250, 800, 200), ECC_Visibility);
                if (!Test->TestTrue(TEXT("The workshop has a physical metal roof"), Hit.GetComponent() &&
                    Hit.GetComponent()->ComponentHasTag(TEXT("RTSMetalRoof"))))
                {
                    return true;
                }
                bMetalHitOrdered = true;
                return !Test->TestTrue(TEXT("The workshop roof accepts a test impact"), Destruction->QueueBlast(
                    FRTSBlast{Hit.ImpactPoint, Hit.ImpactNormal, GameMode->GetGrenadeStrength()}));
            }
            TInlineComponentArray<UStaticMeshComponent*> Pieces(Destruction);
            const UStaticMeshComponent* const* MetalFragment = Pieces.FindByPredicate([](const UStaticMeshComponent* Piece)
            {
                return Piece->ComponentHasTag(TEXT("RTSRoofFragment")) && Piece->ComponentHasTag(TEXT("RTSMetalRoof"));
            });
            if (!MetalFragment)
            {
                return false;
            }
            Test->TestTrue(TEXT("A detached metal fragment retains the ribbed material and its roof coordinates"),
                (*MetalFragment)->GetMaterial(0)->GetFName() == TEXT("M_RoofRibbed") &&
                (*MetalFragment)->GetCustomPrimitiveData().Data.Num() >= 4);
            if (bCaptureRoofs)
            {
                CaptureDamageAt = World->GetTimeSeconds() + 0.42;
                return false;
            }
            return true;
        }

    private:
        static void CaptureRoofPreview(const TCHAR* Filename)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / Filename),
                false, false);
        }

        static ARTSGrenade* ThrowFromAbove(ARTSPlayerController& Player, const FVector& Position)
        {
            return Player.ThrowGrenadeAlongRay(Position + FVector(0, 0, 3500), -FVector::UpVector);
        }

        FAutomationTestBase* Test;
        const double StartTime = FPlatformTime::Seconds();
        TWeakObjectPtr<ARTSParkedVehicle> Target;
        TWeakObjectPtr<ARTSParkedVehicle> DistantVehicle;
        TWeakObjectPtr<ARTSGrenade> Grenade;
        bool bDirectHitOrdered = false;
        bool bWallHitOrdered = false;
        bool bMetalHitOrdered = false;
        const bool bCaptureRoofs = FParse::Param(FCommandLine::Get(), TEXT("RTSRoofPreview"));
        bool bWaitForCapture = false;
        double CaptureIntactAt = 0.0;
        double CaptureDamageAt = 0.0;
        bool bSawTravelBeforeDamage = false;
        int32 BrokenBeforeWallHit = 0;
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSDistrictTest, "Project.RTS.District.Vehicles",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRTSDistrictTest::RunTest(const FString& Parameters)
{
    if (!AutomationOpenMap(TEXT("/Game/Maps/RTS_District")))
    {
        return false;
    }

    ADD_LATENT_AUTOMATION_COMMAND(FVerifyDistrict(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
