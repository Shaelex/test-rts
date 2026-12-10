#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTSParkedVehicle.generated.h"

class UBoxComponent;
class UMaterialInterface;
class UStaticMeshComponent;
struct FRTSBlast;

UCLASS()
class ARTSParkedVehicle : public AActor
{
    GENERATED_BODY()

public:
    static constexpr float MaxHealth = 100.0f;

    ARTSParkedVehicle();

    void ApplyBlast(const FRTSBlast& Blast, float Exposure);
    void GetWaveSamples(const FVector& Origin, TArray<FVector, TInlineAllocator<3>>& Samples) const;
    double GetBlastDistance(const FVector& Origin) const;
    float GetHealth() const { return Health; }
    // Lets a map start with a vehicle that is already damaged (0 = wreck, 1 = intact).
    void SetCondition(float HealthFraction);

private:
    void RefreshLook();

    UPROPERTY()
    TObjectPtr<UBoxComponent> Collision;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> HealthBackground;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> Body;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> Cab;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> HealthFill;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> DamagedPaint;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> WreckPaint;

    float Health = MaxHealth;
};
