#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTSBlast.h"
#include "RTSWavePath.h"
#include "RTSDestructionManager.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class ARTSMasonryBuilding;
class UPrimitiveComponent;

UCLASS()
class ARTSDestructionManager : public AActor
{
    GENERATED_BODY()

public:
    static constexpr int32 MaxActiveDebris = 256;
    static constexpr int32 MaxQueuedBlasts = 64;
    static constexpr int32 MaxBlastsPerTick = 4;
    static constexpr int32 MaxNewDebrisPerTick = 24;
    static constexpr int32 MaxWallPanelsPerTick = 12;
    static constexpr int32 MaxSimulatedRoofSections = 12;
    static constexpr int32 MaxActiveRoofFragments = 24;

    ARTSDestructionManager();

    bool QueueBlast(const FRTSBlast& Blast, bool bTraveling = false);
    bool QueueBlast(const FVector& ImpactPoint) { return QueueBlast(FRTSBlast{ ImpactPoint }); }
    void QueueStructuralCollapse(ARTSMasonryBuilding& Building);
    void PushDebrisThroughWavefront(const FRTSBlast& Blast, double PreviousRadius, double Radius,
        TMap<TWeakObjectPtr<UPrimitiveComponent>, FRTSWavePath>& Paths);
    int32 GetActiveDebrisCount() const { return ActiveDebris.Num(); }
    int32 GetPendingBlastCount() const { return PendingBlasts.Num(); }
    int32 GetBrokenPanelCount() const { return BrokenPanelCount; }
    int32 GetRestingDebrisCount() const;
    int32 GetReleasedRoofSectionCount() const { return ReleasedRoofSectionCount; }
    int32 GetSimulatedRoofSectionCount() const { return FallingRoofSections.Num() - ActiveRoofFragments; }
    int32 GetActiveRoofFragmentCount() const { return ActiveRoofFragments; }
    int32 GetFracturedRoofCount() const { return FracturedRoofCount; }
    int32 GetFallingRoofSectionCount() const { return FallingRoofSections.Num() + RoofDescents.Num(); }

protected:
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

private:
    struct FTargetProgress
    {
        double NextProbe = 0.0;
        bool bWasShielded = false;
        bool bProcessed = false;
    };

    struct FWallTarget
    {
        TWeakObjectPtr<ARTSMasonryBuilding> Building;
        int32 Index;
        double Distance;
        FTargetProgress Progress;
    };

    struct FRoofTarget
    {
        TWeakObjectPtr<UPrimitiveComponent> Component;
        double Distance;
        FTargetProgress Progress;
    };

    struct FPendingBlast
    {
        FRTSBlast Blast;
        TArray<FWallTarget> Walls;
        TArray<FRoofTarget> Roofs;
        int32 WallsHit = 0;
        bool bPrepared = false;
        TOptional<double> WaveStartTime;
    };

    struct FActiveBrick
    {
        int32 PoolIndex;
        uint32 BlastEventId;
        float Age = 0.0f;
        float QuietTime = 0.0f;
    };

    struct FFallingRoofSection
    {
        TWeakObjectPtr<UStaticMeshComponent> Mesh;
        float QuietTime = 0.0f;
        double DownwardSpeed = 0.0;
        TOptional<FVector> HardContact;
        bool bFragment = false;
    };

    struct FRoofFracture
    {
        FVector LocalImpact;
        int32 PieceCount;
        FVector UpwardNormal = FVector::ZeroVector;
    };

    struct FRoofDescent
    {
        TWeakObjectPtr<UStaticMeshComponent> Mesh;
        FVector Velocity;
        FVector AngularVelocity;
        FHitResult Contact;
        FVector LocalSupportPoint = FVector::ZeroVector;
    };

    struct FRestingRoofSection
    {
        TWeakObjectPtr<UStaticMeshComponent> Mesh;
        TWeakObjectPtr<UPrimitiveComponent> Support;
    };

    struct FVisualBrick
    {
        FTransform Transform;
        FVector Velocity;
        FVector SpinAxis;
        float Age = 0.0f;
        bool bLanded = false;
        bool bConcrete = false;
    };

    struct FFrameBudget
    {
        int32 Panels = MaxWallPanelsPerTick;
        int32 NewDebris = MaxNewDebrisPerTick;
        int32 NewVisualBricks = 48;
        int32 RoofHits = 4;
        int32 WaveProbes = 48;
        TArray<ARTSMasonryBuilding*, TInlineAllocator<MaxWallPanelsPerTick>> DirtyBuildings;
    };

    void PrepareBlastTargets(FPendingBlast& Pending);
    bool ProcessBlast(FPendingBlast& Pending, FFrameBudget& Budget);
    void ProcessCollapse(FFrameBudget& Budget);
    void ReleasePendingRoofs();
    void UpdateRoofDescents(float DeltaSeconds);
    void StartFallingRoofSection(UStaticMeshComponent& Section, const FVector& InitialVelocity);
    void UpdateFallingRoofSections(float DeltaSeconds);
    void ProcessRoofFractures();
    void SplitRoof(UStaticMeshComponent& Roof, const FRoofFracture& Fracture);
    void CheckRestingRoofSupports();
    void ChipRoof(UStaticMeshComponent& Roof, const FVector& Position, const FVector& Velocity, bool bDeep);
    void MakeRoofResting(UStaticMeshComponent& Roof, UPrimitiveComponent* Support);
    FHitResult FindRoofSupport(const UStaticMeshComponent& Roof) const;
    void EmitImpactDust(const FVector& Position, bool bLarge);
    void EmitRigidImpactDust(UPrimitiveComponent& Piece, const FVector& Position);
    void RecordRoofFracture(UStaticMeshComponent& Roof, const FHitResult& Hit, double ImpactSpeed);

    UFUNCTION()
    void OnDebrisHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
        FVector NormalImpulse, const FHitResult& Hit);
    UFUNCTION()
    void OnDebrisWake(UPrimitiveComponent* Component, FName BoneName);
    void LaunchDebrisSample(const TArray<FTransform>& BrokenBricks, const FRTSBlast& Blast, int32 Limit,
        FFrameBudget& Budget);
    void LaunchDebris(const FTransform& Transform, const FRTSBlast& Blast, bool bPhysical);
    void UpdateVisualBricks(float DeltaSeconds);
    void AllocateBrick();
    void RecycleBrick(int32 PoolIndex);
    void UpdateBrickPhysics(float DeltaSeconds);

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> CosmeticDebris;

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> ConcreteChips;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> ExposedConcrete;

    UPROPERTY()
    TObjectPtr<UPhysicalMaterial> RoofPhysics;

    UPROPERTY()
    TMap<uint16, TObjectPtr<UStaticMesh>> FracturedRoofs;

    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> DebrisPool;
    TSet<TWeakObjectPtr<UPrimitiveComponent>> PuffsEmitted;
    TMap<TWeakObjectPtr<UStaticMeshComponent>, uint8> RoofDamage;
    TMap<TWeakObjectPtr<UStaticMeshComponent>, FRoofFracture> PendingRoofFractures;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> RoofFragments;

    TArray<int32> FreeDebris;
    TArray<FActiveBrick> ActiveDebris;
    TArray<FActiveBrick> RestingBricks;
    TArray<FVisualBrick> VisualBricks;
    TArray<FTransform> VisualTransforms;
    TArray<FTransform> ChipTransforms;
    TArray<FFallingRoofSection> FallingRoofSections;
    TArray<FRoofDescent> RoofDescents;
    TArray<FRestingRoofSection> RestingRoofSections;
    TArray<TWeakObjectPtr<ARTSMasonryBuilding>> CollapsingBuildings;
    TArray<FPendingBlast> PendingBlasts;
    int32 BrokenPanelCount = 0;
    int32 ReleasedRoofSectionCount = 0;
    int32 ActiveRoofFragments = 0;
    int32 FracturedRoofCount = 0;
    int32 PreviousVisualCount = 0;
};
