#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTSSoldier.h"
#include "RTSSquad.h"
#include "RTSSquadAI.generated.h"

// Leads the riflemen of one team against the other: they march towards the nearest enemy,
// get behind cover on contact and then bound forward from cover to cover.
UCLASS()
class ARTSSquadAI : public AActor
{
    GENERATED_BODY()

public:
    ARTSSquadAI();

    void SetTeam(ERTSTeam NewTeam) { Team = NewTeam; }
    virtual void Tick(float DeltaSeconds) override;

private:
    struct FMember
    {
        TWeakObjectPtr<ARTSSoldier> Soldier;
        RTSSquad::FCoverSpot Spot;
        double HoldUntil = 0.0;
        bool bHasSpot = false;
        bool bHolding = false;
    };

    void Lead(FMember& Member, ARTSSoldier& Soldier, const FVector& Threat);
    bool TakeCover(FMember& Member, ARTSSoldier& Soldier, const FVector& Threat, bool bAdvance);

    TArray<FMember> Members;
    TArray<TWeakObjectPtr<AActor>> Covers;
    ERTSTeam Team = ERTSTeam::None;
    bool bCoversCollected = false;
};
