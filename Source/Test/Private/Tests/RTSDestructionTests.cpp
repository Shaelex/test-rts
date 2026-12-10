#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ProfilingDebugging/MiscTrace.h"
#include "RTSDestructionEffects.h"
#include "RTSDestructionManager.h"
#include "RTSGameMode.h"
#include "RTSMasonryBuilding.h"
#include "RTSConcreteFracture.h"
#include "RTSPlayerController.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"

namespace
{
    class FVerifyMasonryDestruction final : public IAutomationLatentCommand
    {
    public:
        explicit FVerifyMasonryDestruction(FAutomationTestBase* InTest) : Test(InTest) {}

        bool Update() override
        {
            UWorld* World = AutomationCommon::GetAnyGameWorld();
            ARTSGameMode* GameMode = World ? World->GetAuthGameMode<ARTSGameMode>() : nullptr;
            ARTSDestructionManager* Manager = GameMode ? GameMode->GetDestructionManager() : nullptr;
            if (FPlatformTime::Seconds() - StartTime > 18.0)
            {
                Test->AddError(FString::Printf(TEXT("Destruction timed out: %d pending blasts, %d active bricks, "
                    "%d active roof pieces, stress queued %d, wake target set %d, initial slab Z %.1f (visible %d, resting %d)."),
                    Manager ? Manager->GetPendingBlastCount() : -1, Manager ? Manager->GetActiveDebrisCount() : -1,
                    Manager ? Manager->GetFallingRoofSectionCount() : -1, bStressQueued, WakeTarget.IsValid(),
                    DirectRoof.IsValid() ? DirectRoof->GetComponentLocation().Z : -999.0,
                    DirectRoof.IsValid() && DirectRoof->IsVisible(),
                    DirectRoof.IsValid() && DirectRoof->ComponentHasTag(TEXT("RTSRestingRoof"))));
                return true;
            }
            if (!Manager)
            {
                return false;
            }
            if (WakeTarget.IsValid())
            {
                if (!WakeTarget->IsAnyRigidBodyAwake())
                {
                    return false;
                }
                Test->TestTrue(TEXT("A subsequent blast wakes the settled concrete"), WakeTarget->IsSimulatingPhysics());
                Test->TestTrue(TEXT("The settled concrete moves after the wave wakes it"),
                    WakeTarget->GetPhysicsLinearVelocity().SizeSquared2D() > FMath::Square(12.0) ||
                    FVector::DistSquared2D(WakeTarget->GetComponentLocation(), WakeStart) > FMath::Square(3.0));
                Test->TestTrue(TEXT("The foundation remains after the debris settles and is moved again"),
                    Footing.IsValid() && Footing->GetInstanceCount() >= FootingCountAtBreach && FootingCountAtBreach > 0);
                return true;
            }

            const FVector RayStart(-110, 340, 64);
            const FVector RayEnd(-110, 605, 64);
            const FVector RayDirection = FVector::YAxisVector;
            const FVector UpperOffset(0, 0, 224);
            const FVector RoofTarget(-185, 816, 414);
            if (!bRoofHitQueued)
            {
                FHitResult ApertureHit;
                const FVector Window(-354, 550, 150);
                Test->TestFalse(TEXT("The window is open through the front wall"), World->LineTraceSingleByChannel(
                    ApertureHit, Window - FVector(0, 100, 0), Window + FVector(0, 120, 0), ECC_Visibility));
                const FVector Door(-210, 550, 107);
                Test->TestFalse(TEXT("The doorway fits the soldier capsule"), World->SweepSingleByObjectType(
                    ApertureHit, Door - FVector(0, 100, 0), Door + FVector(0, 120, 0), FQuat::Identity,
                    FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(34.0f, 92.0f)));
                const FVector Jamb(-300, 550, 150);
                Test->TestTrue(TEXT("The masonry beside the window still blocks"), World->LineTraceSingleByChannel(
                    ApertureHit, Jamb - FVector(0, 100, 0), Jamb + FVector(0, 120, 0), ECC_Visibility));
                bool bSmallPlates = true;
                int32 AttachedFixtures = 0;
                for (TActorIterator<ARTSMasonryBuilding> Building(World); Building; ++Building)
                {
                    TInlineComponentArray<UStaticMeshComponent*> Sections(*Building);
                    for (UStaticMeshComponent* Section : Sections)
                    {
                        if (Section->ComponentHasTag(TEXT("RTSRoofSection")))
                        {
                            InitialRoofHeights.Add(Section, Section->GetComponentLocation().Z);
                            const FVector Size = Section->GetStaticMesh()->GetBoundingBox().GetSize() *
                                Section->GetComponentScale();
                            bSmallPlates &= Size.X <= 62.5 && Size.Y <= 63.0 && Size.Z <= 17.0;
                            AttachedFixtures += Section->GetAttachChildren().Num();
                        }
                    }
                }
                Test->TestTrue(TEXT("Both buildings have smaller, thinner roof sections"),
                    InitialRoofHeights.Num() >= 60 && bSmallPlates);
                Test->TestTrue(TEXT("Roof fixtures are attached to the replacement plates"), AttachedFixtures >= 2);
                FHitResult RoofHit;
                World->LineTraceSingleByChannel(RoofHit, RoofTarget + FVector(0, 0, 80),
                    RoofTarget - FVector(0, 0, 80), ECC_Visibility);
                DirectRoof = Cast<UStaticMeshComponent>(RoofHit.GetComponent());
                InitialRoofMesh = DirectRoof.IsValid() ? DirectRoof->GetStaticMesh() : nullptr;
                Test->TestNotNull(TEXT("The test can track the central roof plate"), DirectRoof.Get());
                Test->TestTrue(TEXT("A roof impact can be queued"), Manager->QueueBlast(RoofTarget));
                bRoofHitQueued = true;
                return false;
            }
            if (!bGrenadeThrown)
            {
                ARTSPlayerController* Player = Cast<ARTSPlayerController>(World->GetFirstPlayerController());
                if (!Player || Manager->GetReleasedRoofSectionCount() == 0)
                {
                    return false;
                }

                FHitResult Hit;
                const FVector Above(0, 0, 80);
                const FVector NeighborOffset(155, 0, 0);
                Test->TestEqual(TEXT("The impact opens one local hole"), Manager->GetReleasedRoofSectionCount(), 1);
                Test->TestTrue(TEXT("Direct impact changes the geometry of the original slab"),
                    DirectRoof.IsValid() && DirectRoof->GetStaticMesh() != InitialRoofMesh.Get());
                Test->TestFalse(TEXT("The hole is open in collision"), World->LineTraceSingleByChannel(
                    Hit, RoofTarget + Above, RoofTarget - Above, ECC_Visibility));
                Test->TestTrue(TEXT("The neighboring roof section stays attached"), World->LineTraceSingleByChannel(
                    Hit, RoofTarget + NeighborOffset + Above, RoofTarget + NeighborOffset - Above, ECC_Visibility));
                if (UStaticMeshComponent* Slab = DirectRoof.Get())
                {
                    // A horizontal upside-down slab may settle on that face. Landing must not turn it over.
                    const double HalfHeight = Slab->GetStaticMesh()->GetBoundingBox().GetExtent().Z * Slab->GetComponentScale().Z;
                    Slab->SetWorldLocationAndRotation(FVector(30, -185, HalfHeight + 3.0), FRotator(180, 0, 0),
                        false, nullptr, ETeleportType::TeleportPhysics);
                    Slab->SetPhysicsLinearVelocity(FVector::ZeroVector);
                    Slab->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
                }
                Test->TestTrue(TEXT("The upper masonry is present before the breach"), World->LineTraceSingleByChannel(
                    Hit, RayStart + UpperOffset, RayEnd + UpperOffset, ECC_Visibility));
                World->LineTraceSingleByChannel(Hit, RayStart, RayEnd, ECC_Visibility);
                DamagedBuilding = Cast<ARTSMasonryBuilding>(Hit.GetActor());
                if (DamagedBuilding.IsValid())
                {
                    DamagedPanel = DamagedBuilding->GetWallPanelIndex(Hit.GetComponent());
                    InitialBricks = DamagedPanel != INDEX_NONE ? DamagedBuilding->GetRemainingBrickCount(DamagedPanel) : 0;
                    TInlineComponentArray<UInstancedStaticMeshComponent*> Instances(DamagedBuilding.Get());
                    for (UInstancedStaticMeshComponent* Component : Instances)
                    {
                        if (Component->ComponentHasTag(TEXT("RTSWallFooting")))
                        {
                            Footing = Component;
                            break;
                        }
                    }
                    Test->TestTrue(TEXT("An intact wall has no exposed foundations"),
                        Footing.IsValid() && Footing->GetInstanceCount() == 0);
                }
                if (!Test->TestTrue(TEXT("The intact lower wall blocks a trace"), Hit.GetActor() &&
                    Hit.GetActor()->IsA<ARTSMasonryBuilding>()) ||
                    !Test->TestNotNull(TEXT("A grenade can target the lower wall"),
                        Player->ThrowGrenadeAlongRay(RayStart, RayDirection)))
                {
                    return true;
                }
                bGrenadeThrown = true;
                return false;
            }

            PeakActiveDebris = FMath::Max(PeakActiveDebris, Manager->GetActiveDebrisCount());
            PeakSimulatedRoofSections = FMath::Max(PeakSimulatedRoofSections, Manager->GetSimulatedRoofSectionCount());
            PeakRoofFragments = FMath::Max(PeakRoofFragments, Manager->GetActiveRoofFragmentCount());
            if (!bStressQueued && Manager->GetBrokenPanelCount() > 0)
            {
                FHitResult Hit;
                if (!bSecondHitQueued)
                {
                    const int32 Remaining = DamagedPanel != INDEX_NONE && DamagedBuilding.IsValid()
                        ? DamagedBuilding->GetRemainingBrickCount(DamagedPanel) : 0;
                    Test->TestTrue(TEXT("One hit removes individual bricks without erasing its panel"),
                        Remaining > 0 && Remaining < InitialBricks);
                    Test->TestTrue(TEXT("A second nearby hit can widen the hole"),
                        Manager->QueueBlast(FVector(RayStart.X + 94, 550, RayStart.Z)));
                    bSecondHitQueued = true;
                    return false;
                }
                if (World->LineTraceSingleByChannel(Hit, RayStart + UpperOffset, RayEnd + UpperOffset, ECC_Visibility))
                {
                    if (FPlatformTime::Seconds() - StartTime > 5.0)
                    {
                        Test->AddError(TEXT("The upper masonry stayed suspended above an open wall section."));
                        return true;
                    }
                    return false;
                }
                if (Manager->GetPendingBlastCount() > 0)
                {
                    return false;
                }
                if (!DirectRoof.IsValid() || DirectRoof->GetComponentLocation().Z >= 90.0 ||
                    (DirectRoof->IsVisible() && !DirectRoof->ComponentHasTag(TEXT("RTSRestingRoof"))))
                {
                    return false;
                }
                if (DirectRoof->IsVisible())
                {
                    Test->TestTrue(TEXT("A slab that survives landing preserves the face that hit the ground"),
                        DirectRoof->GetUpVector().Z < -0.95);
                }
                else
                {
                    Test->TestTrue(TEXT("A slab that broke at ground level leaves no hidden collider"),
                        Manager->GetFracturedRoofCount() > 0 && DirectRoof->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
                }

                Test->TestFalse(TEXT("The breach removes the actual wall collider"),
                    World->LineTraceSingleByChannel(Hit, RayStart, RayEnd, ECC_Visibility));
                FootingCountAtBreach = Footing.IsValid() ? Footing->GetInstanceCount() : 0;
                bool bFootingAtBreach = false;
                for (int32 Index = 0; Index < FootingCountAtBreach; ++Index)
                {
                    FTransform Instance;
                    Footing->GetInstanceTransform(Index, Instance, true);
                    const FVector Position = Instance.GetLocation();
                    bFootingAtBreach |= FMath::Abs(Position.X - RayStart.X) < 70.0 &&
                        Position.Y > RayStart.Y && Position.Y < RayEnd.Y && Position.Z < 12.0;
                }
                Test->TestTrue(TEXT("Ground-course damage reveals a low foundation at the breach"), bFootingAtBreach);
                Test->TestTrue(TEXT("The foundation does not block movement or target traces"),
                    Footing.IsValid() && Footing->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
                Test->AddInfo(TEXT("The upper masonry above the removed support fell."));
                const FVector SideOffset(-390, 0, 0);
                Test->TestTrue(TEXT("The supported part of the upper facade remains standing"), World->LineTraceSingleByChannel(
                    Hit, RayStart + UpperOffset + SideOffset, RayEnd + UpperOffset + SideOffset, ECC_Visibility));
                BrokenBeforeStress = Manager->GetBrokenPanelCount();

                TRACE_BOOKMARK(TEXT("RTS masonry burst queued"));
                constexpr int32 RequestedBlasts = 96;
                for (int32 Index = 0; Index < RequestedBlasts; ++Index)
                {
                    const bool bNorth = Index % 2 == 0;
                    const double X = -460.0 + ((Index / 2) % 8) * 112.0;
                    const double Z = 55.0 + ((Index / 16) % 3) * 105.0;
                    AcceptedBlasts += Manager->QueueBlast(FVector(X, bNorth ? 550.0 : -540.0, Z));
                }
                Test->TestEqual(TEXT("The burst is capped by the blast queue"), AcceptedBlasts,
                    ARTSDestructionManager::MaxQueuedBlasts);
                bStressQueued = true;
            }

            int32 DroppedSections = 0;
            for (const TPair<TWeakObjectPtr<UStaticMeshComponent>, double>& Roof : InitialRoofHeights)
            {
                if (const UStaticMeshComponent* Section = Roof.Key.Get())
                {
                    DroppedSections += Roof.Value - Section->GetComponentLocation().Z > 55.0;
                }
            }
            if (bStressQueued && DroppedSections > 1 && Manager->GetPendingBlastCount() == 0 &&
                Manager->GetRestingDebrisCount() > 0)
            {
                // Other debris can still move when a suitable roof fragment has settled.
                TInlineComponentArray<UStaticMeshComponent*> Pieces(Manager);
                for (UStaticMeshComponent* Piece : Pieces)
                {
                    if (Piece->ComponentHasTag(TEXT("RTSRestingRoof")) && Piece->GetComponentLocation().Z < 65.0 &&
                        Piece->IsSimulatingPhysics() && !Piece->IsAnyRigidBodyAwake())
                    {
                        WakeTarget = Piece;
                        break;
                    }
                }
                if (!WakeTarget.IsValid())
                {
                    return false;
                }
                TRACE_BOOKMARK(TEXT("RTS masonry burst drained"));
                Test->TestTrue(TEXT("The burst destroys more wall panels"), Manager->GetBrokenPanelCount() > BrokenBeforeStress);
                Test->TestTrue(TEXT("Chaos simulated debris within the global cap"),
                    PeakActiveDebris > 0 && PeakActiveDebris <= ARTSDestructionManager::MaxActiveDebris);
                Test->TestTrue(TEXT("Chaos simulated roof sections within the global cap"), PeakSimulatedRoofSections > 0 &&
                    PeakSimulatedRoofSections <= ARTSDestructionManager::MaxSimulatedRoofSections);
                Test->TestTrue(TEXT("Roof fragments remain within their simulation budget"),
                    PeakRoofFragments <= ARTSDestructionManager::MaxActiveRoofFragments);
                Test->TestTrue(TEXT("Loss of support released additional roof sections"), Manager->GetReleasedRoofSectionCount() > 1);
                Test->TestTrue(TEXT("The unsupported central plate landed instead of remaining aloft"),
                    DirectRoof.IsValid() && DirectRoof->GetComponentLocation().Z < 110.0);
                Test->TestTrue(TEXT("The enlarged pool can keep more than 64 bricks active"),
                    PeakActiveDebris > 64 && PeakActiveDebris <= ARTSDestructionManager::MaxActiveDebris);
                const ARTSDestructionEffects* Effects = GameMode->GetDestructionEffects();
                Test->TestTrue(TEXT("Falling debris spawns ground-impact dust"), Effects && Effects->GetImpactCount() > 0);
                Test->AddInfo(FString::Printf(TEXT("96 requested blasts, %d accepted, %d wall panels broken, "
                    "%d peak active bricks, %d resting bricks, %d roof sections released, %d fractured, "
                    "%d peak active slabs and %d peak active roof fragments."), AcceptedBlasts,
                    Manager->GetBrokenPanelCount(), PeakActiveDebris, Manager->GetRestingDebrisCount(),
                    Manager->GetReleasedRoofSectionCount(), Manager->GetFracturedRoofCount(), PeakSimulatedRoofSections,
                    PeakRoofFragments));

                const FVector Position = WakeTarget->GetComponentLocation();
                WakeStart = Position;
                const FRTSBlast FollowUp{ Position + FVector(55, 0, 38), FVector::UpVector, 1.3f };
                TMap<TWeakObjectPtr<UPrimitiveComponent>, FRTSWavePath> Paths;
                const int32 RestingBeforeFollowUp = Manager->GetRestingDebrisCount();
                Manager->PushDebrisThroughWavefront(FollowUp, 0.0, FollowUp.GetWaveRadius(FRTSBlast::WaveDuration), Paths);
                Test->TestTrue(TEXT("The next wave also mobilizes sleeping bricks"),
                    Manager->GetRestingDebrisCount() < RestingBeforeFollowUp);
                return false;
            }
            return false;
        }

    private:
        FAutomationTestBase* Test;
        const double StartTime = FPlatformTime::Seconds();
        TMap<TWeakObjectPtr<UStaticMeshComponent>, double> InitialRoofHeights;
        TWeakObjectPtr<UStaticMeshComponent> DirectRoof;
        TWeakObjectPtr<UStaticMeshComponent> WakeTarget;
        FVector WakeStart = FVector::ZeroVector;
        TWeakObjectPtr<UStaticMesh> InitialRoofMesh;
        TWeakObjectPtr<ARTSMasonryBuilding> DamagedBuilding;
        TWeakObjectPtr<UInstancedStaticMeshComponent> Footing;
        int32 FootingCountAtBreach = 0;
        int32 DamagedPanel = INDEX_NONE;
        int32 InitialBricks = 0;
        int32 AcceptedBlasts = 0;
        int32 BrokenBeforeStress = 0;
        int32 PeakActiveDebris = 0;
        int32 PeakSimulatedRoofSections = 0;
        int32 PeakRoofFragments = 0;
        bool bRoofHitQueued = false;
        bool bGrenadeThrown = false;
        bool bSecondHitQueued = false;
        bool bStressQueued = false;
    };

    class FVerifyRoofFracture final : public IAutomationLatentCommand
    {
    public:
        explicit FVerifyRoofFracture(FAutomationTestBase* InTest) : Test(InTest) {}

        bool Update() override
        {
            if (FPlatformTime::Seconds() - StartTime > 12.0)
            {
                Test->AddError(FString::Printf(TEXT("Roof fracture timed out at stage %d, resting test slab Z %.1f "
                    "(visible %d, simulating %d)."), Stage, RestingSlab.IsValid() ? RestingSlab->GetComponentLocation().Z : -999.0,
                    RestingSlab.IsValid() && RestingSlab->IsVisible(), RestingSlab.IsValid() && RestingSlab->IsSimulatingPhysics()));
                return true;
            }
            UWorld* World = AutomationCommon::GetAnyGameWorld();
            ARTSGameMode* GameMode = World ? World->GetAuthGameMode<ARTSGameMode>() : nullptr;
            ARTSDestructionManager* Manager = GameMode ? GameMode->GetDestructionManager() : nullptr;
            if (!Manager)
            {
                return false;
            }
            if (Stage == 0)
            {
                FHitResult BlastHit;
                FHitResult DropHit;
                FHitResult RestingHit;
                const FVector Height(0, 0, 520);
                const FVector BlastXY(-190, 817, 0);
                const FVector DropXY(166, -758, 0);
                const FVector RestingXY(540, -970, 0);
                World->LineTraceSingleByChannel(BlastHit, BlastXY + Height, BlastXY, ECC_Visibility);
                World->LineTraceSingleByChannel(DropHit, DropXY + Height, DropXY, ECC_Visibility);
                World->LineTraceSingleByChannel(RestingHit, RestingXY + Height, RestingXY, ECC_Visibility);
                BlastSlab = Cast<UStaticMeshComponent>(BlastHit.GetComponent());
                DropSlab = Cast<UStaticMeshComponent>(DropHit.GetComponent());
                RestingSlab = Cast<UStaticMeshComponent>(RestingHit.GetComponent());
                RestingRoofPoint = RestingHit.ImpactPoint;
                if (!Test->TestTrue(TEXT("Roof slabs can be tracked before the blast, impact, and resting tests"),
                    BlastSlab.IsValid() && DropSlab.IsValid() && RestingSlab.IsValid() &&
                    BlastSlab->ComponentHasTag(TEXT("RTSRoofSection")) && DropSlab->ComponentHasTag(TEXT("RTSRoofSection"))))
                {
                    return true;
                }
                Test->TestTrue(TEXT("Queue a strong roof explosion"), Manager->QueueBlast(
                    FRTSBlast{ BlastHit.ImpactPoint, FVector::UpVector, 10.0f }));
                ++Stage;
            }
            else if (Stage == 1 && BlastSlab.IsValid() && !BlastSlab->IsVisible())
            {
                TInlineComponentArray<UStaticMeshComponent*> Pieces(Manager);
                TSet<FIntPoint> Footprints;
                for (const UStaticMeshComponent* Piece : Pieces)
                {
                    if (Piece->ComponentHasTag(TEXT("RTSRoofFragment")))
                    {
                        const FVector Size = Piece->GetStaticMesh()->GetBoundingBox().GetSize();
                        Footprints.Add(FIntPoint(FMath::RoundToInt(Size.X), FMath::RoundToInt(Size.Y)));
                    }
                }
                Test->TestTrue(TEXT("A x10 explosion produces many simulated pieces of different sizes"),
                    Manager->GetActiveRoofFragmentCount() >= 8 && Footprints.Num() >= 7);
                Test->TestEqual(TEXT("The old slab stops blocking the scene"),
                    BlastSlab->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
                const FBox Bounds = DropSlab->GetStaticMesh()->GetBoundingBox();
                const FVector DropTarget = DropSlab->GetComponentTransform().TransformPosition(FVector(0, 0, Bounds.Max.Z));
                Test->TestTrue(TEXT("Queue a light hit to free the impact test slab"), Manager->QueueBlast(DropTarget));
                ++Stage;
            }
            else if (Stage == 2 && DropSlab.IsValid() && DropSlab->IsSimulatingPhysics())
            {
                DropSlab->SetWorldLocationAndRotation(FVector(24, 0, 300), FRotator(11, 0, 7), false, nullptr,
                    ETeleportType::TeleportPhysics);
                DropSlab->SetPhysicsLinearVelocity(FVector(0, 0, -180));
                DropSlab->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
                ++Stage;
            }
            else if (Stage == 3 && DropSlab.IsValid() && !DropSlab->IsVisible())
            {
                Test->TestEqual(TEXT("No intact collider remains after the floor impact"),
                    DropSlab->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
                TInlineComponentArray<UStaticMeshComponent*> Pieces(Manager);
                int32 Nearby = 0;
                for (const UStaticMeshComponent* Piece : Pieces)
                {
                    if (Piece->ComponentHasTag(TEXT("RTSRoofFragment")) && Piece->GetComponentLocation().Z < 90.0 &&
                        FVector::DistSquared2D(Piece->GetComponentLocation(), FVector(24, 0, 0)) < FMath::Square(150.0))
                    {
                        ++Nearby;
                    }
                }
                if (Nearby < 3 || Manager->GetSimulatedRoofSectionCount() > ARTSDestructionManager::MaxSimulatedRoofSections - 3)
                {
                    return false;
                }
                Test->TestTrue(TEXT("The test impact broke another slab"), Manager->GetFracturedRoofCount() >= 2);
                Test->TestTrue(TEXT("The floor impact leaves three to five larger fragments"), Nearby >= 3 && Nearby <= 5);
                ARTSMasonryBuilding* Building = Cast<ARTSMasonryBuilding>(RestingSlab->GetOwner());
                if (!Test->TestTrue(TEXT("The next roof section was still held and can be released"), Building &&
                    Building->DamageStructuralSection(RestingSlab.Get(), FRTSBlast{RestingRoofPoint})))
                {
                    return true;
                }
                Manager->QueueStructuralCollapse(*Building);
                ++Stage;
            }
            else if (Stage == 4 && RestingSlab.IsValid() && RestingSlab->IsSimulatingPhysics())
            {
                const double HalfHeight = RestingSlab->GetStaticMesh()->GetBoundingBox().GetExtent().Z *
                    RestingSlab->GetComponentScale().Z;
                RestingSlab->SetWorldLocationAndRotation(FVector(540, 0, HalfHeight + 0.5), FQuat::Identity, false,
                    nullptr, ETeleportType::TeleportPhysics);
                RestingSlab->SetPhysicsLinearVelocity(FVector::ZeroVector);
                RestingSlab->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
                RestingSlab->PutRigidBodyToSleep();
                ++Stage;
            }
            else if (Stage == 5 && RestingSlab.IsValid() && RestingSlab->ComponentHasTag(TEXT("RTSRestingRoof")))
            {
                const FRTSBlast FollowUp{RestingSlab->GetComponentLocation() + FVector(40, 0, 30), FVector::UpVector, 10.0f};
                TMap<TWeakObjectPtr<UPrimitiveComponent>, FRTSWavePath> Paths;
                Manager->PushDebrisThroughWavefront(FollowUp, 0.0, FollowUp.GetWaveRadius(FRTSBlast::WaveDuration), Paths);
                ++Stage;
            }
            else if (Stage == 6 && RestingSlab.IsValid() && !RestingSlab->IsVisible())
            {
                Test->TestEqual(TEXT("A second strong blast breaks the previously resting slab"),
                    RestingSlab->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
                return true;
            }
            return false;
        }

    private:
        FAutomationTestBase* Test;
        const double StartTime = FPlatformTime::Seconds();
        int32 Stage = 0;
        TWeakObjectPtr<UStaticMeshComponent> BlastSlab;
        TWeakObjectPtr<UStaticMeshComponent> DropSlab;
        TWeakObjectPtr<UStaticMeshComponent> RestingSlab;
        FVector RestingRoofPoint = FVector::ZeroVector;
    };

    class FVerifyRoofReleaseUnderLoad final : public IAutomationLatentCommand
    {
    public:
        explicit FVerifyRoofReleaseUnderLoad(FAutomationTestBase* InTest) : Test(InTest) {}

        bool Update() override
        {
            if (FPlatformTime::Seconds() - StartTime > 8.0)
            {
                Test->AddError(TEXT("Roof release under load did not finish in time."));
                return true;
            }
            UWorld* World = AutomationCommon::GetAnyGameWorld();
            ARTSGameMode* GameMode = World ? World->GetAuthGameMode<ARTSGameMode>() : nullptr;
            ARTSDestructionManager* Manager = GameMode ? GameMode->GetDestructionManager() : nullptr;
            if (!Manager)
            {
                return false;
            }
            constexpr int32 RequestCount = ARTSDestructionManager::MaxSimulatedRoofSections + 12;
            if (InitialHeights.IsEmpty())
            {
                for (TActorIterator<ARTSMasonryBuilding> Building(World); Building && InitialHeights.Num() < RequestCount;
                    ++Building)
                {
                    TInlineComponentArray<UStaticMeshComponent*> Sections(*Building);
                    for (UStaticMeshComponent* Roof : Sections)
                    {
                        if (Roof->ComponentHasTag(TEXT("RTSRoofSection")))
                        {
                            const FVector Center = Roof->GetComponentLocation();
                            FHitResult Hit;
                            if (World->LineTraceSingleByChannel(Hit, Center + FVector(0, 0, 100),
                                Center - FVector(0, 0, 40), ECC_Visibility) && Hit.GetComponent() == Roof &&
                                Manager->QueueBlast(FRTSBlast{Hit.ImpactPoint, Hit.ImpactNormal}))
                            {
                                InitialHeights.Add(Roof, Center.Z);
                            }
                            if (InitialHeights.Num() == RequestCount)
                            {
                                break;
                            }
                        }
                    }
                }
                if (!Test->TestEqual(TEXT("The test can release more roofs than Chaos has slots"),
                    InitialHeights.Num(), RequestCount))
                {
                    return true;
                }
                QueuedAt = World->GetTimeSeconds();
                return false;
            }

            const int32 Simulated = Manager->GetSimulatedRoofSectionCount();
            const double Elapsed = World->GetTimeSeconds() - QueuedAt;
            for (const TPair<TWeakObjectPtr<UStaticMeshComponent>, double>& Tracked : InitialHeights)
            {
                const UStaticMeshComponent* Roof = Tracked.Key.Get();
                if (Simulated == ARTSDestructionManager::MaxSimulatedRoofSections && Roof &&
                    !Roof->IsSimulatingPhysics() && Roof->IsVisible() &&
                    Tracked.Value - Roof->GetComponentLocation().Z > 4.0)
                {
                    Test->TestTrue(TEXT("Unsupported roofs start falling while the Chaos pool is full"), Elapsed < 0.45);
                    Test->AddInfo(FString::Printf(TEXT("An overflow roof moved after %.3f game seconds."), Elapsed));
                    return true;
                }
            }
            if (Elapsed >= 0.45)
            {
                Test->AddError(TEXT("No roof fell outside Chaos during the first 0.45 game seconds."));
                return true;
            }
            return false;
        }

    private:
        FAutomationTestBase* Test;
        const double StartTime = FPlatformTime::Seconds();
        double QueuedAt = 0.0;
        TMap<TWeakObjectPtr<UStaticMeshComponent>, double> InitialHeights;
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSDestructionTest, "Project.RTS.City.Destruction",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRTSDestructionTest::RunTest(const FString& Parameters)
{
    if (!AutomationOpenMap(TEXT("/Game/Maps/RTS_City")))
    {
        return false;
    }

    ADD_LATENT_AUTOMATION_COMMAND(FVerifyMasonryDestruction(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSRoofFractureTest, "Project.RTS.City.RoofFracture",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRTSRoofFractureTest::RunTest(const FString& Parameters)
{
    if (!AutomationOpenMap(TEXT("/Game/Maps/RTS_City")))
    {
        return false;
    }

    ADD_LATENT_AUTOMATION_COMMAND(FVerifyRoofFracture(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSRoofReleaseUnderLoadTest, "Project.RTS.City.RoofReleaseUnderLoad",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRTSRoofReleaseUnderLoadTest::RunTest(const FString& Parameters)
{
    if (!AutomationOpenMap(TEXT("/Game/Maps/RTS_City")))
    {
        return false;
    }

    ADD_LATENT_AUTOMATION_COMMAND(FVerifyRoofReleaseUnderLoad(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSConcreteDamageTest, "Project.RTS.Foundation.ConcreteDamage",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRTSConcreteDamageTest::RunTest(const FString& Parameters)
{
    const FVector NearCorner(-40, -36, 50);
    const FVector FarCorner(45, 37, 50);
    const uint8 Chip = RTSConcreteFracture::GetDamagePattern(0, NearCorner, false);
    const uint8 Crack = RTSConcreteFracture::GetDamagePattern(0, NearCorner, true);
    const uint8 Other = RTSConcreteFracture::GetDamagePattern(0, FarCorner, false);
    TestTrue(TEXT("The damaged corner follows the hit location"), Chip != Other);
    TestEqual(TEXT("A second contact can deepen the original chip"),
        RTSConcreteFracture::GetDamagePattern(Chip, NearCorner, false), Crack);
    TestEqual(TEXT("A contact on the other side preserves the first chip"),
        RTSConcreteFracture::GetDamagePattern(Chip, FarCorner, false), static_cast<uint8>(Chip | Other));
    return true;
}

#endif
