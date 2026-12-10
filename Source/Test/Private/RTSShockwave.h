#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTSBlast.h"
#include "RTSWavePath.h"
#include "RTSShockwave.generated.h"

class ARTSDestructionManager;
class ARTSParkedVehicle;
class UInstancedStaticMeshComponent;

UCLASS()
class ARTSShockwave : public AActor
{
    GENERATED_BODY()

public:
    ARTSShockwave();
    void Launch(const FRTSBlast& InBlast, ARTSDestructionManager* InDestruction);
    virtual void Tick(float DeltaSeconds) override;

private:
    static constexpr int32 SectorCount = 64;

    struct FSector
    {
        FVector Direction;
        double Stop;
        double BlockedAt = -1.0;
        double Delay = 0.0;
        double DetourRadius = 0.0;
        FVector DetourDirection = FVector::ZeroVector;
    };

    struct FVehicleTarget
    {
        TWeakObjectPtr<ARTSParkedVehicle> Vehicle;
        double NextProbe = 0.0;
        bool bWasShielded = false;
        TOptional<double> BreachReady;
    };

    struct FFurnitureTarget
    {
        TWeakObjectPtr<UPrimitiveComponent> Component;
        double NextProbe = 0.0;
    };

    void UpdateFront(double Radius);

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> Front;

    FRTSBlast Blast;
    TWeakObjectPtr<ARTSDestructionManager> Destruction;
    TArray<FVehicleTarget> Vehicles;
    TArray<FFurnitureTarget> Furniture;
    TMap<TWeakObjectPtr<UPrimitiveComponent>, FRTSWavePath> DebrisPaths;
    TArray<FSector> Sectors;
    TArray<FTransform> SectorTransforms;
    double Elapsed = 0.0;
};
