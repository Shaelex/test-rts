#include "RTSDestructionManager.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "RTSDestructionEffects.h"
#include "RTSConcreteFracture.h"
#include "RTSGameMode.h"
#include "RTSMasonryBuilding.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr float BlastRadius = 270.0f;
    constexpr int32 MaxPanelsPerBlast = 3;
    constexpr int32 MaxDebrisPerBlast = 16;
    constexpr int32 MaxRestingDebris = 384;
    constexpr int32 MaxVisualBricks = 128;
    constexpr float VisualBrickLifetime = 0.85f;
    constexpr float VisualBrickFadeStart = 0.58f;
    constexpr float MinDebrisAge = 0.6f;
    constexpr int32 MaxCollapsePanelsPerTick = 6;
    constexpr double RoofContactRadius = 105.0;
    constexpr double RoofBlastFractureThreshold = 1.4;
    constexpr double RoofLandingFractureSpeed = 365.0;
    constexpr int32 MaxStoredRoofFragments = 288;

    FVector GetRoofSpin(const FVector& Velocity)
    {
        return FVector::CrossProduct(FVector::UpVector, Velocity.GetSafeNormal2D()) *
            FMath::DegreesToRadians(FMath::Min(Velocity.Size2D() * 0.22, 38.0));
    }

    int32 GetBlastPieceCount(double Intensity)
    {
        return FMath::RoundToInt(FMath::GetMappedRangeValueClamped(FVector2D(RoofBlastFractureThreshold, 10.0),
            FVector2D(RTSConcreteFracture::MinPieces, RTSConcreteFracture::MaxPieces), Intensity));
    }

    double GetRoofBlastIntensity(double Strength, double Scale, double Distance)
    {
        return Strength * (1.0 - FMath::Clamp(Distance / (RoofContactRadius * Scale), 0.0, 1.0));
    }

    TArray<FVector, TInlineAllocator<40>> GetRoofFootprint(const UStaticMeshComponent& Roof)
    {
        const UBodySetup* Body = Roof.GetStaticMesh()->GetBodySetup();
        TArray<FVector, TInlineAllocator<40>> Vertices;
        if (Body)
        {
            for (const FKBoxElem& Box : Body->AggGeom.BoxElems)
            {
                const FVector Extent(Box.X * 0.5, Box.Y * 0.5, Box.Z * 0.5);
                for (int32 Corner = 0; Corner < 8; ++Corner)
                {
                    Vertices.Add(Box.Center + Extent * FVector(Corner & 1 ? 1 : -1,
                        Corner & 2 ? 1 : -1, Corner & 4 ? 1 : -1));
                }
            }
        }
        return Vertices;
    }
}

ARTSDestructionManager::ARTSDestructionManager()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Brick(TEXT("/Game/Art/CityPrototype/M_Brick.M_Brick"));

    CosmeticDebris = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("CosmeticDebris"));
    CosmeticDebris->SetupAttachment(GetRootComponent());
    CosmeticDebris->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    CosmeticDebris->SetCanEverAffectNavigation(false);
    CosmeticDebris->SetCastShadow(false);
    CosmeticDebris->SetStaticMesh(Cube.Object);
    CosmeticDebris->SetMaterial(0, Brick.Object);

    ConcreteChips = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("ConcreteChips"));
    ConcreteChips->SetupAttachment(GetRootComponent());
    ConcreteChips->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ConcreteChips->SetCanEverAffectNavigation(false);
    ConcreteChips->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Concrete(
        TEXT("/Game/Art/CityPrototype/M_Concrete.M_Concrete"));
    ExposedConcrete = Concrete.Object;
}

void ARTSDestructionManager::BeginPlay()
{
    Super::BeginPlay();
    DebrisPool.Reserve(MaxActiveDebris + MaxRestingDebris);
    FreeDebris.Reserve(MaxActiveDebris);
    ActiveDebris.Reserve(MaxActiveDebris);
    RestingBricks.Reserve(MaxRestingDebris);
    PendingBlasts.Reserve(MaxQueuedBlasts);
    FallingRoofSections.Reserve(MaxSimulatedRoofSections + MaxActiveRoofFragments);
    RoofPhysics = NewObject<UPhysicalMaterial>(this);
    RoofPhysics->Density = 2.35f;
    RoofPhysics->Friction = 0.85f;
    RoofPhysics->Restitution = 0.03f;
    RoofPhysics->bOverrideRestitutionCombineMode = true;
    RoofPhysics->RestitutionCombineMode = EFrictionCombineMode::Min;
    VisualBricks.Reserve(MaxVisualBricks);
    VisualTransforms.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), MaxVisualBricks);
    CosmeticDebris->AddInstances(VisualTransforms, false, false, false);
    ChipTransforms = VisualTransforms;
    ConcreteChips->SetStaticMesh(RTSConcreteFracture::BuildMesh(*this, 0x99));
    ConcreteChips->SetMaterial(0, ExposedConcrete);
    ConcreteChips->SetMaterial(1, ExposedConcrete);
    ConcreteChips->AddInstances(ChipTransforms, false, false, false);

    for (int32 Index = 0; Index < MaxActiveDebris; ++Index)
    {
        AllocateBrick();
    }
}

void ARTSDestructionManager::AllocateBrick()
{
    UStaticMeshComponent* Brick = NewObject<UStaticMeshComponent>(this);
    Brick->SetupAttachment(GetRootComponent());
    Brick->SetStaticMesh(CosmeticDebris->GetStaticMesh());
    Brick->SetMaterial(0, CosmeticDebris->GetMaterial(0));
    Brick->SetCastShadow(false);
    Brick->SetVisibility(false);
    Brick->SetCanEverAffectNavigation(false);
    Brick->SetGenerateOverlapEvents(false);
    Brick->SetCollisionObjectType(RTSBrickCollisionChannel);
    // Keep brick-to-brick contacts out of the solver. Roof rubble can still scatter them.
    Brick->SetCollisionResponseToAllChannels(ECR_Ignore);
    Brick->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
    Brick->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
    Brick->SetLinearDamping(0.35f);
    Brick->SetAngularDamping(1.0f);
    Brick->BodyInstance.bGenerateWakeEvents = true;
    Brick->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Brick->OnComponentHit.AddDynamic(this, &ARTSDestructionManager::OnDebrisHit);
    Brick->OnComponentWake.AddDynamic(this, &ARTSDestructionManager::OnDebrisWake);
    Brick->RegisterComponent();
    FreeDebris.Add(DebrisPool.Add(Brick));
}

bool ARTSDestructionManager::QueueBlast(const FRTSBlast& Blast, bool bTraveling)
{
    if (PendingBlasts.Num() >= MaxQueuedBlasts)
    {
        return false;
    }

    FPendingBlast& Pending = PendingBlasts.AddDefaulted_GetRef();
    Pending.Blast = Blast;
    if (bTraveling)
    {
        Pending.WaveStartTime = GetWorld()->GetTimeSeconds();
    }
    SetActorTickEnabled(true);
    return true;
}

void ARTSDestructionManager::QueueStructuralCollapse(ARTSMasonryBuilding& Building)
{
    if (Building.HasPendingCollapse())
    {
        CollapsingBuildings.AddUnique(&Building);
        SetActorTickEnabled(true);
    }
}

int32 ARTSDestructionManager::GetRestingDebrisCount() const
{
    return RestingBricks.Num();
}

void ARTSDestructionManager::Tick(float DeltaSeconds)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(RTS_DestructionTick);
    Super::Tick(DeltaSeconds);
    ProcessRoofFractures();
    UpdateFallingRoofSections(DeltaSeconds);
    UpdateRoofDescents(DeltaSeconds);

    UpdateBrickPhysics(DeltaSeconds);

    FFrameBudget Budget;
    ProcessCollapse(Budget);
    TArray<FPendingBlast, TInlineAllocator<MaxBlastsPerTick>> InProgress;
    const int32 WorkLimit = FMath::Min(PendingBlasts.Num(), MaxBlastsPerTick);
    for (int32 Index = 0; Index < WorkLimit; ++Index)
    {
        if (!ProcessBlast(PendingBlasts[Index], Budget))
        {
            InProgress.Add(MoveTemp(PendingBlasts[Index]));
        }
    }
    ReleasePendingRoofs();
    for (ARTSMasonryBuilding* Building : Budget.DirtyBuildings)
    {
        Building->RefreshBrickRendering();
    }
    CheckRestingRoofSupports();
    UpdateVisualBricks(DeltaSeconds);
    PendingBlasts.RemoveAt(0, WorkLimit, EAllowShrinking::No);
    for (FPendingBlast& Pending : InProgress)
    {
        PendingBlasts.Add(MoveTemp(Pending));
    }
    if (PendingBlasts.IsEmpty() && ActiveDebris.IsEmpty() && VisualBricks.IsEmpty() &&
        CollapsingBuildings.IsEmpty() && GetFallingRoofSectionCount() == 0 && PendingRoofFractures.IsEmpty())
    {
        SetActorTickEnabled(false);
    }
}

void ARTSDestructionManager::PrepareBlastTargets(FPendingBlast& Pending)
{
    const FVector& ImpactPoint = Pending.Blast.Origin;
    const double RadiusScale = Pending.Blast.GetRadiusScale();
    const double RoofDistanceSquared = FMath::Square(RoofContactRadius * RadiusScale);
    TArray<FOverlapResult> Overlaps;
    GetWorld()->OverlapMultiByObjectType(Overlaps, ImpactPoint, FQuat::Identity,
        FCollisionObjectQueryParams(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_PhysicsBody)),
        FCollisionShape::MakeSphere(BlastRadius * RadiusScale));
    Overlaps.RemoveAll([&ImpactPoint, RoofDistanceSquared](const FOverlapResult& Overlap)
    {
        const ARTSMasonryBuilding* Building = Cast<ARTSMasonryBuilding>(Overlap.GetActor());
        UPrimitiveComponent* Component = Overlap.GetComponent();
        return !Building || !Component || (Building->GetWallPanelIndex(Component) == INDEX_NONE &&
            ((!Building->IsHeldStructuralSection(Component) && !Component->ComponentHasTag(TEXT("RTSRestingRoof"))) ||
                Component->Bounds.GetBox().ComputeSquaredDistanceToPoint(ImpactPoint) > RoofDistanceSquared));
    });
    Overlaps.Sort([&ImpactPoint](const FOverlapResult& A, const FOverlapResult& B)
    {
        return A.GetComponent()->Bounds.GetBox().ComputeSquaredDistanceToPoint(ImpactPoint) <
            B.GetComponent()->Bounds.GetBox().ComputeSquaredDistanceToPoint(ImpactPoint);
    });

    if (Pending.Blast.Strength <= 1.0f)
    {
        for (const FOverlapResult& Overlap : Overlaps)
        {
            UPrimitiveComponent* Component = Overlap.GetComponent();
            if (Component->Bounds.GetBox().ComputeSquaredDistanceToPoint(ImpactPoint) > FMath::Square(8.0))
            {
                break;
            }
            const ARTSMasonryBuilding* Building = CastChecked<ARTSMasonryBuilding>(Overlap.GetActor());
            if (Building->IsHeldStructuralSection(Component))
            {
                Pending.Roofs.Add({ Component, 0.0 });
                return;
            }
        }
    }

    const int32 RoofLimit = FMath::Clamp(FMath::RoundToInt(Pending.Blast.Strength * 2.4), 1, 24);
    for (const FOverlapResult& Overlap : Overlaps)
    {
        ARTSMasonryBuilding* Building = CastChecked<ARTSMasonryBuilding>(Overlap.GetActor());
        UPrimitiveComponent* Component = Overlap.GetComponent();
        const double Distance = FMath::Sqrt(Component->Bounds.GetBox().ComputeSquaredDistanceToPoint(ImpactPoint));
        const int32 PanelIndex = Building->GetWallPanelIndex(Component);
        if (PanelIndex != INDEX_NONE)
        {
            const bool bAlreadyTargeted = Pending.Walls.ContainsByPredicate([Building, PanelIndex](const FWallTarget& Target)
            {
                return Target.Building.Get() == Building && Target.Index == PanelIndex;
            });
            if (!bAlreadyTargeted)
            {
                Pending.Walls.Add({ Building, PanelIndex, Distance });
            }
        }
        else if (Pending.Roofs.Num() < RoofLimit && (Building->IsHeldStructuralSection(Component) ||
            Component->ComponentHasTag(TEXT("RTSRestingRoof"))))
        {
            Pending.Roofs.Add({ Component, Distance });
        }
    }
}

bool ARTSDestructionManager::ProcessBlast(FPendingBlast& Pending, FFrameBudget& Budget)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(RTS_BreakWallPanels);
    if (!Pending.bPrepared)
    {
        PrepareBlastTargets(Pending);
        Pending.bPrepared = true;
    }

    const bool bTraveling = Pending.WaveStartTime.IsSet();
    const double Elapsed = bTraveling ? GetWorld()->GetTimeSeconds() - Pending.WaveStartTime.GetValue() :
        FRTSBlast::WaveDuration;
    const double Radius = Pending.Blast.GetWaveRadius(Elapsed);
    const double Speed = Pending.Blast.GetWaveRadius(FRTSBlast::WaveDuration) / FRTSBlast::WaveDuration;
    const auto Evaluate = [&](FTargetProgress& Progress, const FVector& Position) -> TOptional<FRTSBlast>
    {
        if (!bTraveling)
        {
            Progress.bProcessed = true;
            return Pending.Blast;
        }
        if (Budget.WaveProbes == 0 || Elapsed < Progress.NextProbe)
        {
            return {};
        }
        --Budget.WaveProbes;
        const FRTSWavePath Path = FRTSWavePath::Find(*GetWorld(), Pending.Blast, Position);
        const bool bThroughBreach = Progress.bWasShielded && Path.Transmission == 1.0f;
        const double Arrival = Path.Distance / Speed + (bThroughBreach ? FRTSWavePath::BreachDelay : 0.0);
        if (Path.Transmission > 0.0f && Arrival <= Elapsed)
        {
            Progress.bProcessed = true;
            FRTSBlast Exposed = Pending.Blast;
            Exposed.Strength *= bThroughBreach ? FRTSWavePath::BreachTransmission : Path.Transmission;
            return Exposed;
        }
        Progress.bWasShielded |= Path.Transmission == 0.0f;
        Progress.bProcessed = Elapsed >= FRTSWavePath::MaxElapsed;
        Progress.NextProbe = Elapsed + FRTSWavePath::ProbeInterval;
        return {};
    };

    for (FRoofTarget& Target : Pending.Roofs)
    {
        if (Target.Progress.bProcessed || Target.Distance > Radius || Budget.RoofHits == 0)
        {
            continue;
        }
        UPrimitiveComponent* Roof = Target.Component.Get();
        if (!Roof)
        {
            Target.Progress.bProcessed = true;
            continue;
        }
        const FVector Contact = Roof->Bounds.GetBox().GetClosestPointTo(Pending.Blast.Origin);
        if (const TOptional<FRTSBlast> Exposed = Evaluate(Target.Progress, Contact))
        {
            ARTSMasonryBuilding* Building = CastChecked<ARTSMasonryBuilding>(Roof->GetOwner());
            const bool bHeld = Building->IsHeldStructuralSection(Roof);
            if (bHeld || Roof->ComponentHasTag(TEXT("RTSRestingRoof")))
            {
                --Budget.RoofHits;
                const double Intensity = GetRoofBlastIntensity(Exposed->Strength, Pending.Blast.GetRadiusScale(), Target.Distance);
                if (UStaticMeshComponent* Slab = Cast<UStaticMeshComponent>(Roof); Slab && Intensity >= 0.25)
                {
                    if (Intensity >= RoofBlastFractureThreshold)
                    {
                        PendingRoofFractures.Add(Slab, {
                            Slab->GetComponentTransform().InverseTransformPosition(Contact), GetBlastPieceCount(Intensity) });
                    }
                    else
                    {
                        ChipRoof(*Slab, Contact, Exposed->GetDebrisVelocity(Contact) * 0.24, Intensity > 1.15);
                    }
                }
                if (bHeld && (Target.Distance <= 8.0 || Intensity >= 1.0) && Building->DamageStructuralSection(Roof, *Exposed))
                {
                    CollapsingBuildings.AddUnique(Building);
                }
            }
        }
    }

    TArray<FTransform> BrokenBricks;
    BrokenBricks.Reserve(48);
    const int32 WallLimit = Pending.Blast.Strength > 1.0f ? MAX_int32 : MaxPanelsPerBlast;
    for (FWallTarget& Target : Pending.Walls)
    {
        if (Target.Progress.bProcessed || Target.Distance > Radius || Budget.Panels == 0 || Pending.WallsHit == WallLimit)
        {
            continue;
        }
        ARTSMasonryBuilding* Building = Target.Building.Get();
        const TOptional<FVector> Contact = Building ? Building->GetWallContact(Target.Index, Pending.Blast.Origin) :
            TOptional<FVector>();
        if (!Contact)
        {
            Target.Progress.bProcessed = true;
            continue;
        }
        const TOptional<FRTSBlast> Exposed = Evaluate(Target.Progress, *Contact);
        if (Exposed && Building->DamageWallPanel(Target.Index, *Exposed, BrokenBricks))
        {
            ++BrokenPanelCount;
            ++Pending.WallsHit;
            --Budget.Panels;
            Budget.DirtyBuildings.AddUnique(Building);
            if (Building->HasPendingCollapse())
            {
                CollapsingBuildings.AddUnique(Building);
            }
        }
    }
    LaunchDebrisSample(BrokenBricks, Pending.Blast, MaxDebrisPerBlast, Budget);
    return !Pending.Roofs.ContainsByPredicate([](const FRoofTarget& Target) { return !Target.Progress.bProcessed; }) &&
        (Pending.WallsHit == WallLimit ||
            !Pending.Walls.ContainsByPredicate([](const FWallTarget& Target) { return !Target.Progress.bProcessed; }));
}

void ARTSDestructionManager::PushDebrisThroughWavefront(const FRTSBlast& Blast, double PreviousRadius, double Radius,
    TMap<TWeakObjectPtr<UPrimitiveComponent>, FRTSWavePath>& Paths)
{
    if (PreviousRadius >= Radius)
    {
        return;
    }
    const auto Reach = [&](UPrimitiveComponent* Piece)
    {
        FRTSWavePath* Path = Paths.Find(Piece);
        if (!Path && Blast.CrossesWavefront(Piece->GetComponentLocation(), PreviousRadius, Radius))
        {
            Path = &Paths.Add(Piece, FRTSWavePath::Find(*GetWorld(), Blast, Piece->GetComponentLocation()));
        }
        if (Path && Path->Distance <= Radius)
        {
            const FVector Velocity = Path->Direction * (Path->Transmission * Blast.GetDebrisVelocity(
                Piece->GetComponentLocation()).Size());
            Path->Distance = TNumericLimits<double>::Max();
            return Velocity;
        }
        return FVector::ZeroVector;
    };

    for (const FActiveBrick& Active : ActiveDebris)
    {
        UStaticMeshComponent* Brick = DebrisPool[Active.PoolIndex];
        if (Blast.EventId == 0 || Active.BlastEventId != Blast.EventId)
        {
            const FVector Push = Reach(Brick) * 0.34;
            if (!Push.IsNearlyZero())
            {
                Brick->AddImpulse(Push, NAME_None, true);
            }
        }
    }
    for (int32 Index = RestingBricks.Num() - 1; Index >= 0 && ActiveDebris.Num() < MaxActiveDebris; --Index)
    {
        const FActiveBrick& Resting = RestingBricks[Index];
        UStaticMeshComponent* Brick = DebrisPool[Resting.PoolIndex];
        const FVector Push = Reach(Brick) * 0.34;
        if (Push.SizeSquared() >= FMath::Square(8.0))
        {
            Brick->AddImpulse(Push, NAME_None, true);
            ActiveDebris.Add({ Resting.PoolIndex, Blast.EventId });
            RestingBricks.RemoveAt(Index, 1, EAllowShrinking::No);
            SetActorTickEnabled(true);
        }
    }
    const auto ReachRoof = [&](UStaticMeshComponent* Roof)
    {
        const FVector Exposure = Reach(Roof);
        if (!Roof->ComponentHasTag(TEXT("RTSRoofFragment")) &&
            !Roof->ComponentHasTag(TEXT("RTSInteriorStairPiece")) && !Exposure.IsNearlyZero())
        {
            const FVector Contact = Roof->Bounds.GetBox().GetClosestPointTo(Blast.Origin);
            const double Intensity = GetRoofBlastIntensity(Blast.Strength, Blast.GetRadiusScale(),
                FVector::Dist(Blast.Origin, Contact)) * FMath::Min(Exposure.Size() / 400.0, 1.0);
            if (Intensity >= RoofBlastFractureThreshold)
            {
                PendingRoofFractures.FindOrAdd(Roof, FRoofFracture{
                    Roof->GetComponentTransform().InverseTransformPosition(Contact), GetBlastPieceCount(Intensity) });
                SetActorTickEnabled(true);
            }
        }
        return Exposure;
    };
    for (const FFallingRoofSection& Active : FallingRoofSections)
    {
        if (UStaticMeshComponent* Roof = Active.Mesh.Get())
        {
            const FVector Push = (ReachRoof(Roof) * 0.06).GetClampedToMaxSize(70.0);
            if (!Push.IsNearlyZero())
            {
                Roof->AddImpulse(Push, NAME_None, true);
            }
        }
    }
    for (FRoofDescent& Descent : RoofDescents)
    {
        if (UStaticMeshComponent* Roof = Descent.Mesh.Get())
        {
            const FVector Push = (ReachRoof(Roof) * 0.06).GetClampedToMaxSize(70.0);
            if (Push.SizeSquared() >= FMath::Square(7.0))
            {
                Descent.Velocity = Descent.Contact.bBlockingHit ? Push : Descent.Velocity + Push;
                Descent.Contact = {};
            }
        }
    }
    for (const FRestingRoofSection& Resting : RestingRoofSections)
    {
        if (UStaticMeshComponent* Roof = Resting.Mesh.Get())
        {
            const FVector Push = (ReachRoof(Roof) * 0.24).GetClampedToMaxSize(235.0);
            if (Push.SizeSquared() >= FMath::Square(9.0))
            {
                Roof->WakeAllRigidBodies();
                const FVector Lever = FVector::UpVector * (Roof->Bounds.BoxExtent.Z * 0.58);
                Roof->AddImpulseAtLocation(Push * Roof->GetMass(), Roof->GetCenterOfMass() + Lever);
                SetActorTickEnabled(true);
            }
        }
    }
}

void ARTSDestructionManager::ProcessCollapse(FFrameBudget& Budget)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(RTS_CollapseUnsupportedWalls);
    int32 CollapseBudget = MaxCollapsePanelsPerTick;
    for (int32 Index = CollapsingBuildings.Num() - 1; Index >= 0; --Index)
    {
        if (ARTSMasonryBuilding* Building = CollapsingBuildings[Index].Get())
        {
            TArray<FTransform> BrokenBricks;
            FRTSBlast Cause;
            while (CollapseBudget > 0 && Building->BreakUnsupportedPanel(BrokenBricks, Cause))
            {
                ++BrokenPanelCount;
                --CollapseBudget;
                --Budget.Panels;
                Budget.DirtyBuildings.AddUnique(Building);
                LaunchDebrisSample(BrokenBricks, Cause, 4, Budget);
                BrokenBricks.Reset();
            }
            if (Building->HasPendingCollapse())
            {
                continue;
            }
        }
        CollapsingBuildings.RemoveAtSwap(Index, 1, EAllowShrinking::No);
    }
}

void ARTSDestructionManager::ReleasePendingRoofs()
{
    for (const TWeakObjectPtr<ARTSMasonryBuilding>& Pending : CollapsingBuildings)
    {
        if (ARTSMasonryBuilding* Building = Pending.Get())
        {
            FVector Velocity;
            while (UStaticMeshComponent* Roof = Building->ReleaseNextStructuralSection(Velocity))
            {
                ReleasedRoofSectionCount += Roof->ComponentHasTag(TEXT("RTSRoofSection"));
                if (GetSimulatedRoofSectionCount() < MaxSimulatedRoofSections)
                {
                    StartFallingRoofSection(*Roof, Velocity);
                }
                else
                {
                    Roof->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                    RoofDescents.Add({ Roof, Velocity, GetRoofSpin(Velocity), {} });
                }
            }
        }
    }
}

void ARTSDestructionManager::UpdateRoofDescents(float DeltaSeconds)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(RTS_RoofDescent);
    for (int32 Index = RoofDescents.Num() - 1; Index >= 0; --Index)
    {
        FRoofDescent& Descent = RoofDescents[Index];
        UStaticMeshComponent* Roof = Descent.Mesh.Get();
        if (!Roof || Roof->GetComponentLocation().Z < -800.0)
        {
            if (Roof)
            {
                Roof->SetVisibility(false, true);
                PuffsEmitted.Remove(Roof);
            }
            RoofDescents.RemoveAtSwap(Index, 1, EAllowShrinking::No);
            continue;
        }
        if (Descent.Contact.bBlockingHit)
        {
            const UPrimitiveComponent* Support = Descent.Contact.GetComponent();
            if (Support && Support->IsRegistered() && Support->IsQueryCollisionEnabled() &&
                FVector::DistSquared(Support->GetComponentTransform().TransformPosition(Descent.LocalSupportPoint),
                    Descent.Contact.ImpactPoint) <= FMath::Square(4.0))
            {
                continue;
            }
            Descent.Velocity = FVector::VectorPlaneProject(Descent.Velocity, Descent.Contact.Normal) * 0.4;
            Descent.Contact = {};
        }

        const FVector PreviousVelocity = Descent.Velocity;
        Descent.Velocity.Z += GetWorld()->GetGravityZ() * DeltaSeconds;
        Descent.Velocity *= FMath::Exp(-0.25 * DeltaSeconds);
        const FVector Travel = (PreviousVelocity + Descent.Velocity) * (0.5 * DeltaSeconds);
        const FBox Bounds = Roof->GetStaticMesh()->GetBoundingBox();
        const FVector Center = Roof->GetComponentTransform().TransformPosition(Bounds.GetCenter());
        const FVector HalfSize = (Bounds.GetExtent() * Roof->GetComponentScale().GetAbs() *
            FVector(0.94, 0.94, 0.85)).ComponentMax(FVector(1.0));
        FHitResult Hit;
        FCollisionQueryParams Query;
        Query.AddIgnoredComponent(Roof);
        const bool bHit = GetWorld()->SweepSingleByObjectType(Hit, Center, Center + Travel, Roof->GetComponentQuat(),
            FCollisionObjectQueryParams(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_PhysicsBody) |
                ECC_TO_BITFIELD(RTSBrickCollisionChannel)), FCollisionShape::MakeBox(HalfSize), Query);
        const double Fraction = bHit ? Hit.Time : 1.0;
        Roof->AddWorldOffset(Travel * Fraction + (bHit ? Hit.Normal * 2.0 : FVector::ZeroVector));
        const double Spin = Descent.AngularVelocity.Size();
        if (Spin > UE_SMALL_NUMBER)
        {
            Roof->AddWorldRotation(FQuat(Descent.AngularVelocity / Spin, Spin * DeltaSeconds * Fraction));
            Descent.AngularVelocity *= FMath::Exp(-1.8 * DeltaSeconds);
        }

        if (bHit)
        {
            if (Hit.ImpactNormal.Z <= 0.55)
            {
                const double Inward = FMath::Min(0.0, FVector::DotProduct(Descent.Velocity, Hit.Normal));
                Descent.Velocity -= Hit.Normal * Inward;
                continue;
            }
            Descent.Contact = Hit;
            if (const UPrimitiveComponent* Support = Hit.GetComponent())
            {
                Descent.LocalSupportPoint = Support->GetComponentTransform().InverseTransformPosition(Hit.ImpactPoint);
            }
            const double ImpactSpeed = -FVector::DotProduct(Descent.Velocity, Hit.ImpactNormal);
            if (ImpactSpeed > 170.0)
            {
                EmitRigidImpactDust(*Roof, Hit.ImpactPoint);
                if (ImpactSpeed >= RoofLandingFractureSpeed)
                {
                    RecordRoofFracture(*Roof, Hit, ImpactSpeed);
                }
            }
        }
    }

    // Give contact resolution priority and pass the current pose and momentum through to Chaos.
    for (const bool bAtContact : { true, false })
    {
        for (int32 Index = RoofDescents.Num() - 1; Index >= 0 &&
            GetSimulatedRoofSectionCount() < MaxSimulatedRoofSections; --Index)
        {
            const FRoofDescent& Descent = RoofDescents[Index];
            UStaticMeshComponent* Roof = Descent.Mesh.Get();
            if (!Roof || Descent.Contact.bBlockingHit != bAtContact)
            {
                continue;
            }
            const FVector Normal = Descent.Contact.Normal;
            const double Approach = bAtContact ? FMath::Max(0.0, -FVector::DotProduct(Descent.Velocity, Normal)) : 0.0;
            StartFallingRoofSection(*Roof, Descent.Velocity + Normal * FMath::Max(0.0, Approach - 160.0));
            Roof->SetPhysicsAngularVelocityInRadians(Descent.AngularVelocity);
            if (bAtContact && Descent.Contact.ImpactNormal.Z > 0.55 && Approach > 170.0)
            {
                FallingRoofSections.Last().HardContact = Descent.Contact.ImpactPoint;
            }
            RoofDescents.RemoveAtSwap(Index, 1, EAllowShrinking::No);
        }
    }
}

void ARTSDestructionManager::StartFallingRoofSection(UStaticMeshComponent& Section, const FVector& InitialVelocity)
{
    Section.SetPhysMaterialOverride(RoofPhysics);
    Section.SetLinearDamping(0.25f);
    Section.SetAngularDamping(1.8f);
    Section.BodyInstance.SetUseCCD(true);
    Section.BodyInstance.bGenerateWakeEvents = true;
    Section.OnComponentHit.AddUniqueDynamic(this, &ARTSDestructionManager::OnDebrisHit);
    Section.OnComponentWake.AddUniqueDynamic(this, &ARTSDestructionManager::OnDebrisWake);
    Section.SetNotifyRigidBodyCollision(true);
    Section.SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
    Section.SetSimulatePhysics(true);
    Section.SetPhysicsLinearVelocity(InitialVelocity);
    Section.SetPhysicsAngularVelocityInRadians(GetRoofSpin(InitialVelocity));
    Section.ComponentTags.Remove(TEXT("RTSRestingRoof"));
    FFallingRoofSection& State = FallingRoofSections.AddDefaulted_GetRef();
    State.Mesh = &Section;
    State.bFragment = Section.ComponentHasTag(TEXT("RTSRoofFragment"));
    ActiveRoofFragments += State.bFragment;
}

void ARTSDestructionManager::ProcessRoofFractures()
{
    TRACE_CPUPROFILER_EVENT_SCOPE(RTS_SplitRoofPlates);
    int32 RemainingSplits = 2;
    for (auto It = PendingRoofFractures.CreateIterator(); It && RemainingSplits > 0; ++It)
    {
        UStaticMeshComponent* Roof = It.Key().Get();
        if (!Roof || !Roof->IsVisible())
        {
            It.RemoveCurrent();
        }
        else if (MaxActiveRoofFragments - ActiveRoofFragments >= RTSConcreteFracture::MinPieces &&
            (Roof->IsSimulatingPhysics() || RoofDescents.ContainsByPredicate([Roof](const FRoofDescent& Descent)
            {
                return Descent.Mesh.Get() == Roof;
            })))
        {
            FRoofFracture Fracture = It.Value();
            Fracture.PieceCount = FMath::Min(Fracture.PieceCount, MaxActiveRoofFragments - ActiveRoofFragments);
            SplitRoof(*Roof, Fracture);
            It.RemoveCurrent();
            --RemainingSplits;
        }
    }
}

void ARTSDestructionManager::SplitRoof(UStaticMeshComponent& Roof, const FRoofFracture& Fracture)
{
    const bool bMetal = Roof.ComponentHasTag(TEXT("RTSMetalRoof"));
    const auto Pieces = RTSConcreteFracture::SplitMesh(*this, RoofDamage.FindRef(&Roof), Fracture.LocalImpact,
        Fracture.PieceCount, bMetal);
    if (Pieces.Num() < 3)
    {
        return;
    }

    RoofFragments.RemoveAll([](const TWeakObjectPtr<UStaticMeshComponent>& Fragment) { return !Fragment.IsValid(); });
    for (int32 Index = 0; RoofFragments.Num() + Pieces.Num() > MaxStoredRoofFragments && Index < RoofFragments.Num();)
    {
        UStaticMeshComponent* OldFragment = RoofFragments[Index].Get();
        if (OldFragment && OldFragment->ComponentHasTag(TEXT("RTSRestingRoof")) && OldFragment->GetAttachChildren().IsEmpty())
        {
            OldFragment->DestroyComponent();
            RoofFragments.RemoveAt(Index, 1, EAllowShrinking::No);
        }
        else
        {
            ++Index;
        }
    }

    const FTransform Original = Roof.GetComponentTransform();
    const FRoofDescent* Descent = RoofDescents.FindByPredicate([&Roof](const FRoofDescent& Entry)
    {
        return Entry.Mesh.Get() == &Roof;
    });
    const FVector Velocity = Descent ? Descent->Velocity : Roof.GetPhysicsLinearVelocity();
    const FVector Spin = Descent ? Descent->AngularVelocity : Roof.GetPhysicsAngularVelocityInRadians();
    const bool bLanding = !Fracture.UpwardNormal.IsNearlyZero();
    const FVector Contact = Original.TransformPosition(Fracture.LocalImpact);
    const FVector BaseVelocity = bLanding ? FVector::VectorPlaneProject(Velocity, Fracture.UpwardNormal) : Velocity;
    UMaterialInterface* Surface = Roof.GetMaterial(0);
    UMaterialInterface* Edge = Roof.GetMaterial(1);
    const TArray<float>& Covering = Roof.GetCustomPrimitiveData().Data;

    Roof.SetNotifyRigidBodyCollision(false);
    Roof.SetSimulatePhysics(false);
    Roof.SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Roof.SetVisibility(false);
    Roof.ComponentTags.Remove(TEXT("RTSRestingRoof"));
    RoofDamage.Remove(&Roof);
    PuffsEmitted.Remove(&Roof);
    FallingRoofSections.RemoveAllSwap([&Roof](const FFallingRoofSection& State) { return State.Mesh.Get() == &Roof; });
    RoofDescents.RemoveAllSwap([&Roof](const FRoofDescent& State) { return State.Mesh.Get() == &Roof; });
    RestingRoofSections.RemoveAllSwap([&Roof](const FRestingRoofSection& State) { return State.Mesh.Get() == &Roof; });

    TArray<UStaticMeshComponent*, TInlineAllocator<RTSConcreteFracture::MaxPieces>> NewFragments;
    for (const RTSConcreteFracture::FPiece& Piece : Pieces)
    {
        UStaticMeshComponent* Fragment = NewObject<UStaticMeshComponent>(this);
        Fragment->SetupAttachment(GetRootComponent());
        Fragment->SetStaticMesh(Piece.Mesh);
        Fragment->SetMaterial(0, Surface);
        Fragment->SetMaterial(1, Edge ? Edge : ExposedConcrete.Get());
        if (Covering.Num() >= 4)
        {
            Fragment->SetCustomPrimitiveDataVector4(0, FVector4(Covering[0] + Piece.LocalCenter.X * Covering[2] / 100.0,
                Covering[1] + Piece.LocalCenter.Y * Covering[3] / 100.0, Covering[2], Covering[3]));
        }
        if (bMetal)
        {
            Fragment->ComponentTags.Add(TEXT("RTSMetalRoof"));
        }
        Fragment->SetCanEverAffectNavigation(false);
        Fragment->SetGenerateOverlapEvents(false);
        Fragment->SetCollisionObjectType(ECC_PhysicsBody);
        Fragment->SetCollisionResponseToAllChannels(ECR_Ignore);
        Fragment->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
        Fragment->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
        Fragment->SetCollisionResponseToChannel(RTSBrickCollisionChannel, ECR_Block);
        Fragment->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Fragment->ComponentTags.Add(TEXT("RTSRoofSection"));
        Fragment->ComponentTags.Add(TEXT("RTSRoofFragment"));
        const FVector Center = Original.TransformPosition(Piece.LocalCenter);
        const FVector Offset = Center - Original.GetLocation();
        const FVector Outward = bLanding ? FVector::VectorPlaneProject(Offset, Fracture.UpwardNormal).GetSafeNormal() :
            Offset.GetSafeNormal();
        Fragment->SetWorldTransform(FTransform(Original.GetRotation(),
            Center + Outward * 2.0 + Fracture.UpwardNormal * 1.8, Original.GetScale3D()));
        Fragment->RegisterComponent();
        const FVector Separation = Outward * (bLanding ? 50.0 : 84.0);
        StartFallingRoofSection(*Fragment, BaseVelocity + FVector::CrossProduct(Spin, Offset).GetClampedToMaxSize(70.0) +
            Separation + Fracture.UpwardNormal * 13.0);
        Fragment->SetPhysicsAngularVelocityInRadians(Spin.GetClampedToMaxSize(1.2) + FVector::CrossProduct(
            FVector::UpVector, Outward) * (bLanding ? 0.30 : 0.70));
        RoofFragments.Add(Fragment);
        NewFragments.Add(Fragment);
    }
    const TArray<TObjectPtr<USceneComponent>> Fixtures = Roof.GetAttachChildren();
    for (USceneComponent* Fixture : Fixtures)
    {
        UStaticMeshComponent* Closest = NewFragments[0];
        for (UStaticMeshComponent* Fragment : NewFragments)
        {
            if (FVector::DistSquared(Fragment->GetComponentLocation(), Fixture->GetComponentLocation()) <
                FVector::DistSquared(Closest->GetComponentLocation(), Fixture->GetComponentLocation()))
            {
                Closest = Fragment;
            }
        }
        Fixture->AttachToComponent(Closest, FAttachmentTransformRules::KeepWorldTransform);
    }

    EmitImpactDust(Contact, true);
    ++FracturedRoofCount;
}

void ARTSDestructionManager::ChipRoof(UStaticMeshComponent& Roof, const FVector& Position, const FVector& Velocity,
    bool bDeep)
{
    if (Roof.ComponentHasTag(TEXT("RTSInteriorStairPiece")))
    {
        return;
    }
    const FVector LocalImpact = Roof.GetComponentTransform().InverseTransformPosition(Position);
    uint8& Pattern = RoofDamage.FindOrAdd(&Roof);
    const uint8 Changed = RTSConcreteFracture::GetDamagePattern(Pattern, LocalImpact, bDeep);
    if (Changed == Pattern)
    {
        return;
    }

    const bool bMetal = Roof.ComponentHasTag(TEXT("RTSMetalRoof"));
    TObjectPtr<UStaticMesh>& Shape = FracturedRoofs.FindOrAdd(Changed | (bMetal ? 0x100 : 0));
    if (!Shape)
    {
        Shape = RTSConcreteFracture::BuildMesh(*this, Changed, true, bMetal);
    }
    if (!Shape)
    {
        return;
    }
    Pattern = Changed;
    Roof.SetStaticMesh(Shape);
    if (!Roof.GetMaterial(1))
    {
        Roof.SetMaterial(1, ExposedConcrete);
    }
    EmitImpactDust(Position, true);
    if (bMetal)
    {
        return;
    }

    const FVector Outward = (Position - Roof.GetComponentLocation()).GetSafeNormal2D();
    const FVector Side = FVector::CrossProduct(FVector::UpVector, Outward);
    const int32 Count = bDeep ? 9 : 5;
    for (int32 Index = 0; Index < Count && VisualBricks.Num() < MaxVisualBricks; ++Index)
    {
        const double Spread = Index - (Count - 1) * 0.5;
        const double Size = Index == 0 ? (bDeep ? 0.32 : 0.18) : 0.045 + 0.012 * (Index % 4);
        const FVector Kick = Velocity + Outward * (52.0 + Index * 9.0) + Side * (Spread * 27.0) +
            FVector::UpVector * (75.0 + 13.0 * (Index % 3));
        VisualBricks.Add({ FTransform(FRotator(14.0 * Index, 31.0 * Index, 7.0 * Index), Position + Side * Spread * 2.0,
            FVector(Size, Size * 0.72, Size * 0.46)), Kick, FVector(1, 0.4, 0.2).GetSafeNormal(), 0.0f, false, true });
    }
}

void ARTSDestructionManager::UpdateFallingRoofSections(float DeltaSeconds)
{
    for (int32 Index = FallingRoofSections.Num() - 1; Index >= 0; --Index)
    {
        FFallingRoofSection& Active = FallingRoofSections[Index];
        UStaticMeshComponent* Roof = Active.Mesh.Get();
        if (!Roof)
        {
            ActiveRoofFragments -= Active.bFragment;
            FallingRoofSections.RemoveAtSwap(Index, 1, EAllowShrinking::No);
            continue;
        }

        if (Roof->GetComponentLocation().Z < -800.0)
        {
            Roof->SetSimulatePhysics(false);
            Roof->SetNotifyRigidBodyCollision(false);
            Roof->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Roof->SetVisibility(false, true);
            if (Active.bFragment && Roof->GetAttachChildren().IsEmpty())
            {
                Roof->DestroyComponent();
            }
        }
        else
        {
            const FVector Velocity = Roof->GetPhysicsLinearVelocity();
            Active.DownwardSpeed = FMath::Max(0.0, -Velocity.Z);
            const bool bQuiet = Velocity.SizeSquared() < FMath::Square(8.0) &&
                Roof->GetPhysicsAngularVelocityInDegrees().SizeSquared() < FMath::Square(8.0);
            Active.QuietTime = bQuiet ? Active.QuietTime + DeltaSeconds : 0.0f;
            const bool bAsleep = !Roof->IsAnyRigidBodyAwake();
            if (!bAsleep && Active.QuietTime < 0.32f)
            {
                continue;
            }

            FHitResult Support = FindRoofSupport(*Roof);
            if (!bAsleep && !Support.bBlockingHit)
            {
                Active.QuietTime = 0.0f;
                continue;
            }
            if (Active.HardContact.IsSet())
            {
                Roof->SetSimulatePhysics(false);
                ChipRoof(*Roof, Active.HardContact.GetValue(), FVector::ZeroVector, false);
                Active.HardContact.Reset();
                Support = FindRoofSupport(*Roof);
                if (!Support.bBlockingHit && !bAsleep)
                {
                    Roof->SetNotifyRigidBodyCollision(true);
                    Roof->SetSimulatePhysics(true);
                    Active.QuietTime = 0.0f;
                    continue;
                }
            }
            MakeRoofResting(*Roof, Support.GetComponent());
        }

        PuffsEmitted.Remove(Roof);
        ActiveRoofFragments -= Active.bFragment;
        FallingRoofSections.RemoveAtSwap(Index, 1, EAllowShrinking::No);
    }
}

FHitResult ARTSDestructionManager::FindRoofSupport(const UStaticMeshComponent& Roof) const
{
    const FBox Bounds = Roof.GetStaticMesh()->GetBoundingBox();
    const FVector Mid = Bounds.GetCenter();
    const FVector Extent = Bounds.GetExtent() * 0.93;
    const auto Footprint = GetRoofFootprint(Roof);
    FCollisionQueryParams Query;
    Query.AddIgnoredComponent(&Roof);

    constexpr double ProbeDepth = 7.0;
    const FVector Samples[] = { Mid, Mid + FVector(Extent.X, Extent.Y, 0), Mid + FVector(Extent.X, -Extent.Y, 0),
        Mid + FVector(-Extent.X, Extent.Y, 0), Mid - FVector(Extent.X, Extent.Y, 0) };
    for (const FVector& Sample : Samples)
    {
        const FVector A = Roof.GetComponentTransform().TransformPosition(FVector(Sample.X, Sample.Y, Bounds.Min.Z));
        const FVector B = Roof.GetComponentTransform().TransformPosition(FVector(Sample.X, Sample.Y, Bounds.Max.Z));
        FVector Foot = A.Z < B.Z ? A : B;
        if (!Footprint.IsEmpty() && Sample != Mid)
        {
            double Nearest = TNumericLimits<double>::Max();
            for (const FVector& Vertex : Footprint)
            {
                const double Distance = FVector::DistSquared2D(Vertex, Sample);
                const FVector Candidate = Roof.GetComponentTransform().TransformPosition(Vertex);
                if (Distance < Nearest || (Distance == Nearest && Candidate.Z < Foot.Z))
                {
                    Nearest = Distance;
                    Foot = Candidate;
                }
            }
        }
        FHitResult Hit;
        if (GetWorld()->LineTraceSingleByObjectType(Hit, Foot + FVector(0, 0, 4), Foot - FVector(0, 0, ProbeDepth),
            FCollisionObjectQueryParams(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_PhysicsBody) |
                ECC_TO_BITFIELD(RTSBrickCollisionChannel)), Query) &&
            Hit.ImpactNormal.Z > 0.55)
        {
            return Hit;
        }
    }
    return {};
}

void ARTSDestructionManager::MakeRoofResting(UStaticMeshComponent& Roof, UPrimitiveComponent* Support)
{
    Roof.SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Roof.SetSimulatePhysics(true);
    Roof.PutRigidBodyToSleep();
    Roof.ComponentTags.AddUnique(TEXT("RTSRestingRoof"));
    RestingRoofSections.Add({ &Roof, Support });
}

void ARTSDestructionManager::CheckRestingRoofSupports()
{
    for (int32 Index = RestingRoofSections.Num() - 1; Index >= 0; --Index)
    {
        const FRestingRoofSection& Resting = RestingRoofSections[Index];
        if (UStaticMeshComponent* Roof = Resting.Mesh.Get())
        {
            const UPrimitiveComponent* Support = Resting.Support.Get();
            const bool bSupportRemoved = Resting.Support.IsStale() ||
                (Support && (!Support->IsRegistered() || Support->GetCollisionEnabled() == ECollisionEnabled::NoCollision));
            if (!Roof->IsAnyRigidBodyAwake() && !bSupportRemoved)
            {
                continue;
            }
            const bool bFragment = Roof->ComponentHasTag(TEXT("RTSRoofFragment"));
            if (bFragment ? ActiveRoofFragments >= MaxActiveRoofFragments :
                GetSimulatedRoofSectionCount() >= MaxSimulatedRoofSections)
            {
                continue;
            }
            Roof->ComponentTags.Remove(TEXT("RTSRestingRoof"));
            Roof->WakeAllRigidBodies();
            FFallingRoofSection& State = FallingRoofSections.AddDefaulted_GetRef();
            State.Mesh = Roof;
            State.bFragment = bFragment;
            ActiveRoofFragments += bFragment;
        }
        RestingRoofSections.RemoveAtSwap(Index, 1, EAllowShrinking::No);
    }
}

void ARTSDestructionManager::LaunchDebrisSample(const TArray<FTransform>& BrokenBricks, const FRTSBlast& Blast,
    int32 Limit, FFrameBudget& Budget)
{
    const int32 Requested = FMath::Min(FMath::Min3(BrokenBricks.Num(), Limit, Budget.NewDebris),
        MaxActiveDebris - ActiveDebris.Num());
    while (FreeDebris.Num() < Requested && DebrisPool.Num() < MaxActiveDebris + MaxRestingDebris)
    {
        AllocateBrick();
    }
    const int32 SampleCount = FMath::Min(Requested, FreeDebris.Num());
    int32 PhysicalIndex = 0;
    for (int32 Index = 0; Index < BrokenBricks.Num(); ++Index)
    {
        const bool bPhysical = PhysicalIndex < SampleCount && Index == PhysicalIndex * BrokenBricks.Num() / SampleCount;
        if (bPhysical)
        {
            LaunchDebris(BrokenBricks[Index], Blast, true);
            ++PhysicalIndex;
        }
        else if (Budget.NewVisualBricks > 0 && VisualBricks.Num() < MaxVisualBricks)
        {
            LaunchDebris(BrokenBricks[Index], Blast, false);
            --Budget.NewVisualBricks;
        }
    }
    Budget.NewDebris -= SampleCount;
}

void ARTSDestructionManager::LaunchDebris(const FTransform& Transform, const FRTSBlast& Blast, bool bPhysical)
{
    const FVector Velocity = Blast.GetDebrisVelocity(Transform.GetLocation());
    const FVector Horizontal = Velocity.GetSafeNormal2D();
    const FVector SpinAxis = Horizontal.IsNearlyZero() ? FVector::XAxisVector :
        FVector::CrossProduct(FVector::UpVector, Horizontal);
    if (!bPhysical)
    {
        VisualBricks.Add({ Transform, Velocity, SpinAxis });
        return;
    }

    const int32 PoolIndex = FreeDebris.Pop(EAllowShrinking::No);
    UStaticMeshComponent* Brick = DebrisPool[PoolIndex];
    PuffsEmitted.Remove(Brick);
    Brick->SetWorldTransform(Transform, false, nullptr, ETeleportType::TeleportPhysics);
    Brick->SetVisibility(true);
    Brick->SetNotifyRigidBodyCollision(true);
    Brick->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Brick->SetSimulatePhysics(true);
    Brick->SetPhysicsLinearVelocity(Velocity);
    Brick->SetPhysicsAngularVelocityInDegrees(SpinAxis * FMath::Clamp(Velocity.Size() * 0.6, 90.0, 480.0));
    ActiveDebris.Add({ PoolIndex, Blast.EventId });
}

void ARTSDestructionManager::UpdateVisualBricks(float DeltaSeconds)
{
    for (int32 Index = VisualBricks.Num() - 1; Index >= 0; --Index)
    {
        FVisualBrick& Brick = VisualBricks[Index];
        Brick.Age += DeltaSeconds;
        if (Brick.Age >= VisualBrickLifetime)
        {
            VisualBricks.RemoveAtSwap(Index, 1, EAllowShrinking::No);
        }
        else if (!Brick.bLanded)
        {
            Brick.Velocity.Z += GetWorld()->GetGravityZ() * DeltaSeconds;
            Brick.Transform.AddToTranslation(Brick.Velocity * DeltaSeconds);
            Brick.Transform.ConcatenateRotation(FQuat(Brick.SpinAxis, 3.2 * DeltaSeconds));
            const double GroundHeight = Brick.Transform.GetScale3D().Z * 50.0;
            if (Brick.Transform.GetLocation().Z <= GroundHeight)
            {
                FVector Position = Brick.Transform.GetLocation();
                Position.Z = GroundHeight;
                Brick.Transform.SetLocation(Position);
                Brick.bLanded = true;
                EmitImpactDust(Position - FVector(0, 0, GroundHeight), false);
            }
        }
    }

    const int32 VisibleCount = VisualBricks.Num();
    const int32 UpdatedCount = FMath::Max(PreviousVisualCount, VisibleCount);
    for (int32 Index = 0; Index < UpdatedCount; ++Index)
    {
        FTransform& Instance = VisualTransforms[Index];
        FTransform& Chip = ChipTransforms[Index];
        Instance.SetScale3D(FVector::ZeroVector);
        Chip.SetScale3D(FVector::ZeroVector);
        if (Index < VisibleCount)
        {
            const FVisualBrick& Brick = VisualBricks[Index];
            FTransform& Visible = Brick.bConcrete ? Chip : Instance;
            Visible = Brick.Transform;
            const float Fade = 1.0f - FMath::Clamp(
                (Brick.Age - VisualBrickFadeStart) / (VisualBrickLifetime - VisualBrickFadeStart), 0.0f, 1.0f);
            Visible.MultiplyScale3D(FVector(Fade));
        }
    }
    if (UpdatedCount > 0)
    {
        CosmeticDebris->BatchUpdateInstancesTransforms(0, MakeArrayView(VisualTransforms.GetData(), UpdatedCount),
            true, true, true);
        ConcreteChips->BatchUpdateInstancesTransforms(0, MakeArrayView(ChipTransforms.GetData(), UpdatedCount),
            true, true, true);
    }
    PreviousVisualCount = VisibleCount;
}

void ARTSDestructionManager::UpdateBrickPhysics(float DeltaSeconds)
{
    for (int32 Index = ActiveDebris.Num() - 1; Index >= 0; --Index)
    {
        FActiveBrick& Active = ActiveDebris[Index];
        UStaticMeshComponent* Brick = DebrisPool[Active.PoolIndex];
        if (Brick->GetComponentLocation().Z < -800.0)
        {
            RecycleBrick(Active.PoolIndex);
        }
        else
        {
            Active.Age += DeltaSeconds;
            const bool bQuiet = Brick->GetPhysicsLinearVelocity().SizeSquared() < FMath::Square(8.0) &&
                Brick->GetPhysicsAngularVelocityInDegrees().SizeSquared() < FMath::Square(10.0);
            Active.QuietTime = bQuiet ? Active.QuietTime + DeltaSeconds : 0.0f;
            if (Active.Age < MinDebrisAge || (Brick->IsAnyRigidBodyAwake() && Active.QuietTime < 0.32f))
            {
                continue;
            }

            Brick->PutRigidBodyToSleep();
            PuffsEmitted.Remove(Brick);
            if (RestingBricks.Num() == MaxRestingDebris)
            {
                RecycleBrick(RestingBricks[0].PoolIndex);
                RestingBricks.RemoveAt(0, 1, EAllowShrinking::No);
            }
            RestingBricks.Add(Active);
        }
        ActiveDebris.RemoveAtSwap(Index, 1, EAllowShrinking::No);
    }

    for (int32 Index = RestingBricks.Num() - 1; Index >= 0; --Index)
    {
        const FActiveBrick& Resting = RestingBricks[Index];
        UStaticMeshComponent* Brick = DebrisPool[Resting.PoolIndex];
        if (!Brick->IsAnyRigidBodyAwake())
        {
            continue;
        }
        if (ActiveDebris.Num() == MaxActiveDebris)
        {
            Brick->PutRigidBodyToSleep();
            continue;
        }

        ActiveDebris.Add({ Resting.PoolIndex, Resting.BlastEventId });
        RestingBricks.RemoveAt(Index, 1, EAllowShrinking::No);
    }
}

void ARTSDestructionManager::RecycleBrick(int32 PoolIndex)
{
    UStaticMeshComponent* Brick = DebrisPool[PoolIndex];
    Brick->SetSimulatePhysics(false);
    Brick->SetNotifyRigidBodyCollision(false);
    Brick->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Brick->SetVisibility(false);
    FreeDebris.Add(PoolIndex);
    PuffsEmitted.Remove(Brick);
}

void ARTSDestructionManager::OnDebrisWake(UPrimitiveComponent* Component, FName BoneName)
{
    SetActorTickEnabled(true);
}

void ARTSDestructionManager::OnDebrisHit(UPrimitiveComponent* HitComponent, AActor* OtherActor,
    UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
    if (!HitComponent || !OtherComp || Hit.ImpactNormal.Z <= 0.55 ||
        (OtherComp->GetCollisionObjectType() != ECC_WorldStatic &&
            OtherComp->GetCollisionObjectType() != RTSBrickCollisionChannel &&
            !OtherComp->ComponentHasTag(TEXT("RTSRestingRoof"))) ||
        NormalImpulse.SizeSquared() <= FMath::Square(90.0))
    {
        return;
    }

    EmitRigidImpactDust(*HitComponent, Hit.ImpactPoint);
    if (UStaticMeshComponent* Roof = Cast<UStaticMeshComponent>(HitComponent);
        Roof && (Roof->ComponentHasTag(TEXT("RTSRoofSection")) || Roof->ComponentHasTag(TEXT("RTSInteriorDeck"))) &&
            !Roof->ComponentHasTag(TEXT("RTSRoofFragment")))
    {
        FFallingRoofSection* Section = FallingRoofSections.FindByPredicate([Roof](const FFallingRoofSection& State)
        {
            return State.Mesh.Get() == Roof;
        });
        if (!Section)
        {
            return;
        }
        const double ApproachSpeed = Section->DownwardSpeed * Hit.ImpactNormal.Z;
        const double ImpulseSpeed = NormalImpulse.Size() / FMath::Max(1.0f, Roof->GetMass());
        // The solver can report a large impulse while resolving minor overlap between thin slabs.
        const double ImpactSpeed = FMath::Max(ApproachSpeed, FMath::Min(ImpulseSpeed, ApproachSpeed * 1.35 + 40.0));
        if (ImpactSpeed >= RoofLandingFractureSpeed)
        {
            RecordRoofFracture(*Roof, Hit, ImpactSpeed);
            Section->HardContact.Reset();
        }
        else if (ImpactSpeed >= 170.0 && !Section->HardContact.IsSet())
        {
            Section->HardContact = Hit.ImpactPoint;
        }
    }
}

void ARTSDestructionManager::RecordRoofFracture(UStaticMeshComponent& Roof, const FHitResult& Hit, double ImpactSpeed)
{
    const int32 Count = FMath::RoundToInt(FMath::GetMappedRangeValueClamped(
        FVector2D(RoofLandingFractureSpeed, 1020.0), FVector2D(3.0, 5.0), ImpactSpeed));
    PendingRoofFractures.FindOrAdd(&Roof, FRoofFracture{
        Roof.GetComponentTransform().InverseTransformPosition(Hit.ImpactPoint), Count, Hit.ImpactNormal });
}

void ARTSDestructionManager::EmitRigidImpactDust(UPrimitiveComponent& Piece, const FVector& Position)
{
    if (!PuffsEmitted.Contains(&Piece))
    {
        PuffsEmitted.Add(&Piece);
        EmitImpactDust(Position, Piece.ComponentHasTag(TEXT("RTSRoofSection")));
    }
}

void ARTSDestructionManager::EmitImpactDust(const FVector& Position, bool bLarge)
{
    const ARTSGameMode* GameMode = GetWorld()->GetAuthGameMode<ARTSGameMode>();
    if (ARTSDestructionEffects* Effects = GameMode ? GameMode->GetDestructionEffects() : nullptr)
    {
        Effects->PlayImpact(Position, bLarge);
    }
}
