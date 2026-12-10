#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameMapsSettings.h"
#include "Misc/PackageName.h"
#include "RTSCameraPawn.h"
#include "RTSGameMode.h"
#include "RTSPlayerController.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSDefaultsTest, "Project.RTS.Foundation.Defaults",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRTSDefaultsTest::RunTest(const FString& Parameters)
{
    const ARTSGameMode* GameMode = GetDefault<ARTSGameMode>();
    TestTrue(TEXT("Default game mode resolves to RTS"), UGameMapsSettings::GetGlobalDefaultGameMode() ==
        ARTSGameMode::StaticClass()->GetPathName());
    const FString DefaultMap = FPackageName::ObjectPathToPackageName(UGameMapsSettings::GetGameDefaultMap());
    TestEqual(TEXT("Default map is the RTS district"), DefaultMap, FString(TEXT("/Game/Maps/RTS_District")));
    TestTrue(TEXT("Default map package exists"), FPackageName::DoesPackageExist(DefaultMap));
    TestTrue(TEXT("Game mode uses the RTS camera pawn"), GameMode->DefaultPawnClass == ARTSCameraPawn::StaticClass());
    TestTrue(TEXT("Game mode uses the RTS controller"), GameMode->PlayerControllerClass == ARTSPlayerController::StaticClass());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSCameraTest, "Project.RTS.Foundation.Camera",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRTSCameraTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Transient world"), World))
    {
        return false;
    }

    ARTSCameraPawn* Pawn = World->SpawnActor<ARTSCameraPawn>();
    UCameraComponent* Camera = Pawn ? Pawn->FindComponentByClass<UCameraComponent>() : nullptr;
    if (TestNotNull(TEXT("Spawned pawn has a camera"), Camera))
    {
        TestTrue(TEXT("Camera uses orthographic projection"), Camera->ProjectionMode == ECameraProjectionMode::Orthographic);
        const float InitialWidth = Camera->OrthoWidth;
        Pawn->Zoom(1.0f);
        TestTrue(TEXT("One zoom-in step narrows the view"), Camera->OrthoWidth < InitialWidth);
        Pawn->Zoom(-1.0f);
        TestTrue(TEXT("One zoom-out step restores the width"), FMath::IsNearlyEqual(Camera->OrthoWidth, InitialWidth, 0.01f));
        Pawn->Zoom(100.0f);
        TestEqual(TEXT("Zoom-in is bounded"), Camera->OrthoWidth, 800.0f);
        Pawn->Zoom(-100.0f);
        TestEqual(TEXT("Zoom-out is bounded"), Camera->OrthoWidth, 5200.0f);

        Pawn->Pan(FVector2D(0.0, 1.0), 0.1f);
        const FVector Anchor = Pawn->GetActorLocation();
        TestTrue(TEXT("Forward pan follows the ground projection of the camera direction"),
            Anchor.GetSafeNormal().Equals(Camera->GetForwardVector().GetSafeNormal2D()) && FMath::IsNearlyZero(Anchor.Z));

        const FVector InitialCameraLocation = Camera->GetComponentLocation();
        const FRotator InitialRotation = Camera->GetComponentRotation();
        Pawn->Orbit(1.0f, 1.0f);
        const FRotator RotatedView = Camera->GetComponentRotation();
        TestTrue(TEXT("One second of right orbit turns the view by 90 degrees"),
            FMath::IsNearlyEqual(FRotator::NormalizeAxis(RotatedView.Yaw - InitialRotation.Yaw), 90.0));
        TestTrue(TEXT("Orbit keeps the pitch and zoom"),
            FMath::IsNearlyEqual(RotatedView.Pitch, InitialRotation.Pitch) && Camera->OrthoWidth == 5200.0f);
        TestTrue(TEXT("Orbit keeps the camera looking at the same anchor from the same distance"),
            Pawn->GetActorLocation().Equals(Anchor) &&
            (Anchor - Camera->GetComponentLocation()).GetSafeNormal().Equals(Camera->GetForwardVector()) &&
            FMath::IsNearlyEqual(FVector::Dist(Anchor, Camera->GetComponentLocation()),
                FVector::Dist(Anchor, InitialCameraLocation)));

        Pawn->Pan(FVector2D(0.0, 1.0), 0.1f);
        const FVector PanDirection = (Pawn->GetActorLocation() - Anchor).GetSafeNormal();
        TestTrue(TEXT("Forward pan follows the new heading after orbiting"),
            PanDirection.Equals(Camera->GetForwardVector().GetSafeNormal2D()));
        Pawn->Orbit(-1.0f, 1.0f);
        TestTrue(TEXT("Left orbit reverses right orbit"), Camera->GetComponentRotation().Equals(InitialRotation));
    }

    World->DestroyWorld(false);
    return true;
}

#endif
