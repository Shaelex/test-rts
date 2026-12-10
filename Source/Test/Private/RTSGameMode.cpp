#include "RTSGameMode.h"

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/TargetPoint.h"
#include "EngineUtils.h"
#include "RTSBlast.h"
#include "RTSCameraPawn.h"
#include "RTSConcreteFracture.h"
#include "RTSDestructionEffects.h"
#include "RTSDestructionManager.h"
#include "RTSHUD.h"
#include "RTSMasonryBuilding.h"
#include "RTSParkedVehicle.h"
#include "RTSPlayerController.h"
#include "RTSShockwave.h"
#include "RTSSoldier.h"
#include "RTSSquadAI.h"

ARTSGameMode::ARTSGameMode()
{
    DefaultPawnClass = ARTSCameraPawn::StaticClass();
    PlayerControllerClass = ARTSPlayerController::StaticClass();
    HUDClass = ARTSHUD::StaticClass();
}

void ARTSGameMode::StartPlay()
{
    UStaticMesh* FootingShape = nullptr;
    UStaticMesh* RoofShape = nullptr;
    for (TActorIterator<AStaticMeshActor> Shell(GetWorld()); Shell; ++Shell)
    {
        if (!Shell->ActorHasTag(TEXT("RTSMasonryShell")))
        {
            continue;
        }

        const FBox Bounds = Shell->GetStaticMeshComponent()->Bounds.GetBox();
        const FVector Origin(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Min.Z);
        ARTSMasonryBuilding* Building = GetWorld()->SpawnActor<ARTSMasonryBuilding>(Origin, FRotator::ZeroRotator);
        if (Building)
        {
            if (!FootingShape)
            {
                FootingShape = RTSConcreteFracture::BuildMesh(*this, 0x59);
                RoofShape = RTSConcreteFracture::BuildMesh(*this, 0, true);
            }
            Building->BuildFromShell(**Shell, FootingShape, RoofShape);
            Buildings.Add(Building);
            if (!DestructionManager)
            {
                DestructionManager = GetWorld()->SpawnActor<ARTSDestructionManager>();
            }
        }
    }

    bool bHostileSquad = false;
    for (TActorIterator<ATargetPoint> Start(GetWorld()); Start; ++Start)
    {
        if (!Soldier && Start->ActorHasTag(TEXT("RTSSoldierStart")))
        {
            GrenadeStrength = Start->ActorHasTag(TEXT("RTSGrenadeStress")) ? 10.0f : 1.0f;
            Soldier = SpawnSoldier(**Start, ERTSTeam::None);
        }
        else if (Start->ActorHasTag(TEXT("RTSSquadPL")))
        {
            SpawnSoldier(**Start, ERTSTeam::Poland);
        }
        else if (Start->ActorHasTag(TEXT("RTSSquadRU")))
        {
            bHostileSquad |= SpawnSoldier(**Start, ERTSTeam::Russia) != nullptr;
        }
        else if (Start->ActorHasTag(TEXT("RTSVehicleStart")))
        {
            ARTSParkedVehicle* Vehicle = GetWorld()->SpawnActor<ARTSParkedVehicle>(
                Start->GetActorLocation(), Start->GetActorRotation());
            if (Vehicle && Start->ActorHasTag(TEXT("RTSVehicleWreck")))
            {
                Vehicle->SetCondition(0.0f);
            }
            else if (Vehicle && Start->ActorHasTag(TEXT("RTSVehicleDamaged")))
            {
                Vehicle->SetCondition(0.45f);
            }
        }
    }
    if (bHostileSquad)
    {
        if (ARTSSquadAI* Commander = GetWorld()->SpawnActor<ARTSSquadAI>())
        {
            Commander->SetTeam(ERTSTeam::Russia);
        }
    }
    if (Soldiers.Num() > 0 && GetNetMode() != NM_DedicatedServer)
    {
        DestructionEffects = GetWorld()->SpawnActor<ARTSDestructionEffects>();
    }
    Super::StartPlay();
}

ARTSSoldier* ARTSGameMode::SpawnSoldier(const AActor& Start, ERTSTeam Team)
{
    const float HalfHeight = GetDefault<ARTSSoldier>()->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
    const FVector Location = Start.GetActorLocation() + FVector(0, 0, HalfHeight + 2.0f);
    ARTSSoldier* Spawned = GetWorld()->SpawnActor<ARTSSoldier>(Location, Start.GetActorRotation());
    if (Spawned)
    {
        Spawned->SetTeam(Team);
        Soldiers.Add(Spawned);
    }
    return Spawned;
}

int32 ARTSGameMode::CountAlive(ERTSTeam Team) const
{
    int32 Count = 0;
    for (const ARTSSoldier* Member : Soldiers)
    {
        Count += Member && Member->GetTeam() == Team && Member->IsAlive();
    }
    return Count;
}

ARTSMasonryBuilding* ARTSGameMode::FindInterior(const FVector& Feet) const
{
    for (const TWeakObjectPtr<ARTSMasonryBuilding>& Entry : Buildings)
    {
        if (ARTSMasonryBuilding* Building = Entry.Get(); Building && Building->GetInteriorFloor(Feet) != INDEX_NONE)
        {
            return Building;
        }
    }
    return nullptr;
}

void ARTSGameMode::HandleGrenadeImpact(const FRTSBlast& Blast)
{
    if (DestructionEffects)
    {
        DestructionEffects->PlayExplosion(Blast);
    }
    if (DestructionManager)
    {
        DestructionManager->QueueBlast(Blast, true);
    }
    if (ARTSShockwave* Wave = GetWorld()->SpawnActor<ARTSShockwave>())
    {
        Wave->Launch(Blast, DestructionManager);
    }
}
