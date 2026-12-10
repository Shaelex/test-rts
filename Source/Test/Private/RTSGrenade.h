#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTSGrenade.generated.h"

class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;

UCLASS()
class ARTSGrenade : public AActor
{
    GENERATED_BODY()

public:
    ARTSGrenade();

    void Launch(const FVector& TargetPoint);
    virtual void Tick(float DeltaSeconds) override;
    bool HasDetonated() const { return bDetonated; }

private:
    void Detonate(const FVector& ImpactPoint, const FVector& SurfaceNormal);
    void UpdateExplosion(float DeltaSeconds);

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> Glow;

    UPROPERTY()
    TObjectPtr<UPointLightComponent> Flash;

    UPROPERTY()
    TObjectPtr<UMaterialInstanceDynamic> GlowMaterial;

    FVector LaunchPoint = FVector::ZeroVector;
    FVector Target = FVector::ZeroVector;
    float FlightDuration = 0.0f;
    float Elapsed = 0.0f;
    float ExplosionScale = 1.0f;
    bool bDetonated = false;
};
