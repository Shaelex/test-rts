#include "RTSParkedVehicle.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "RTSBlast.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr float HealthBarLength = 142.0f;
}

ARTSParkedVehicle::ARTSParkedVehicle()
{
    SpawnCollisionHandlingMethod = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    // Soldiers can shelter behind any vehicle, intact or wrecked.
    Tags.Add(TEXT("RTSCover"));

    Collision = CreateDefaultSubobject<UBoxComponent>(TEXT("VehicleCollision"));
    Collision->SetupAttachment(GetRootComponent());
    Collision->SetRelativeLocation(FVector(0, 0, 58));
    Collision->InitBoxExtent(FVector(124, 54, 58));
    Collision->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Collision->SetGenerateOverlapEvents(false);
    Collision->SetCanEverAffectNavigation(true);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Box(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Wheel(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Paint(TEXT("/Game/Art/CityPrototype/M_Helmet.M_Helmet"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Glass(TEXT("/Game/Art/CityPrototype/M_Glass.M_Glass"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Trim(TEXT("/Game/Art/CityPrototype/M_Roof.M_Roof"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Lights(TEXT("/Game/Art/CityPrototype/M_Paint.M_Paint"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Status(TEXT("/Game/Art/CityPrototype/M_UnitMarker.M_UnitMarker"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Rust(TEXT("/Game/Art/CityPrototype/M_Brick.M_Brick"));

    const auto AddPart = [this](const TCHAR* Name, UStaticMesh* PartMesh, UMaterialInterface* Material,
        const FVector& Position, const FVector& Scale)
    {
        UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        Part->SetupAttachment(GetRootComponent());
        Part->SetStaticMesh(PartMesh);
        Part->SetMaterial(0, Material);
        Part->SetRelativeLocation(Position);
        Part->SetRelativeScale3D(Scale);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        return Part;
    };

    Body = AddPart(TEXT("Body"), Box.Object, Paint.Object, FVector(0, 0, 49), FVector(2.40, 0.94, 0.53));
    Cab = AddPart(TEXT("Cab"), Box.Object, Paint.Object, FVector(42, 0, 86), FVector(1.02, 0.86, 0.58));
    AddPart(TEXT("Windshield"), Box.Object, Glass.Object, FVector(94, 0, 94), FVector(0.055, 0.77, 0.25));
    AddPart(TEXT("CargoBed"), Box.Object, Trim.Object, FVector(-62, 0, 76), FVector(0.99, 0.72, 0.10));
    AddPart(TEXT("LeftLamp"), Box.Object, Lights.Object, FVector(121, -31, 57), FVector(0.05, 0.18, 0.12));
    AddPart(TEXT("RightLamp"), Box.Object, Lights.Object, FVector(121, 31, 57), FVector(0.05, 0.18, 0.12));

    const auto AddWheel = [&](const TCHAR* Name, double X, double Y)
    {
        AddPart(Name, Wheel.Object, Trim.Object, FVector(X, Y, 25), FVector(0.46, 0.46, 0.18))
            ->SetRelativeRotation(FRotator(0, 0, 90));
    };
    AddWheel(TEXT("FrontLeftWheel"), 76, -47);
    AddWheel(TEXT("FrontRightWheel"), 76, 47);
    AddWheel(TEXT("RearLeftWheel"), -76, -47);
    AddWheel(TEXT("RearRightWheel"), -76, 47);

    HealthBackground = AddPart(TEXT("HealthBackground"), Box.Object, Trim.Object, FVector(0, 0, 152), FVector(1.55, 0.26, 0.045));
    HealthBackground->SetCastShadow(false);
    HealthFill = AddPart(TEXT("HealthFill"), Box.Object, Status.Object, FVector(0, 0, 156),
        FVector(HealthBarLength / 100.0f, 0.18, 0.04));
    HealthFill->SetCastShadow(false);
    DamagedPaint = Rust.Object;
    WreckPaint = Trim.Object;
}

void ARTSParkedVehicle::ApplyBlast(const FRTSBlast& Blast, float Exposure)
{
    const double Distance = GetBlastDistance(Blast.Origin);
    const double ScaledRadius = Blast.GetWaveRadius(FRTSBlast::WaveDuration);
    if (Health <= 0.0f || Distance > ScaledRadius)
    {
        return;
    }

    const double Falloff = 1.0 - Distance / ScaledRadius;
    Health = FMath::Max(0.0f, Health - static_cast<float>(
        FMath::Lerp(12.0, 66.0, Falloff) * Blast.Strength * Exposure));
    RefreshLook();
}

void ARTSParkedVehicle::SetCondition(float HealthFraction)
{
    Health = MaxHealth * FMath::Clamp(HealthFraction, 0.0f, 1.0f);
    RefreshLook();
    // A wreck that was on the map from the start needs no status bar.
    HealthBackground->SetVisibility(Health > 0.0f);
}

void ARTSParkedVehicle::RefreshLook()
{
    const float Fraction = Health / MaxHealth;
    HealthFill->SetVisibility(Fraction > 0.0f);
    HealthFill->SetRelativeScale3D(FVector(HealthBarLength * Fraction / 100.0f, 0.18, 0.04));
    HealthFill->SetRelativeLocation(FVector((Fraction - 1.0f) * HealthBarLength / 2.0f, 0, 156));
    if (Fraction <= 0.60f)
    {
        UMaterialInterface* Paint = Health > 0.0f ? DamagedPaint.Get() : WreckPaint.Get();
        Body->SetMaterial(0, Paint);
        Cab->SetMaterial(0, Paint);
        HealthFill->SetMaterial(0, DamagedPaint);
    }
}

double ARTSParkedVehicle::GetBlastDistance(const FVector& Origin) const
{
    return FMath::Sqrt(Collision->Bounds.GetBox().ComputeSquaredDistanceToPoint(Origin));
}

void ARTSParkedVehicle::GetWaveSamples(const FVector& Origin, TArray<FVector, TInlineAllocator<3>>& Samples) const
{
    const FBox Bounds = Collision->Bounds.GetBox();
    const FVector Nearest = Bounds.GetClosestPointTo(Origin);
    const FVector Side = FVector::CrossProduct(FVector::UpVector, (Bounds.GetCenter() - Origin).GetSafeNormal2D());
    const double Spread = 0.65 * FVector::DotProduct(Bounds.GetExtent(), Side.GetAbs());
    Samples.Add(Nearest);
    Samples.Add(Bounds.GetClosestPointTo(Nearest + Side * Spread + FVector(0, 0, Bounds.GetExtent().Z)));
    Samples.Add(Bounds.GetClosestPointTo(Nearest - Side * Spread + FVector(0, 0, Bounds.GetExtent().Z)));
}
