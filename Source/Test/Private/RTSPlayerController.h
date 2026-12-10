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
    // The order goes to the selected soldiers. An enemy under the ray makes it an attack order.
    bool OrderMoveAlongRay(const FVector& RayOrigin, const FVector& RayDirection);
    ARTSGrenade* ThrowGrenadeAlongRay(const FVector& RayOrigin, const FVector& RayDirection);

    // A click selects one soldier of the player's team, a drag selects everyone inside the box.
    ARTSSoldier* SelectAlongRay(const FVector& RayOrigin, const FVector& RayDirection, bool bAdditive = false);
    int32 SelectInScreenBox(const FVector2D& CornerA, const FVector2D& CornerB, bool bAdditive = false);
    void ClearSelection();
    void GetSelectedSoldiers(TArray<ARTSSoldier*>& Soldiers) const;
    // The box being dragged right now, for the HUD.
    bool GetSelectionBox(FVector2D& CornerA, FVector2D& CornerB) const;

protected:
    virtual void BeginPlay() override;
    virtual void SetupInputComponent() override;
    virtual void PlayerTick(float DeltaSeconds) override;

private:
    void ZoomIn();
    void ZoomOut();
    void OrderMove();
    void ThrowGrenade();
    void BeginSelection();
    void EndSelection();
    void Select(ARTSSoldier& Soldier);
    bool GetCursorRay(FVector& RayOrigin, FVector& RayDirection) const;
    ARTSSoldier* FindSoldierAlongRay(const FVector& RayOrigin, const FVector& RayDirection, bool bEnemy) const;
    void GetCommandedSoldiers(TArray<ARTSSoldier*>& Soldiers) const;
    ARTSSoldier* GetCommandedSoldier() const;
    void UpdateInteriorView(const ARTSSoldier* Soldier);
    bool TraceCommandRay(const FVector& RayOrigin, const FVector& RayDirection,
        const ARTSSoldier* Soldier, FHitResult& Hit, bool bMoveOrder) const;
    TWeakObjectPtr<ARTSMasonryBuilding> InteriorView;
    TArray<TWeakObjectPtr<ARTSSoldier>> Selection;
    FVector2D DragStart = FVector2D::ZeroVector;
    FVector2D DragEnd = FVector2D::ZeroVector;
    bool bDragging = false;
};
