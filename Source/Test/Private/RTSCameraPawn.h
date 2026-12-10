#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "RTSCameraPawn.generated.h"

class UCameraComponent;

UCLASS()
class ARTSCameraPawn : public APawn
{
    GENERATED_BODY()

public:
    ARTSCameraPawn();

    void Pan(const FVector2D& Direction, float DeltaSeconds);
    void Orbit(float Direction, float DeltaSeconds);
    void Zoom(float Steps);

protected:
    virtual void BeginPlay() override;

private:
    UPROPERTY(VisibleAnywhere, Category = "RTS Camera")
    TObjectPtr<UCameraComponent> Camera;

    FBox2D PanBounds;
    float ZoomLimit;
};
