#include "RTSCameraPawn.h"

#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"

namespace
{
    constexpr float CameraDistance = 3500.0f;
    constexpr float InitialWidth = 3400.0f;
    constexpr float MinimumWidth = 800.0f;
    constexpr float MaximumWidth = 5200.0f;
    constexpr float ZoomStep = 0.85f;
    constexpr float PanSpeed = 1000.0f;
    constexpr float PanLimit = 1500.0f;
    constexpr float OrbitSpeed = 90.0f;
}

ARTSCameraPawn::ARTSCameraPawn()
    : PanBounds(FVector2D(-PanLimit, -PanLimit), FVector2D(PanLimit, PanLimit)), ZoomLimit(MaximumWidth)
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Anchor")));
    SpawnCollisionHandlingMethod = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
    Camera->SetupAttachment(GetRootComponent());
    const FRotator ViewRotation(-55.0, -45.0, 0.0);
    Camera->SetRelativeLocation(-ViewRotation.Vector() * CameraDistance);
    Camera->SetRelativeRotation(ViewRotation);
    Camera->SetProjectionMode(ECameraProjectionMode::Orthographic);
    Camera->SetOrthoWidth(InitialWidth);
}

void ARTSCameraPawn::BeginPlay()
{
    Super::BeginPlay();
    for (TActorIterator<AStaticMeshActor> Surface(GetWorld()); Surface; ++Surface)
    {
        if (Surface->ActorHasTag(TEXT("RTSCameraBounds")))
        {
            const FBox Bounds = Surface->GetComponentsBoundingBox(true);
            PanBounds = FBox2D(FVector2D(Bounds.Min), FVector2D(Bounds.Max));
            const double DistrictSize = PanBounds.GetSize().Size();
            ZoomLimit = FMath::Max(MaximumWidth, static_cast<float>(DistrictSize * 1.5));
            Camera->SetOrthoWidth(FMath::Clamp(static_cast<float>(DistrictSize), InitialWidth, ZoomLimit));
            break;
        }
    }
}

void ARTSCameraPawn::Pan(const FVector2D& Direction, float DeltaSeconds)
{
    if (Direction.IsNearlyZero())
    {
        return;
    }

    const FRotator Heading(0.0, Camera->GetComponentRotation().Yaw, 0.0);
    const FVector2D Input = Direction.GetClampedToMaxSize(1.0);
    const FVector GroundDirection = Heading.RotateVector(FVector(Input.Y, Input.X, 0.0));
    const double Speed = PanSpeed * Camera->OrthoWidth / InitialWidth;
    FVector Target = GetActorLocation() + GroundDirection * Speed * DeltaSeconds;
    Target.X = FMath::Clamp(Target.X, PanBounds.Min.X, PanBounds.Max.X);
    Target.Y = FMath::Clamp(Target.Y, PanBounds.Min.Y, PanBounds.Max.Y);
    SetActorLocation(Target);
}

void ARTSCameraPawn::Orbit(float Direction, float DeltaSeconds)
{
    if (!FMath::IsNearlyZero(Direction))
    {
        AddActorWorldRotation(FRotator(0.0, Direction * OrbitSpeed * DeltaSeconds, 0.0));
    }
}

void ARTSCameraPawn::Zoom(float Steps)
{
    const float NewWidth = Camera->OrthoWidth * FMath::Pow(ZoomStep, Steps);
    Camera->SetOrthoWidth(FMath::Clamp(NewWidth, MinimumWidth, ZoomLimit));
}
