#include "RTSBullet.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "RTSDestructionEffects.h"
#include "RTSGameMode.h"
#include "UObject/ConstructorHelpers.h"

ARTSBullet::ARTSBullet()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;

    Tracer = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Tracer"));
    SetRootComponent(Tracer);
    Tracer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Tracer->SetCanEverAffectNavigation(false);
    Tracer->SetCastShadow(false);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Box(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Game/Art/Weapons/M_GrenadeGlow.M_GrenadeGlow"));
    Tracer->SetStaticMesh(Box.Object);
    Tracer->SetMaterial(0, Material.Object);
}

void ARTSBullet::Launch(const FVector& Direction, ERTSTeam ShooterTeam)
{
    FlightDirection = Direction.GetSafeNormal();
    Team = ShooterTeam;
    SetActorRotation(FlightDirection.Rotation());
    SetActorScale3D(FVector(1.1, 0.045, 0.045));
    SetActorTickEnabled(true);
}

void ARTSBullet::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);

    const FVector Start = GetActorLocation();
    const double Step = FMath::Min<double>(Speed * DeltaSeconds, MaxRange - Travelled);
    const FVector End = Start + FlightDirection * Step;

    FCollisionQueryParams Query;
    Query.AddIgnoredActor(this);
    Query.AddIgnoredActor(GetOwner());
    FHitResult Obstacle;
    const bool bBlocked = GetWorld()->LineTraceSingleByChannel(Obstacle, Start, End, ECC_Visibility, Query);
    double Reach = bBlocked ? Obstacle.Distance : Step;

    ARTSGameMode* GameMode = GetWorld()->GetAuthGameMode<ARTSGameMode>();
    ARTSSoldier* Victim = nullptr;
    if (GameMode)
    {
        for (ARTSSoldier* Soldier : GameMode->GetSoldiers())
        {
            if (!Soldier || !Soldier->IsAlive() || Soldier->GetTeam() == Team || Soldier->GetTeam() == ERTSTeam::None)
            {
                continue;
            }
            if (const TOptional<double> Entry = Soldier->GetBulletHitDistance(Start, End); Entry && *Entry <= Reach)
            {
                Reach = *Entry;
                Victim = Soldier;
            }
        }
    }

    if (Victim)
    {
        Victim->ApplyBulletHit();
        Destroy();
    }
    else if (bBlocked)
    {
        if (ARTSDestructionEffects* Effects = GameMode ? GameMode->GetDestructionEffects() : nullptr)
        {
            Effects->PlayImpact(Obstacle.ImpactPoint, false);
        }
        Destroy();
    }
    else
    {
        Travelled += Step;
        if (Travelled >= MaxRange)
        {
            Destroy();
        }
        else
        {
            SetActorLocation(End);
        }
    }
}
