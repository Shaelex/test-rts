#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTSSoldier.h"
#include "RTSBullet.generated.h"

class UStaticMeshComponent;

// A rifle round. It flies straight, stops on the first obstacle and takes one health point
// from the first enemy soldier it reaches.
UCLASS()
class ARTSBullet : public AActor
{
    GENERATED_BODY()

public:
    static constexpr float Speed = 9000.0f;
    static constexpr float MaxRange = 4200.0f;

    ARTSBullet();

    void Launch(const FVector& Direction, ERTSTeam ShooterTeam);
    virtual void Tick(float DeltaSeconds) override;

private:
    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> Tracer;

    FVector FlightDirection = FVector::ForwardVector;
    ERTSTeam Team = ERTSTeam::None;
    float Travelled = 0.0f;
};
