#include "RTSShockwave.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "RTSDestructionEffects.h"
#include "RTSDestructionManager.h"
#include "RTSGameMode.h"
#include "RTSParkedVehicle.h"
#include "UObject/ConstructorHelpers.h"

ARTSShockwave::ARTSShockwave()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    Front = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Front"));
    SetRootComponent(Front);
    Front->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Front->SetCanEverAffectNavigation(false);
    Front->SetCastShadow(false);
    Front->SetNumCustomDataFloats(1);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Dust(
        TEXT("/Game/Art/Destruction/M_DestructionPuff.M_DestructionPuff"));
    Front->SetStaticMesh(Plane.Object);
    Front->SetMaterial(0, Dust.Object);
}

void ARTSShockwave::Launch(const FRTSBlast& InBlast, ARTSDestructionManager* InDestruction)
{
    Blast = InBlast;
    Destruction = InDestruction;
    if (InDestruction)
    {
        AddTickPrerequisiteActor(InDestruction);
    }
    const double MaxRadius = Blast.GetWaveRadius(FRTSBlast::WaveDuration);
    SetActorLocation(FRTSWavePath::GetSource(Blast) + FVector(0, 0, 8));

    SectorTransforms.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), SectorCount);
    Front->AddInstances(SectorTransforms, false, false, false);
    Sectors.Reserve(SectorCount);
    for (int32 Index = 0; Index < SectorCount; ++Index)
    {
        const double Angle = 2.0 * UE_DOUBLE_PI * Index / SectorCount;
        const FVector Direction(FMath::Cos(Angle), FMath::Sin(Angle), 0);
        FHitResult Hit;
        const bool bBlocked = FRTSWavePath::Trace(*GetWorld(), GetActorLocation(),
            GetActorLocation() + Direction * MaxRadius, Hit);
        Sectors.Add({ Direction, bBlocked ? Hit.Distance : MaxRadius });
    }

    TArray<FOverlapResult> Overlaps;
    FCollisionObjectQueryParams Objects(ECC_WorldDynamic);
    Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
    GetWorld()->OverlapMultiByObjectType(Overlaps, Blast.Origin, FQuat::Identity,
        Objects, FCollisionShape::MakeSphere(MaxRadius));
    for (const FOverlapResult& Overlap : Overlaps)
    {
        if (ARTSParkedVehicle* Vehicle = Cast<ARTSParkedVehicle>(Overlap.GetActor());
            Vehicle && !Vehicles.ContainsByPredicate([Vehicle](const FVehicleTarget& Target)
            {
                return Target.Vehicle.Get() == Vehicle;
            }))
        {
            FVehicleTarget& Target = Vehicles.AddDefaulted_GetRef();
            Target.Vehicle = Vehicle;
            TArray<FVector, TInlineAllocator<3>> Samples;
            Vehicle->GetWaveSamples(Blast.Origin, Samples);
            Target.bWasShielded = !Samples.ContainsByPredicate([this](const FVector& Sample)
            {
                return FRTSWavePath::Find(*GetWorld(), Blast, Sample, false).Transmission > 0.0f;
            });
        }
        else if (UPrimitiveComponent* Component = Overlap.GetComponent();
            Component && Component->ComponentHasTag(TEXT("RTSPhysicsFurniture")))
        {
            Furniture.Add({ Component });
        }
    }
    SetActorTickEnabled(true);
}

void ARTSShockwave::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const double PreviousRadius = Blast.GetWaveRadius(Elapsed);
    Elapsed += DeltaSeconds;
    const double Radius = Blast.GetWaveRadius(Elapsed);
    const double Speed = Blast.GetWaveRadius(FRTSBlast::WaveDuration) / FRTSBlast::WaveDuration;

    for (int32 Index = Vehicles.Num() - 1; Index >= 0; --Index)
    {
        FVehicleTarget& Target = Vehicles[Index];
        ARTSParkedVehicle* Vehicle = Target.Vehicle.Get();
        if (!Vehicle)
        {
            Vehicles.RemoveAtSwap(Index, 1, EAllowShrinking::No);
            continue;
        }
        const double Nearest = Vehicle->GetBlastDistance(Blast.Origin);
        if (Nearest > Radius || Elapsed < Target.NextProbe)
        {
            continue;
        }

        // All samples contribute to exposure, including the ones behind cover.
        TArray<FVector, TInlineAllocator<3>> Samples;
        Vehicle->GetWaveSamples(Blast.Origin, Samples);
        float Exposure = 0.0f;
        double FirstArrival = TNumericLimits<double>::Max();
        for (const FVector& Sample : Samples)
        {
            const FRTSWavePath Path = FRTSWavePath::Find(*GetWorld(), Blast, Sample);
            const bool bThroughBreach = Target.bWasShielded && Path.Transmission == 1.0f;
            const double DirectOffset = Path.Transmission == 1.0f ? FVector::Dist(Blast.Origin, Sample) - Nearest : 0.0;
            double Arrival = (Path.Distance - DirectOffset) / Speed;
            if (bThroughBreach)
            {
                if (!Target.BreachReady.IsSet())
                {
                    Target.BreachReady = Elapsed + FRTSWavePath::BreachDelay;
                }
                Arrival = FMath::Max(Arrival, Target.BreachReady.GetValue());
            }
            FirstArrival = FMath::Min(FirstArrival, Arrival);
            Exposure += bThroughBreach ? FRTSWavePath::BreachTransmission : Path.Transmission;
        }
        if (Exposure > 0.0f && Elapsed >= FirstArrival)
        {
            Vehicle->ApplyBlast(Blast, Exposure / Samples.Num());
            Vehicles.RemoveAtSwap(Index, 1, EAllowShrinking::No);
        }
        else
        {
            Target.bWasShielded |= Exposure == 0.0f;
            Target.NextProbe = Elapsed + FRTSWavePath::ProbeInterval;
        }
    }

    for (int32 Index = Furniture.Num() - 1; Index >= 0; --Index)
    {
        FFurnitureTarget& Target = Furniture[Index];
        UPrimitiveComponent* Body = Target.Component.Get();
        if (!Body)
        {
            Furniture.RemoveAtSwap(Index);
            continue;
        }
        const FVector Center = Body->GetComponentLocation();
        if (Elapsed < Target.NextProbe || FVector::DistSquared(Center, Blast.Origin) > FMath::Square(Radius))
        {
            continue;
        }
        const FRTSWavePath Path = FRTSWavePath::Find(*GetWorld(), Blast, Center);
        if (Path.Transmission > 0.0f && Path.Distance <= Radius)
        {
            const double Velocity = Blast.GetDebrisVelocity(Center).Size() * Path.Transmission *
                FMath::Clamp(6.0 / FMath::Sqrt(Body->GetMass()), 0.55, 1.8) * 0.34;
            Body->WakeAllRigidBodies();
            Body->AddImpulseAtLocation(Path.Direction * (Velocity * Body->GetMass()),
                Center + FVector(0, 0, Body->Bounds.BoxExtent.Z * 0.55));
            const double IgnitionDistance = 122.0 * FMath::Min(2.2, Blast.GetRadiusScale());
            if (Path.Transmission >= 0.5f && FVector::DistSquared(Center, Blast.Origin) <= FMath::Square(IgnitionDistance))
            {
                const ARTSGameMode* GameMode = GetWorld()->GetAuthGameMode<ARTSGameMode>();
                if (ARTSDestructionEffects* Effects = GameMode ? GameMode->GetDestructionEffects() : nullptr)
                {
                    Effects->IgniteFurniture(*Body);
                }
            }
            Furniture.RemoveAtSwap(Index);
        }
        else
        {
            Target.NextProbe = Elapsed + FRTSWavePath::ProbeInterval;
        }
    }

    if (ARTSDestructionManager* Manager = Destruction.Get())
    {
        Manager->PushDebrisThroughWavefront(Blast, PreviousRadius, Radius, DebrisPaths);
    }

    UpdateFront(Radius);
    if (Elapsed >= FRTSWavePath::MaxElapsed)
    {
        Destroy();
    }
}

void ARTSShockwave::UpdateFront(double Radius)
{
    const double MaxRadius = Blast.GetWaveRadius(FRTSBlast::WaveDuration);
    for (int32 Index = 0; Index < Sectors.Num(); ++Index)
    {
        FSector& Sector = Sectors[Index];
        double Advance = Sector.Delay == 0.0 ? Radius : Blast.GetWaveRadius(Elapsed - Sector.Delay);
        if (Advance >= Sector.Stop && Sector.Stop < MaxRadius)
        {
            if (Sector.BlockedAt < 0.0)
            {
                Sector.BlockedAt = Elapsed;
            }
            if (Elapsed - Sector.BlockedAt >= FRTSWavePath::ProbeInterval)
            {
                FHitResult Hit;
                const bool bBlocked = FRTSWavePath::Trace(*GetWorld(), GetActorLocation(),
                    GetActorLocation() + Sector.Direction * MaxRadius, Hit);
                const double NewStop = bBlocked ? Hit.Distance : MaxRadius;
                if (NewStop > Sector.Stop + 6.0)
                {
                    const double ResumeTime = Sector.Stop * FRTSBlast::WaveDuration / MaxRadius;
                    Sector.Delay = Elapsed + FRTSWavePath::BreachDelay - ResumeTime;
                    Advance = Sector.Stop;
                }
                Sector.DetourRadius = 0.0;
                const double SampleRadius = Radius - 100.0;
                if (bBlocked && SampleRadius > NewStop + 30.0)
                {
                    const FRTSWavePath Path = FRTSWavePath::Find(*GetWorld(), Blast,
                        GetActorLocation() + Sector.Direction * SampleRadius);
                    if (Path.Transmission > 0.0f && Path.Transmission < 1.0f && Path.Distance <= Radius)
                    {
                        Sector.DetourRadius = SampleRadius;
                        Sector.DetourDirection = Path.Direction.GetSafeNormal2D();
                    }
                }
                Sector.Stop = NewStop;
                Sector.BlockedAt = Elapsed;
            }
        }

        const bool bStopped = Advance >= Sector.Stop && Sector.Stop < MaxRadius;
        const bool bDetour = bStopped && Sector.DetourRadius > 0.0;
        if (bDetour)
        {
            Advance = Sector.DetourRadius;
        }
        const double Progress = Advance / MaxRadius;
        const float Transmission = bDetour ? 0.24f : (Sector.Delay > 0.0 ? FRTSWavePath::BreachTransmission : 1.0f);
        const float Opacity = (bStopped && !bDetour) || Advance < 10.0 ? 0.0f : static_cast<float>(
            0.78 * FMath::Sqrt(FMath::Clamp(1.0 - Elapsed / FRTSWavePath::MaxElapsed, 0.0, 1.0)) *
            (1.0 - 0.35 * Progress) * Transmission);
        const double Width = FMath::Max(Advance * (2.0 * UE_DOUBLE_PI / SectorCount) * 1.8, 24.0);
        const double Depth = FMath::Min(32.0 * Blast.GetRadiusScale(), Advance * 0.35);
        const FVector Heading = bDetour ? Sector.DetourDirection : Sector.Direction;
        const double Center = bDetour ? Advance : FMath::Min(Advance, Sector.Stop);
        SectorTransforms[Index] = FTransform(Heading.Rotation(), Sector.Direction * Center - Heading * (0.5 * Depth),
            FVector(Depth / 100.0, Width / 100.0, 1.0));
        Front->SetCustomDataValue(Index, 0, Opacity, false);
    }
    Front->BatchUpdateInstancesTransforms(0, SectorTransforms, false, true, true);
}
