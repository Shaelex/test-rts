#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTSDestructionEffects.generated.h"

class UInstancedStaticMeshComponent;
class UDecalComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UStaticMesh;
class UStaticMeshComponent;
struct FRTSBlast;

UCLASS()
class ARTSDestructionEffects : public AActor
{
    GENERATED_BODY()

public:
    static constexpr int32 MaxDustPuffs = 156;
    static constexpr int32 MaxSmokePuffs = 56;
    static constexpr int32 MaxSootMarks = 96;
    static constexpr int32 MaxInteriorFires = 24;
    static constexpr int32 MaxCharredDebris = 96;

    ARTSDestructionEffects();
    void PlayExplosion(const FRTSBlast& Blast);
    void PlayImpact(const FVector& Position, bool bLarge);
    void IgniteFurniture(UPrimitiveComponent& Furniture);
    int32 GetExplosionCount() const { return ExplosionCount; }
    int32 GetImpactCount() const { return ImpactCount; }
    int32 GetActivePuffCount() const { return Dust.Puffs.Num() + Smoke.Puffs.Num(); }
    int32 GetSootMarkCount() const { return SootMarks.Num(); }
    int32 GetActiveFireCount() const { return Fires.Num(); }
    int32 GetCharredPieceCount() const { return CharredPieces.Num(); }

protected:
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

private:
    struct FPuff
    {
        FVector Location;
        FVector Velocity;
        float Life;
        float StartSize;
        float EndSize;
        float Opacity;
        float Roll;
        float RollSpeed;
        float Age = 0.0f;
    };

    struct FPuffBatch
    {
        TArray<FPuff> Puffs;
        TArray<FTransform> Transforms;
        int32 PreviousCount = 0;
    };

    struct FInteriorFire
    {
        TWeakObjectPtr<UPrimitiveComponent> Furniture;
        TArray<TWeakObjectPtr<UMaterialInstanceDynamic>, TInlineAllocator<4>> CharMaterials;
        TArray<TWeakObjectPtr<UStaticMeshComponent>, TInlineAllocator<4>> WoodMeshes;
        float Age = 0.0f;
        float NextSmokeAt = 0.0f;
        float NextSpreadAt = 1.15f;
        float Phase = 0.0f;
    };

    void SpawnPuffs(FPuffBatch& Batch, int32 Count, const FVector& Position, const FVector& Drift,
        float Size, float Spread, bool bSmoke);
    void UpdateBatch(FPuffBatch& Batch, UInstancedStaticMeshComponent& Mesh, const FQuat& Billboard, float DeltaSeconds);
    void AddSootMark(const FRTSBlast& Blast);
    void PlaceSootMark(const FHitResult& Surface, double Radius);
    void UpdateFires(const FQuat& Billboard, float DeltaSeconds);
    void BurnOutFurniture(FInteriorFire& Fire);
    UStaticMeshComponent* AcquireCharredPiece();

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> DustMesh;

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> SmokeMesh;
    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> FlameMesh;
    UPROPERTY()
    TObjectPtr<UMaterialInterface> SootMaterial;
    UPROPERTY()
    TObjectPtr<UMaterialInterface> CharredWood;
    UPROPERTY()
    TArray<TObjectPtr<UDecalComponent>> SootMarks;
    UPROPERTY()
    TObjectPtr<UStaticMesh> CharredShape;
    UPROPERTY()
    TObjectPtr<UMaterialInstanceDynamic> CharredFinish;
    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> CharredPieces;

    FPuffBatch Dust;
    FPuffBatch Smoke;
    TArray<FInteriorFire> Fires;
    TArray<FTransform> FlameTransforms;
    TMap<FIntVector, double> RecentImpacts;
    uint64 ImpactFrame = MAX_uint64;
    int32 ImpactBurstsThisFrame = 0;
    int32 ExplosionCount = 0;
    int32 ImpactCount = 0;
    int32 NextSootMark = 0;
    int32 VisibleFires = 0;
    int32 NextCharredPiece = 0;
};
