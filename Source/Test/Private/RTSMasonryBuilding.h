#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTSBlast.h"
#include "RTSMasonryBuilding.generated.h"

class AStaticMeshActor;
class ANavLinkProxy;
class UBoxComponent;
class UInstancedStaticMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;

UCLASS()
class ARTSMasonryBuilding : public AActor
{
    GENERATED_BODY()

public:
    ARTSMasonryBuilding();

    void BuildFromShell(AStaticMeshActor& Shell, UStaticMesh* FootingShape, UStaticMesh* RoofShape);
    int32 GetWallPanelIndex(const UPrimitiveComponent* Component) const;
    int32 GetRemainingBrickCount(int32 PanelIndex) const { return Panels[PanelIndex].RemainingBricks; }
    TOptional<FVector> GetWallContact(int32 PanelIndex, const FVector& Origin) const;
    FBox GetFacadeBounds(const UPrimitiveComponent* Component) const;
    bool IsHeldStructuralSection(const UPrimitiveComponent* Component) const;
    bool DamageWallPanel(int32 PanelIndex, const FRTSBlast& Blast, TArray<FTransform>& BrokenBricks);
    bool DamageStructuralSection(const UPrimitiveComponent* Component, const FRTSBlast& Blast);
    void RefreshBrickRendering();
    bool HasPendingCollapse() const
    {
        return !UnsupportedPanels.IsEmpty() || !PendingRoofSections.IsEmpty() || !PendingInteriorSections.IsEmpty();
    }
    bool BreakUnsupportedPanel(TArray<FTransform>& BrokenBricks, FRTSBlast& Cause);
    UStaticMeshComponent* ReleaseNextStructuralSection(FVector& InitialVelocity);
    int32 GetInteriorFloor(const FVector& Feet) const;
    int32 GetCutawayFloor() const { return CutawayFloor; }
    void SetCutawayFloor(int32 Floor);
    bool IsCutawayHit(const FHitResult& Hit, bool bMoveOrder) const;
    TConstArrayView<TWeakObjectPtr<UPrimitiveComponent>> GetBurnableInteriors() const { return BurnableInteriors; }
    bool CanFireReach(const UPrimitiveComponent& Source, const UPrimitiveComponent& Target) const;
    void CollapseBurnedInterior(UPrimitiveComponent& Piece);

private:
    struct FWallPanel
    {
        TArray<TWeakObjectPtr<UPrimitiveComponent>, TInlineAllocator<4>> Colliders;
        FVector Center = FVector::ZeroVector;
        int32 FirstBrick = 0;
        int32 BrickCount = 0;
        int32 WallIndex = 0;
        int32 Column = 0;
        int32 Row = 0;
        int32 WallRows = 0;
        int32 RemainingBricks = 0;
        bool bSupportLost = false;
        bool bQueuedToFall = false;
        bool bHasOpening = false;
        TArray<TWeakObjectPtr<AActor>> FacadeDetails;
    };

    struct FWallSupport
    {
        TBitArray<> SupportedColumns;
        int32 GroundPanelsRemaining = 0;
        int32 FirstPanelIndex = 0;
        FVector Outward = FVector::ZeroVector;
        bool bCollapsed = false;
        FBox LocalBounds = FBox(ForceInit);
    };

    struct FRoofSection
    {
        TWeakObjectPtr<UStaticMeshComponent> Mesh;
        FVector InitialVelocity = FVector::ZeroVector;
        bool bHeld = true;
    };

    struct FUnsupportedPanel
    {
        int32 Index;
        FRTSBlast Cause;
    };

    struct FInteriorDeckSection
    {
        TWeakObjectPtr<UStaticMeshComponent> Mesh;
        FBox2D Footprint;
        bool bHeld = true;
    };

    struct FFallingInteriorSection
    {
        TWeakObjectPtr<UStaticMeshComponent> Mesh;
        FVector InitialVelocity;
    };

    void BuildWall(const FVector& Center, float Length, float Height, float Yaw, TConstArrayView<FBox> Openings);
    void BuildRoof(UStaticMeshComponent& Source, const AStaticMeshActor& Shell, UStaticMesh* RoofShape);
    void BuildInterior(const AStaticMeshActor& Shell, const FVector& Size);
    UStaticMeshComponent* AddInteriorBox(const FVector& Center, const FVector& Size, UMaterialInterface* Material,
        bool bWalkable = false, USceneComponent* Parent = nullptr, bool bMovable = false);
    bool IsHeldRoofSection(const UPrimitiveComponent* Component) const;
    void UpdateInteriorSupport(const FRTSBlast& Cause);
    void DropStaircase(const FRTSBlast& Cause, bool bIgnite = true);
    void DropDeckSection(FInteriorDeckSection& Section, const FRTSBlast& Cause);
    void QueueInteriorSection(UStaticMeshComponent& Mesh, const FRTSBlast& Cause);
    void SetRoofCutaway(UStaticMeshComponent& Roof, bool bCutaway);
    UBoxComponent* AddCollisionBox(const FTransform& Transform, const FVector& Extent, bool bAffectsNavigation);
    void CheckWallSupport(const FWallPanel& Panel, const FRTSBlast& Cause);
    void QueueUnsupportedPanel(int32 PanelIndex, const FRTSBlast& Cause);
    bool BreakPanel(int32 PanelIndex, const FRTSBlast& Cause, TArray<FTransform>& BrokenBricks);
    bool RemoveBricks(int32 PanelIndex, TConstArrayView<int32> Indices, const FRTSBlast& Cause,
        TArray<FTransform>& BrokenBricks);
    void RevealWallFootings(const FWallPanel& Panel, TConstArrayView<int32> RemovedIndices);
    void RefreshPanelCollision(int32 PanelIndex);
    bool HasBrokenCourse(const FWallPanel& Panel) const;
    void UpdateRoofSupport(const FRTSBlast& Cause);
    bool HasLocalRoofSupport(int32 Column, int32 Row) const;
    void QueueRoofSection(int32 Index, const FRTSBlast& Cause, bool bDirectHit = false);

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> Bricks;
    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> WallFootings;
    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> EmbeddedMasonry;
    UPROPERTY()
    TObjectPtr<UMaterialInterface> FacadeMaterial;
    UPROPERTY()
    TObjectPtr<UMaterialInterface> RoofMaterial;
    UPROPERTY()
    TObjectPtr<UMaterialInterface> RoofEdgeMaterial;
    UPROPERTY()
    TObjectPtr<UMaterialInterface> FloorMaterial;
    UPROPERTY()
    TObjectPtr<UMaterialInterface> CutawayMaterial;

    TArray<FTransform> BrickTransforms;
    TArray<uint8> BrickCourses;
    TBitArray<> RemovedBricks;
    TArray<FWallPanel> Panels;
    TMap<const UPrimitiveComponent*, int32> PanelIndices;
    TArray<FWallSupport> WallSupports;
    TArray<FUnsupportedPanel> UnsupportedPanels;
    TArray<FRoofSection> RoofSections;
    TMap<const UPrimitiveComponent*, int32> RoofIndices;
    TArray<int32> PendingRoofSections;
    int32 RoofColumns = 0;
    int32 RoofRows = 0;
    FBox InteriorBounds = FBox(ForceInit);
    double UpperFloorHeight = 0.0;
    int32 CutawayFloor = INDEX_NONE;
    TArray<FInteriorDeckSection> UpperFloor;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> StairPieces;
    TArray<FFallingInteriorSection> PendingInteriorSections;
    TWeakObjectPtr<UBoxComponent> StairRamp;
    TWeakObjectPtr<ANavLinkProxy> StairLink;
    FVector2D StairLanding = FVector2D::ZeroVector;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> UpperFurniture;
    TArray<TWeakObjectPtr<UPrimitiveComponent>> BurnableInteriors;
    TArray<FVector> EntranceMarkers;
};
