#include "RTSSquadAI.h"

#include "Engine/World.h"
#include "NavigationSystem.h"
#include "RTSGameMode.h"

namespace
{
    constexpr double SpotReach = 80.0;
    constexpr double SpotSeparation = 85.0;
    constexpr double NearCoverRange = 900.0;
    constexpr double BoundRange = 1800.0;
    constexpr double MinBoundGain = 250.0;
    constexpr double MinThreatDistance = 450.0;
    constexpr float UnderFireMemory = 3.0f;
}

ARTSSquadAI::ARTSSquadAI()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickInterval = 0.25f;
}

void ARTSSquadAI::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const ARTSGameMode* GameMode = GetWorld()->GetAuthGameMode<ARTSGameMode>();
    if (!GameMode || Team == ERTSTeam::None)
    {
        return;
    }
    if (!bCoversCollected)
    {
        RTSSquad::CollectCovers(*GetWorld(), Covers);
        bCoversCollected = true;
    }

    for (ARTSSoldier* Soldier : GameMode->GetSoldiers())
    {
        if (Soldier && Soldier->GetTeam() == Team &&
            !Members.ContainsByPredicate([Soldier](const FMember& Member) { return Member.Soldier == Soldier; }))
        {
            Members.Add({ Soldier });
        }
    }

    for (FMember& Member : Members)
    {
        ARTSSoldier* Soldier = Member.Soldier.Get();
        if (!Soldier || !Soldier->IsAlive())
        {
            Member.bHasSpot = false;
            continue;
        }

        const ARTSSoldier* Threat = nullptr;
        double Nearest = TNumericLimits<double>::Max();
        for (const ARTSSoldier* Other : GameMode->GetSoldiers())
        {
            if (Other && Other->IsAlive() && Soldier->IsEnemyOf(*Other))
            {
                const double Distance = FVector::DistSquared2D(Soldier->GetActorLocation(), Other->GetActorLocation());
                if (Distance < Nearest)
                {
                    Nearest = Distance;
                    Threat = Other;
                }
            }
        }
        if (Threat)
        {
            Lead(Member, *Soldier, Threat->GetFeetLocation());
        }
    }
}

void ARTSSquadAI::Lead(FMember& Member, ARTSSoldier& Soldier, const FVector& Threat)
{
    const double Now = GetWorld()->GetTimeSeconds();
    const bool bContact = Soldier.GetTarget() != nullptr || Soldier.GetTimeSinceHit() < UnderFireMemory;

    if (Soldier.IsMoving())
    {
        if (!Member.bHasSpot && bContact)
        {
            // Contact on the march: get behind the nearest cover, or stand and fight.
            if (!TakeCover(Member, Soldier, Threat, false))
            {
                Soldier.StopMoving();
            }
        }
        else if (Member.bHasSpot && !RTSSquad::IsShielded(Member.Spot, Threat))
        {
            Member.bHasSpot = false;
            Soldier.StopMoving();
        }
        return;
    }

    if (Member.bHasSpot)
    {
        const bool bArrived = FVector::DistSquared2D(Soldier.GetFeetLocation(), Member.Spot.Location) <= FMath::Square(SpotReach);
        const bool bShielded = bArrived && RTSSquad::IsShielded(Member.Spot, Threat);
        if (bShielded && !Member.bHolding)
        {
            Member.bHolding = true;
            // Hold and shoot during a fight; on a quiet street only pause before the next bound.
            Member.HoldUntil = Now + (bContact ? FMath::FRandRange(3.0, 6.0) : FMath::FRandRange(0.5, 1.5));
        }
        // A soldier on his last health point does not leave cover during a fight.
        if (bShielded && (Now < Member.HoldUntil || (bContact && Soldier.GetHealth() <= 1)))
        {
            return;
        }
        if (bShielded && bContact)
        {
            // Bound to cover that is closer to the enemy. Without one, hold and keep shooting.
            const FMember Held = Member;
            Member.bHasSpot = false;
            if (!TakeCover(Member, Soldier, Threat, true))
            {
                Member = Held;
                Member.HoldUntil = Now + FMath::FRandRange(2.0, 4.0);
            }
            return;
        }
        Member.bHasSpot = false;
    }

    if (bContact)
    {
        // In the open under fire: the nearest cover first, then one further forward, else fight here.
        if (!TakeCover(Member, Soldier, Threat, false))
        {
            TakeCover(Member, Soldier, Threat, true);
        }
    }
    else if (!TakeCover(Member, Soldier, Threat, true))
    {
        Soldier.MoveToGroundPoint(Threat);
    }
}

bool ARTSSquadAI::TakeCover(FMember& Member, ARTSSoldier& Soldier, const FVector& Threat, bool bAdvance)
{
    const ARTSGameMode* GameMode = GetWorld()->GetAuthGameMode<ARTSGameMode>();
    UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
    if (!GameMode || !Navigation)
    {
        return false;
    }

    TArray<RTSSquad::FCoverSpot> Spots;
    RTSSquad::FindCoverSpots(Covers, Threat, Spots);
    const FVector Feet = Soldier.GetFeetLocation();
    const double OwnDistance = FVector::Dist2D(Feet, Threat);
    double BestDistance = bAdvance ? BoundRange : NearCoverRange;
    TOptional<RTSSquad::FCoverSpot> Best;
    for (RTSSquad::FCoverSpot& Spot : Spots)
    {
        const double ThreatDistance = FVector::Dist2D(Spot.Location, Threat);
        const double Walk = FVector::Dist2D(Spot.Location, Feet);
        if (ThreatDistance < MinThreatDistance || Walk >= BestDistance ||
            (bAdvance && ThreatDistance > OwnDistance - MinBoundGain))
        {
            continue;
        }

        const bool bClaimed = Members.ContainsByPredicate([&](const FMember& Other)
        {
            return &Other != &Member && Other.bHasSpot && Other.Soldier.IsValid() && Other.Soldier->IsAlive() &&
                FVector::DistSquared2D(Other.Spot.Location, Spot.Location) < FMath::Square(SpotSeparation);
        });
        const bool bOccupied = GameMode->GetSoldiers().ContainsByPredicate([&](const ARTSSoldier* Other)
        {
            return Other && Other != &Soldier && Other->IsAlive() &&
                FVector::DistSquared2D(Other->GetFeetLocation(), Spot.Location) < FMath::Square(SpotSeparation);
        });
        FNavLocation Ground;
        if (bClaimed || bOccupied || !Navigation->ProjectPointToNavigation(Spot.Location, Ground, FVector(45, 45, 150)))
        {
            continue;
        }

        Spot.Location = Ground.Location;
        Best = Spot;
        BestDistance = Walk;
    }

    if (!Best || !Soldier.MoveToGroundPoint(Best->Location))
    {
        return false;
    }
    Member.Spot = *Best;
    Member.bHasSpot = true;
    Member.bHolding = false;
    return true;
}
