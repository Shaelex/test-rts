#pragma once

#include "CoreMinimal.h"

class AActor;
class ARTSSoldier;
class UWorld;

// Squad rules shared by the player's orders and the enemy AI.
namespace RTSSquad
{
    struct FCoverSpot
    {
        FVector Location = FVector::ZeroVector;
        // Points from the cover towards the soldier who shelters behind it.
        FVector Side = FVector::ZeroVector;
    };

    // Cover is every actor tagged RTSCover: sandbag walls placed on the map and all vehicles.
    void CollectCovers(UWorld& World, TArray<TWeakObjectPtr<AActor>>& Covers);

    // Standing places next to cover that put it between the soldier and the threat.
    void FindCoverSpots(TConstArrayView<TWeakObjectPtr<AActor>> Covers, const FVector& Threat, TArray<FCoverSpot>& Spots);
    bool IsShielded(const FCoverSpot& Spot, const FVector& Threat);

    // Sends the soldiers to a line across their direction of travel, centred on the point.
    bool OrderMove(TConstArrayView<ARTSSoldier*> Soldiers, const FVector& GroundPoint);
}
