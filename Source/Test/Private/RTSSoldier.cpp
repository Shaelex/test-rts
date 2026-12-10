#include "RTSSoldier.h"

#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "RTSBullet.h"
#include "RTSGameMode.h"
#include "RTSGrenade.h"
#include "UObject/ConstructorHelpers.h"

ARTSSoldier::ARTSSoldier()
{
    GetCapsuleComponent()->InitCapsuleSize(34.0f, 92.0f);
    AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
    AIControllerClass = AAIController::StaticClass();
    bUseControllerRotationYaw = false;
    UCharacterMovementComponent* Movement = GetCharacterMovement();
    Movement->bOrientRotationToMovement = true;
    Movement->RotationRate.Yaw = 540.0;
    Movement->MaxWalkSpeed = 420.0f;

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Box(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Uniform(TEXT("/Game/Art/CityPrototype/M_Uniform.M_Uniform"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Helmet(TEXT("/Game/Art/CityPrototype/M_Helmet.M_Helmet"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Skin(TEXT("/Game/Art/CityPrototype/M_Skin.M_Skin"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Trim(TEXT("/Game/Art/CityPrototype/M_Roof.M_Roof"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Marker(TEXT("/Game/Art/CityPrototype/M_UnitMarker.M_UnitMarker"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Rifleman(TEXT("/Game/Art/Infantry/SM_Infantry_Rifleman.SM_Infantry_Rifleman"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> PlUniform(TEXT("/Game/Art/Infantry/Materials/MI_PL_Uniform.MI_PL_Uniform"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> PlEquipment(TEXT("/Game/Art/Infantry/Materials/MI_PL_Equipment.MI_PL_Equipment"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> RuUniform(TEXT("/Game/Art/Infantry/Materials/MI_RU_Uniform.MI_RU_Uniform"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> RuEquipment(TEXT("/Game/Art/Infantry/Materials/MI_RU_Equipment.MI_RU_Equipment"));
    PolishUniform = PlUniform.Object;
    PolishEquipment = PlEquipment.Object;
    RussianUniform = RuUniform.Object;
    RussianEquipment = RuEquipment.Object;

    const auto AddPart = [this](const TCHAR* Name, UStaticMesh* PartMesh, UMaterialInterface* Material,
        const FVector& Location, const FVector& Scale)
    {
        UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        Part->SetupAttachment(GetCapsuleComponent());
        Part->SetStaticMesh(PartMesh);
        Part->SetMaterial(0, Material);
        Part->SetRelativeLocation(Location);
        Part->SetRelativeScale3D(Scale);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        BlockParts.Add(Part);
        return Part;
    };

    AddPart(TEXT("Torso"), Box.Object, Uniform.Object, FVector(0, 0, 19), FVector(0.35, 0.53, 0.66));
    AddPart(TEXT("Vest"), Box.Object, Trim.Object, FVector(14, 0, 21), FVector(0.15, 0.49, 0.45));
    AddPart(TEXT("Pack"), Box.Object, Helmet.Object, FVector(-23, 0, 23), FVector(0.19, 0.42, 0.47));
    AddPart(TEXT("Head"), Sphere.Object, Skin.Object, FVector(3, 0, 63), FVector(0.33, 0.34, 0.36));
    AddPart(TEXT("Helmet"), Sphere.Object, Helmet.Object, FVector(0, 0, 75), FVector(0.42, 0.43, 0.30));
    AddPart(TEXT("LeftArm"), Box.Object, Uniform.Object, FVector(4, -32, 13), FVector(0.19, 0.16, 0.55));
    AddPart(TEXT("RightArm"), Box.Object, Uniform.Object, FVector(4, 32, 13), FVector(0.19, 0.16, 0.55));
    AddPart(TEXT("LeftLeg"), Box.Object, Uniform.Object, FVector(0, -13, -45), FVector(0.22, 0.22, 0.65));
    AddPart(TEXT("RightLeg"), Box.Object, Uniform.Object, FVector(0, 13, -45), FVector(0.22, 0.22, 0.65));
    AddPart(TEXT("LeftBoot"), Box.Object, Trim.Object, FVector(7, -13, -81), FVector(0.31, 0.23, 0.17));
    AddPart(TEXT("RightBoot"), Box.Object, Trim.Object, FVector(7, 13, -81), FVector(0.31, 0.23, 0.17));
    SelectionMarker = AddPart(TEXT("UnitMarker"), Cylinder.Object, Marker.Object, FVector(0, 0, -86), FVector(0.90, 0.90, 0.025));
    BlockParts.Pop();

    // Riflemen of a team use the infantry figure: 185 cm tall, pivot at the feet, facing +X.
    Figure = AddPart(TEXT("Figure"), Rifleman.Object, nullptr, FVector(0, 0, -92), FVector::OneVector);
    BlockParts.Pop();
    Figure->SetVisibility(false);
}

void ARTSSoldier::SetTeam(ERTSTeam NewTeam)
{
    Team = NewTeam;
    const bool bRifleman = Team != ERTSTeam::None;
    for (UStaticMeshComponent* Part : BlockParts)
    {
        Part->SetVisibility(!bRifleman);
    }
    Figure->SetVisibility(bRifleman);
    SelectionMarker->SetVisibility(!bRifleman || bSelected);
    if (bRifleman)
    {
        const bool bPolish = Team == ERTSTeam::Poland;
        Figure->SetMaterialByName(TEXT("Uniform"), bPolish ? PolishUniform : RussianUniform);
        Figure->SetMaterialByName(TEXT("Equipment"), bPolish ? PolishEquipment : RussianEquipment);
        GetCharacterMovement()->SetAvoidanceEnabled(true);
        FireCooldown = FMath::FRandRange(0.2f, FireInterval);
    }
}

bool ARTSSoldier::IsEnemyOf(const ARTSSoldier& Other) const
{
    return Team != ERTSTeam::None && Other.Team != ERTSTeam::None && Team != Other.Team;
}

void ARTSSoldier::SetSelected(bool bNowSelected)
{
    bSelected = bNowSelected && IsAlive();
    SelectionMarker->SetVisibility(Team == ERTSTeam::None || bSelected);
}

FVector ARTSSoldier::GetFeetLocation() const
{
    return GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
}

FVector ARTSSoldier::GetMuzzleLocation() const
{
    return GetActorLocation() + FVector(0, 0, 45);
}

TOptional<double> ARTSSoldier::GetBulletHitDistance(const FVector& Start, const FVector& End) const
{
    constexpr double BodyRadius = 30.0;
    const FVector Spine(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - BodyRadius);
    FVector OnPath;
    FVector OnBody;
    FMath::SegmentDistToSegmentSafe(Start, End, GetActorLocation() - Spine, GetActorLocation() + Spine, OnPath, OnBody);
    if (FVector::DistSquared(OnPath, OnBody) > FMath::Square(BodyRadius))
    {
        return {};
    }
    return FMath::Max(0.0, FVector::Dist(Start, OnPath) - BodyRadius);
}

bool ARTSSoldier::CanSee(const ARTSSoldier& Other) const
{
    FCollisionQueryParams Query;
    Query.AddIgnoredActor(this);
    Query.AddIgnoredActor(&Other);
    FHitResult Hit;
    return !GetWorld()->LineTraceSingleByChannel(Hit, GetActorLocation() + FVector(0, 0, 60),
        Other.GetActorLocation() + FVector(0, 0, 40), ECC_Visibility, Query);
}

void ARTSSoldier::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (Team == ERTSTeam::None || !IsAlive())
    {
        return;
    }

    FireCooldown -= DeltaSeconds;
    ThinkCooldown -= DeltaSeconds;
    ChaseCooldown -= DeltaSeconds;
    TimeSinceHit += DeltaSeconds;
    if (ThinkCooldown <= 0.0f)
    {
        ThinkCooldown = FMath::FRandRange(0.16f, 0.24f);
        UpdateTarget();
    }

    const ARTSSoldier* Enemy = Target.Get();
    if (!Enemy || !Enemy->IsAlive())
    {
        return;
    }

    const bool bMoving = IsMoving();
    if (!bMoving)
    {
        const FRotator Facing(0, (Enemy->GetActorLocation() - GetActorLocation()).Rotation().Yaw, 0);
        SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), Facing, DeltaSeconds, 420.0f));
    }
    if (FireCooldown <= 0.0f)
    {
        // The aim wanders over the body, so low cover stops most rounds but not all of them.
        const FVector Aim = Enemy->GetFeetLocation() + FVector(0, 0, FMath::FRandRange(50.0f, 130.0f));
        const FVector Direction = (Aim - GetMuzzleLocation()).GetSafeNormal();
        FireBullet(FMath::VRandCone(Direction, FMath::DegreesToRadians(bMoving ? 3.0f : 1.2f)));
        FireCooldown = FireInterval * FMath::FRandRange(0.85f, 1.25f) * (bMoving ? 1.6f : 1.0f);
    }
}

void ARTSSoldier::UpdateTarget()
{
    Target = nullptr;
    const ARTSGameMode* GameMode = GetWorld()->GetAuthGameMode<ARTSGameMode>();
    if (!GameMode)
    {
        return;
    }

    if (ARTSSoldier* Ordered = AttackOrder.Get(); Ordered && Ordered->IsAlive())
    {
        const bool bInReach = FVector::DistSquared2D(GetActorLocation(), Ordered->GetActorLocation()) <=
            FMath::Square(RifleRange * 0.85f) && CanSee(*Ordered);
        if (bInReach)
        {
            Target = Ordered;
            if (bChasing)
            {
                StopMoving();
                bChasing = false;
            }
            return;
        }
        if (ChaseCooldown <= 0.0f)
        {
            bChasing = RequestMove(Ordered->GetFeetLocation());
            ChaseCooldown = 1.0f;
        }
    }
    else if (AttackOrder.IsValid() || bChasing)
    {
        AttackOrder = nullptr;
        if (bChasing)
        {
            StopMoving();
            bChasing = false;
        }
    }

    double Nearest = FMath::Square(static_cast<double>(RifleRange));
    for (ARTSSoldier* Other : GameMode->GetSoldiers())
    {
        if (!Other || !Other->IsAlive() || !IsEnemyOf(*Other))
        {
            continue;
        }
        const double Distance = FVector::DistSquared(GetActorLocation(), Other->GetActorLocation());
        if (Distance < Nearest && CanSee(*Other))
        {
            Nearest = Distance;
            Target = Other;
        }
    }
}

void ARTSSoldier::OrderAttack(ARTSSoldier* Enemy)
{
    if (IsAlive() && Enemy && Enemy->IsAlive() && IsEnemyOf(*Enemy))
    {
        AttackOrder = Enemy;
        ChaseCooldown = 0.0f;
        ThinkCooldown = 0.0f;
    }
}

ARTSBullet* ARTSSoldier::FireBullet(const FVector& Direction)
{
    FActorSpawnParameters SpawnParams;
    SpawnParams.Owner = this;
    SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ARTSBullet* Bullet = GetWorld()->SpawnActor<ARTSBullet>(GetMuzzleLocation(), Direction.Rotation(), SpawnParams);
    if (Bullet)
    {
        Bullet->Launch(Direction, Team);
    }
    return Bullet;
}

void ARTSSoldier::ApplyBulletHit()
{
    TimeSinceHit = 0.0f;
    if (IsAlive() && --Health <= 0)
    {
        Die();
    }
}

void ARTSSoldier::Die()
{
    Health = 0;
    SetSelected(false);
    StopMoving();
    Target = nullptr;
    AttackOrder = nullptr;
    bChasing = false;
    GetCharacterMovement()->DisableMovement();
    GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    // The figure has no animation yet: a fallen soldier lies on his back.
    Figure->SetRelativeLocationAndRotation(FVector(0, 0, -77), FRotator(90, 0, 0));
}

void ARTSSoldier::StopMoving()
{
    if (AAIController* AI = Cast<AAIController>(GetController()))
    {
        AI->StopMovement();
    }
}

bool ARTSSoldier::IsMoving() const
{
    const AAIController* AI = Cast<AAIController>(GetController());
    return AI && AI->GetMoveStatus() != EPathFollowingStatus::Idle;
}

bool ARTSSoldier::MoveToGroundPoint(const FVector& GroundPoint)
{
    AttackOrder = nullptr;
    bChasing = false;
    return RequestMove(GroundPoint);
}

bool ARTSSoldier::RequestMove(const FVector& GroundPoint)
{
    AAIController* AI = Cast<AAIController>(GetController());
    UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
    if (!AI || !Navigation || !IsAlive())
    {
        return false;
    }

    const FNavAgentProperties& Agent = GetNavAgentPropertiesRef();
    FNavLocation Destination;
    if (!Navigation->ProjectPointToNavigation(GroundPoint, Destination, FVector(28, 28, 55), &Agent))
    {
        return false;
    }

    FAIMoveRequest Move(Destination.Location);
    Move.SetAcceptanceRadius(25.0f);
    Move.SetReachTestIncludesAgentRadius(false);
    Move.SetAllowPartialPath(false);

    FPathFindingQuery Query;
    if (!AI->BuildPathfindingQuery(Move, Query))
    {
        return false;
    }

    FNavPathSharedPtr Path;
    AI->FindPathForMoveRequest(Move, Query, Path);
    return Path.IsValid() && !Path->IsPartial() && AI->RequestMove(Move, Path).IsValid();
}

ARTSGrenade* ARTSSoldier::ThrowGrenadeAt(const FVector& TargetPoint)
{
    constexpr int32 MaxActiveGrenades = 12;
    ActiveGrenades.RemoveAll([](const TWeakObjectPtr<ARTSGrenade>& Grenade) { return !Grenade.IsValid(); });
    if (ActiveGrenades.Num() >= MaxActiveGrenades)
    {
        return nullptr;
    }

    FActorSpawnParameters SpawnParams;
    SpawnParams.Owner = this;
    ARTSGrenade* Grenade = GetWorld()->SpawnActor<ARTSGrenade>(
        GetActorLocation() + FVector(0, 0, 53), FRotator::ZeroRotator, SpawnParams);
    if (Grenade)
    {
        Grenade->Launch(TargetPoint);
        ActiveGrenades.Add(Grenade);
    }
    return Grenade;
}
