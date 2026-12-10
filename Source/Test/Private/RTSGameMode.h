#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "RTSGameMode.generated.h"

class ARTSSoldier;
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
    ARTSSoldier* GetSoldier() const { return Soldier; }
    ARTSDestructionManager* GetDestructionManager() const { return DestructionManager; }
    ARTSDestructionEffects* GetDestructionEffects() const { return DestructionEffects; }
    ARTSMasonryBuilding* FindInterior(const FVector& Feet) const;

private:
    UPROPERTY()
    TObjectPtr<ARTSSoldier> Soldier;

    UPROPERTY()
    TObjectPtr<ARTSDestructionManager> DestructionManager;

    UPROPERTY()
    TObjectPtr<ARTSDestructionEffects> DestructionEffects;

    float GrenadeStrength = 1.0f;
    TArray<TWeakObjectPtr<ARTSMasonryBuilding>> Buildings;
};
