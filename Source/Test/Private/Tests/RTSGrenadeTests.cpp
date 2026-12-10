#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Engine/World.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RTSBlast.h"
#include "RTSDestructionEffects.h"
#include "RTSGameMode.h"
#include "RTSGrenade.h"
#include "RTSParkedVehicle.h"
#include "RTSPlayerController.h"
#include "RTSShockwave.h"
#include "RTSSoldier.h"
#include "RTSWavePath.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "UnrealClient.h"

namespace
{
    class FVerifyGrenadeThrow final : public IAutomationLatentCommand
    {
    public:
        explicit FVerifyGrenadeThrow(FAutomationTestBase* InTest) : Test(InTest) {}

        bool Update() override
        {
            const FVector GroundTarget(200, -175, 0);
            if (FPlatformTime::Seconds() - StartTime > 10.0)
            {
                Test->AddError(TEXT("The grenade throw did not finish in time."));
                return true;
            }
            if (bSootCaptured)
            {
                return !FScreenshotRequest::IsScreenshotRequested();
            }

            if (!bLaunched)
            {
                const UWorld* World = AutomationCommon::GetAnyGameWorld();
                ARTSPlayerController* Player = World ? Cast<ARTSPlayerController>(World->GetFirstPlayerController()) : nullptr;
                if (!Player)
                {
                    return false;
                }
                if (bPreviewSoot)
                {
                    if (PreviewBeforeAt < 0.0 && Player->GetPawn())
                    {
                        if (UCameraComponent* Camera = Player->GetPawn()->FindComponentByClass<UCameraComponent>())
                        {
                            Player->GetPawn()->SetActorLocation(GroundTarget);
                            Camera->SetOrthoWidth(1100.0f);
                            PreviewBeforeAt = World->GetTimeSeconds() + 0.5;
                        }
                    }
                    if (World->GetTimeSeconds() < PreviewBeforeAt)
                    {
                        return false;
                    }
                    CaptureSoot(TEXT("Soot-Before.png"));
                }

                Test->TestNull(TEXT("A click outside the city does not throw a grenade"),
                    Player->ThrowGrenadeAlongRay(FVector(3000, 3000, 3500), -FVector::UpVector));
                ARTSGrenade* Spawned = Player->ThrowGrenadeAlongRay(
                    GroundTarget + FVector(0, 0, 3500), -FVector::UpVector);
                if (!Test->TestNotNull(TEXT("A ground click launches a grenade"), Spawned))
                {
                    return true;
                }

                const ARTSSoldier* Soldier = Cast<ARTSSoldier>(Spawned->GetOwner());
                Test->TestTrue(TEXT("The grenade starts at the soldier"), Soldier &&
                    FVector::Dist(Spawned->GetActorLocation(), Soldier->GetActorLocation()) < 100.0);
                LaunchHeight = Spawned->GetActorLocation().Z;
                Grenade = Spawned;
                bLaunched = true;
                return false;
            }

            if (const ARTSGrenade* ActiveGrenade = Grenade.Get())
            {
                if (!ActiveGrenade->HasDetonated())
                {
                    bSawArc |= ActiveGrenade->GetActorLocation().Z > LaunchHeight + 50.0;
                }
                else if (!bSawExplosion)
                {
                    Test->TestTrue(TEXT("The grenade explodes at the clicked ground point"),
                        FVector::Dist(ActiveGrenade->GetActorLocation(), GroundTarget) < 20.0);
                    const ARTSGameMode* Mode = ActiveGrenade->GetWorld()->GetAuthGameMode<ARTSGameMode>();
                    const ARTSDestructionEffects* Effects = Mode ? Mode->GetDestructionEffects() : nullptr;
                    Test->TestTrue(TEXT("The explosion spawns dust and smoke"),
                        Effects && Effects->GetExplosionCount() == 1 && Effects->GetActivePuffCount() > 0);
                    Test->TestTrue(TEXT("A grenade that hits the street marks that surface"),
                        Effects && Effects->GetSootMarkCount() == 1);
                    bSawExplosion = true;
                }
                return false;
            }

            if (bPreviewSoot)
            {
                const UWorld* World = AutomationCommon::GetAnyGameWorld();
                const ARTSGameMode* Mode = World ? World->GetAuthGameMode<ARTSGameMode>() : nullptr;
                const ARTSDestructionEffects* Effects = Mode ? Mode->GetDestructionEffects() : nullptr;
                if (Effects && Effects->GetActivePuffCount() > 0)
                {
                    return false;
                }
                CaptureSoot(TEXT("Soot-After.png"));
                bSootCaptured = true;
            }
            Test->TestTrue(TEXT("The grenade followed a visible upward arc"), bSawArc);
            Test->TestTrue(TEXT("The explosion was visible before the actor was removed"), bSawExplosion);
            return !bSootCaptured;
        }

    private:
        static void CaptureSoot(const TCHAR* Filename)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / Filename),
                false, false);
        }

        FAutomationTestBase* Test;
        const double StartTime = FPlatformTime::Seconds();
        TWeakObjectPtr<ARTSGrenade> Grenade;
        double LaunchHeight = 0.0;
        bool bLaunched = false;
        bool bSawArc = false;
        bool bSawExplosion = false;
        const bool bPreviewSoot = FParse::Param(FCommandLine::Get(), TEXT("RTSSootPreview"));
        bool bSootCaptured = false;
        double PreviewBeforeAt = -1.0;
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSGrenadeThrowTest, "Project.RTS.City.Grenade",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRTSGrenadeThrowTest::RunTest(const FString& Parameters)
{
    if (!AutomationOpenMap(TEXT("/Game/Maps/RTS_City")))
    {
        return false;
    }

    ADD_LATENT_AUTOMATION_COMMAND(FVerifyGrenadeThrow(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSBlastDirectionTest, "Project.RTS.Foundation.BlastDirection",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRTSBlastDirectionTest::RunTest(const FString& Parameters)
{
    const FVector Brick(0, 0, 100);
    const FRTSBlast Left { FVector(-80, 0, 60), FVector::XAxisVector, 1.0f };
    const FRTSBlast Right { FVector(80, 0, 60), -FVector::XAxisVector, 1.0f };
    const FVector FromLeft = Left.GetDebrisVelocity(Brick);
    const FVector FromRight = Right.GetDebrisVelocity(Brick);
    TestTrue(TEXT("A blast on the left pushes the brick along its upward radial vector"),
        FromLeft.GetSafeNormal().Equals((Brick - Left.Origin).GetSafeNormal()));
    TestTrue(TEXT("The opposite blast reverses the horizontal direction"),
        FromLeft.X > 0.0 && FromRight.X < 0.0 && FromRight.Z > 0.0);
    TestTrue(TEXT("A blast above the brick pushes it downward"),
        FRTSBlast{ FVector(0, 0, 200) }.GetDebrisVelocity(Brick).Z < 0.0);
    const FRTSBlast Stress { Left.Origin, Left.SurfaceNormal, 10.0f };
    TestTrue(TEXT("More power increases the speed without rotating the vector"),
        Stress.GetDebrisVelocity(Brick).Size() > FromLeft.Size() &&
        Stress.GetDebrisVelocity(Brick).GetSafeNormal().Equals(FromLeft.GetSafeNormal()));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSWavefrontTest, "Project.RTS.Foundation.Wavefront",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRTSWavefrontTest::RunTest(const FString& Parameters)
{
    const FRTSBlast Blast { FVector(300, -20, 10) };
    const double HalfRadius = Blast.GetWaveRadius(FRTSBlast::WaveDuration / 2.0);
    const double FullRadius = Blast.GetWaveRadius(FRTSBlast::WaveDuration);
    const FVector AxialPoint = Blast.Origin + FVector(300, 0, 0);
    const FVector DiagonalPoint = Blast.Origin + FVector(1, 1, 0).GetSafeNormal() * 300.0;
    TestFalse(TEXT("The wave has not reached a distant point halfway through its travel"),
        Blast.CrossesWavefront(AxialPoint, 0.0, HalfRadius));
    TestTrue(TEXT("Axis and diagonal receive the wave at equal distance"),
        Blast.CrossesWavefront(AxialPoint, HalfRadius, FullRadius) &&
        Blast.CrossesWavefront(DiagonalPoint, HalfRadius, FullRadius));
    TestFalse(TEXT("A point inside the bounding square can still be outside the wave"),
        Blast.CrossesWavefront(Blast.Origin + FVector(400, 400, 0), 0.0, FullRadius));
    TestFalse(TEXT("The front does not repeat the impulse behind it"),
        Blast.CrossesWavefront(Blast.Origin + FVector(60, 0, 0), HalfRadius, FullRadius));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSWaveCoverTest, "Project.RTS.Foundation.WaveCover",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRTSWaveCoverTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Temporary physics world"), World))
    {
        return false;
    }

    AActor* Wall = World->SpawnActor<AActor>();
    UBoxComponent* Box = NewObject<UBoxComponent>(Wall);
    Box->SetBoxExtent(FVector(10, 52, 140));
    Box->SetCollisionProfileName(TEXT("BlockAll"));
    Box->SetWorldLocation(FVector(105, 0, 100));
    Box->RegisterComponent();

    const FRTSBlast Blast { FVector(0, 0, 100) };
    const FVector BehindWall(205, 0, 100);
    const FVector OpenStreet(0, 205, 100);
    const FRTSWavePath Open = FRTSWavePath::Find(*World, Blast, OpenStreet);
    const FRTSWavePath Blocked = FRTSWavePath::Find(*World, Blast, BehindWall, false);
    const FRTSWavePath Detour = FRTSWavePath::Find(*World, Blast, BehindWall);
    TestEqual(TEXT("An open path has full transmission"), Open.Transmission, 1.0f);
    TestEqual(TEXT("A solid wall blocks the direct path"), Blocked.Transmission, 0.0f);
    TestTrue(TEXT("A clear route around the end of the wall arrives weaker and later"),
        Detour.Transmission > 0.0f && Detour.Transmission < Open.Transmission && Detour.Distance > Open.Distance);
    TestTrue(TEXT("A deflected wave pushes away from the edge"), FMath::Abs(Detour.Direction.Y) > 0.2);

    Box->SetBoxExtent(FVector(10, 300, 140));
    ARTSParkedVehicle* Covered = World->SpawnActor<ARTSParkedVehicle>(FVector(329, 0, 0), FRotator::ZeroRotator);
    ARTSParkedVehicle* OpenVehicle = World->SpawnActor<ARTSParkedVehicle>(FVector(-329, 0, 0), FRotator::ZeroRotator);
    ARTSShockwave* Wave = World->SpawnActor<ARTSShockwave>();
    Wave->Launch(Blast, nullptr);
    Wave->Tick(0.26f);
    TestTrue(TEXT("The exposed vehicle takes damage on front arrival"), OpenVehicle->GetHealth() < 100.0f);
    TestEqual(TEXT("An equally distant vehicle behind a solid wall is shielded"), Covered->GetHealth(), 100.0f);

    Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Wave->Tick(0.06f);
    TestEqual(TEXT("An open breach still delays the impulse"), Covered->GetHealth(), 100.0f);
    Wave->Tick(0.10f);
    TestTrue(TEXT("A breach lets the existing wave deal only attenuated damage"),
        Covered->GetHealth() < 100.0f && Covered->GetHealth() > OpenVehicle->GetHealth());
    const FRTSWavePath Breach = FRTSWavePath::Find(*World, Blast, BehindWall);
    TestEqual(TEXT("A breach restores an open path through live geometry"), Breach.Distance, Open.Distance);
    TestEqual(TEXT("The open breach has full transmission for a subsequent wave"), Breach.Transmission, 1.0f);
    World->DestroyWorld(false);
    return true;
}

#endif
