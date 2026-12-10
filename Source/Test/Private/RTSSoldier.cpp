#include "RTSSoldier.h"

#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "NavigationSystem.h"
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
    AddPart(TEXT("UnitMarker"), Cylinder.Object, Marker.Object, FVector(0, 0, -86), FVector(0.90, 0.90, 0.025));
}

bool ARTSSoldier::MoveToGroundPoint(const FVector& GroundPoint)
{
    AAIController* AI = Cast<AAIController>(GetController());
    UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
    if (!AI || !Navigation)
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
