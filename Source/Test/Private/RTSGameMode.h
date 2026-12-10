#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "RTSSoldier.h"
#include "RTSGameMode.generated.h"

class ARTSDestructionManager;
class ARTSDestructionEffects;
class ARTSMasonryBuilding;
struct FRTSBlast;

UCLASS()
class ARTSGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ARTSGameMode();

    virtual void StartPlay() override;
    void HandleGrenadeImpact(const FRTSBlast& Blast);
    float GetGrenadeStrength() const { return GrenadeStrength; }
    // The lone soldier of the older maps. Squad maps use GetSoldiers().
    ARTSSoldier* GetSoldier() const { return Soldier; }
    const TArray<TObjectPtr<ARTSSoldier>>& GetSoldiers() const { return Soldiers; }
    ERTSTeam GetPlayerTeam() const { return ERTSTeam::Poland; }
    int32 CountAlive(ERTSTeam Team) const;
    ARTSDestructionManager* GetDestructionManager() const { return DestructionManager; }
    ARTSDestructionEffects* GetDestructionEffects() const { return DestructionEffects; }
    ARTSMasonryBuilding* FindInterior(const FVector& Feet) const;

private:
    ARTSSoldier* SpawnSoldier(const AActor& Start, ERTSTeam Team);

    UPROPERTY()
    TObjectPtr<ARTSSoldier> Soldier;

    UPROPERTY()
    TArray<TObjectPtr<ARTSSoldier>> Soldiers;

    UPROPERTY()
    TObjectPtr<ARTSDestructionManager> DestructionManager;

    UPROPERTY()
    TObjectPtr<ARTSDestructionEffects> DestructionEffects;

    float GrenadeStrength = 1.0f;
    TArray<TWeakObjectPtr<ARTSMasonryBuilding>> Buildings;
};
