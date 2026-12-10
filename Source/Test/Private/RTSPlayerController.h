#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "RTSPlayerController.generated.h"

class ARTSGrenade;
class ARTSSoldier;
class ARTSMasonryBuilding;

UCLASS()
class ARTSPlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    bool OrderMoveAlongRay(const FVector& RayOrigin, const FVector& RayDirection);
    ARTSGrenade* ThrowGrenadeAlongRay(const FVector& RayOrigin, const FVector& RayDirection);

protected:
    virtual void BeginPlay() override;
    virtual void SetupInputComponent() override;
    virtual void PlayerTick(float DeltaSeconds) override;

private:
    void ZoomIn();
    void ZoomOut();
    void OrderMove();
    void ThrowGrenade();
    bool GetCursorRay(FVector& RayOrigin, FVector& RayDirection) const;
    ARTSSoldier* GetCommandedSoldier() const;
    void UpdateInteriorView(const ARTSSoldier* Soldier);
    bool TraceCommandRay(const FVector& RayOrigin, const FVector& RayDirection,
        const ARTSSoldier* Soldier, FHitResult& Hit, bool bMoveOrder) const;
    TWeakObjectPtr<ARTSMasonryBuilding> InteriorView;
};
