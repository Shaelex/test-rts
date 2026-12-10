#include "RTSGrenade.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RTSBlast.h"
#include "RTSGameMode.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr float FlightArcHeight = 340.0f;
    constexpr float ExplosionDuration = 0.55f;
    constexpr float FlashIntensity = 10000.0f;
}

ARTSGrenade::ARTSGrenade()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;

    Glow = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Glow"));
    SetRootComponent(Glow);
    Glow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Glow->SetCanEverAffectNavigation(false);
    Glow->SetCastShadow(false);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Game/Art/Weapons/M_GrenadeGlow.M_GrenadeGlow"));
    Glow->SetStaticMesh(Sphere.Object);
    Glow->SetMaterial(0, Material.Object);

    Flash = CreateDefaultSubobject<UPointLightComponent>(TEXT("Flash"));
    Flash->SetupAttachment(Glow);
    Flash->SetUsingAbsoluteScale(true);
    Flash->SetUsingAbsoluteLocation(true);
    Flash->SetLightColor(FLinearColor(1.0f, 0.46f, 0.12f));
    Flash->SetAttenuationRadius(600.0f);
    Flash->SetCastShadows(false);
    Flash->SetIntensity(0.0f);
}

void ARTSGrenade::Launch(const FVector& TargetPoint)
{
    LaunchPoint = GetActorLocation();
    Target = TargetPoint;
    FlightDuration = FMath::Clamp(FVector::Dist(LaunchPoint, Target) / 1800.0, 0.30, 1.10);
    SetActorScale3D(FVector(0.25));
    GlowMaterial = Glow->CreateDynamicMaterialInstance(0);
    SetActorTickEnabled(true);
}

void ARTSGrenade::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bDetonated)
    {
        UpdateExplosion(DeltaSeconds);
        return;
    }

    Elapsed += DeltaSeconds;
    const float Progress = FMath::Min(Elapsed / FlightDuration, 1.0f);
    FVector NextLocation = FMath::Lerp(LaunchPoint, Target, Progress);
    NextLocation.Z += 4.0f * FlightArcHeight * Progress * (1.0f - Progress);

    FCollisionQueryParams Query;
    Query.AddIgnoredActor(this);
    Query.AddIgnoredActor(GetOwner());
    FHitResult Hit;
    if (GetWorld()->LineTraceSingleByChannel(Hit, GetActorLocation(), NextLocation, ECC_Visibility, Query))
    {
        Detonate(Hit.ImpactPoint, Hit.ImpactNormal);
    }
    else if (Progress >= 1.0f)
    {
        Detonate(Target, FVector::UpVector);
    }
    else
    {
        SetActorLocation(NextLocation);
    }
}

void ARTSGrenade::Detonate(const FVector& ImpactPoint, const FVector& SurfaceNormal)
{
    bDetonated = true;
    Elapsed = 0.0f;
    ARTSGameMode* GameMode = GetWorld()->GetAuthGameMode<ARTSGameMode>();
    const FRTSBlast Blast { ImpactPoint, SurfaceNormal, GameMode ? GameMode->GetGrenadeStrength() : 1.0f, GetUniqueID() };
    ExplosionScale = Blast.GetRadiusScale();
    SetActorLocation(ImpactPoint + SurfaceNormal * 8.0);
    SetActorScale3D(FVector(1.0, 1.0, 0.7) * ExplosionScale);
    Flash->SetWorldLocation(GetActorLocation() + SurfaceNormal * 45.0);
    Flash->SetAttenuationRadius(600.0f * ExplosionScale);
    Flash->SetIntensity(FlashIntensity * ExplosionScale);

    if (GameMode)
    {
        GameMode->HandleGrenadeImpact(Blast);
    }
}

void ARTSGrenade::UpdateExplosion(float DeltaSeconds)
{
    Elapsed += DeltaSeconds;
    if (Elapsed >= ExplosionDuration)
    {
        Destroy();
        return;
    }

    const float Progress = Elapsed / ExplosionDuration;
    const float Remaining = 1.0f - Progress;
    const float Scale = FMath::Lerp(1.0f, 4.5f, 1.0f - FMath::Square(Remaining)) * ExplosionScale;
    SetActorScale3D(FVector(Scale, Scale, Scale * 0.55f));
    Flash->SetIntensity(FlashIntensity * ExplosionScale * Remaining * Remaining);
    if (GlowMaterial)
    {
        GlowMaterial->SetScalarParameterValue(TEXT("Opacity"), 0.85f * Remaining);
        GlowMaterial->SetVectorParameterValue(TEXT("Glow"), FLinearColor(
            FMath::Lerp(5.0f, 1.2f, Progress), FMath::Lerp(1.15f, 0.18f, Progress), 0.08f));
    }
}
