#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "RTSSoldier.generated.h"

class ARTSBullet;
class ARTSGrenade;
class UMaterialInterface;
class UStaticMeshComponent;

enum class ERTSTeam : uint8
{
    None,
    Poland,
    Russia,
};

UCLASS()
class ARTSSoldier : public ACharacter
{
    GENERATED_BODY()

public:
    static constexpr int32 MaxHealth = 3;
    static constexpr float RifleRange = 2600.0f;
    static constexpr float FireInterval = 0.9f;

    ARTSSoldier();

    virtual void Tick(float DeltaSeconds) override;

    // A move order from the player or the squad AI. It cancels any attack order.
    bool MoveToGroundPoint(const FVector& GroundPoint);
    void StopMoving();
    bool IsMoving() const;
    ARTSGrenade* ThrowGrenadeAt(const FVector& TargetPoint);

    // Riflemen of a team fight on their own: they fire at the nearest enemy they can see.
    void SetTeam(ERTSTeam NewTeam);
    ERTSTeam GetTeam() const { return Team; }
    bool IsEnemyOf(const ARTSSoldier& Other) const;
    int32 GetHealth() const { return Health; }
    bool IsAlive() const { return Health > 0; }
    void ApplyBulletHit();

    void SetSelected(bool bNowSelected);
    bool IsSelected() const { return bSelected; }

    // Keep after one enemy: close in until the rifle can reach it, then fire.
    void OrderAttack(ARTSSoldier* Enemy);
    ARTSSoldier* GetTarget() const { return Target.Get(); }
    bool CanSee(const ARTSSoldier& Other) const;
    ARTSBullet* FireBullet(const FVector& Direction);
    // Seconds since a bullet last hit this soldier; the squad AI treats a fresh hit as contact.
    float GetTimeSinceHit() const { return TimeSinceHit; }

    FVector GetFeetLocation() const;
    FVector GetMuzzleLocation() const;
    // Distance along the segment at which a bullet enters this soldier, if it does.
    TOptional<double> GetBulletHitDistance(const FVector& Start, const FVector& End) const;

private:
    bool RequestMove(const FVector& GroundPoint);
    void UpdateTarget();
    void Die();

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> Figure;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> SelectionMarker;

    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> BlockParts;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> PolishUniform;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> PolishEquipment;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> RussianUniform;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> RussianEquipment;

    TArray<TWeakObjectPtr<ARTSGrenade>> ActiveGrenades;
    TWeakObjectPtr<ARTSSoldier> Target;
    TWeakObjectPtr<ARTSSoldier> AttackOrder;
    ERTSTeam Team = ERTSTeam::None;
    int32 Health = MaxHealth;
    float FireCooldown = 0.0f;
    float ThinkCooldown = 0.0f;
    float ChaseCooldown = 0.0f;
    float TimeSinceHit = 100.0f;
    bool bSelected = false;
    bool bChasing = false;
};
