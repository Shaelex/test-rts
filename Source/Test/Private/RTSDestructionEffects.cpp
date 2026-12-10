#include "RTSDestructionEffects.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RTSBlast.h"
#include "RTSConcreteFracture.h"
#include "RTSMasonryBuilding.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr int32 MaxImpactBurstsPerFrame = 6;
    constexpr double ImpactCellSize = 140.0;
    constexpr double ImpactCooldown = 0.11;
}

ARTSDestructionEffects::ARTSDestructionEffects()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> PuffMaterial(
        TEXT("/Game/Art/Destruction/M_DestructionPuff.M_DestructionPuff"));
    const auto CreateMesh = [&](const TCHAR* Name)
    {
        UInstancedStaticMeshComponent* Mesh = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
        Mesh->SetupAttachment(GetRootComponent());
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetCastShadow(false);
        Mesh->SetStaticMesh(Plane.Object);
        Mesh->SetMaterial(0, PuffMaterial.Object);
        Mesh->SetNumCustomDataFloats(1);
        return Mesh;
    };
    DustMesh = CreateMesh(TEXT("Dust"));
    SmokeMesh = CreateMesh(TEXT("Smoke"));
    SmokeMesh->SetTranslucentSortPriority(1);
    FlameMesh = CreateMesh(TEXT("Flames"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Flame(
        TEXT("/Game/Art/CityPrototype/M_InteriorFlame.M_InteriorFlame"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Soot(
        TEXT("/Game/Art/CityPrototype/M_BlastSoot.M_BlastSoot"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Char(
        TEXT("/Game/Art/CityPrototype/M_CharredWood.M_CharredWood"));
    FlameMesh->SetMaterial(0, Flame.Object);
    FlameMesh->SetTranslucentSortPriority(2);
    SootMaterial = Soot.Object;
    CharredWood = Char.Object;
}

void ARTSDestructionEffects::BeginPlay()
{
    Super::BeginPlay();
    const auto PrepareBatch = [](FPuffBatch& Batch, UInstancedStaticMeshComponent& Mesh, int32 Capacity,
        const FLinearColor& Tint)
    {
        Batch.Puffs.Reserve(Capacity);
        Batch.Transforms.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), Capacity);
        Mesh.AddInstances(Batch.Transforms, false, false, false);
        if (UMaterialInstanceDynamic* Material = Mesh.CreateDynamicMaterialInstance(0))
        {
            Material->SetVectorParameterValue(TEXT("Tint"), Tint);
        }
    };
    PrepareBatch(Dust, *DustMesh, MaxDustPuffs, FLinearColor(0.52f, 0.40f, 0.28f));
    PrepareBatch(Smoke, *SmokeMesh, MaxSmokePuffs, FLinearColor(0.105f, 0.115f, 0.13f));
    FlameTransforms.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), MaxInteriorFires);
    FlameMesh->AddInstances(FlameTransforms, false, false, false);
    Fires.Reserve(MaxInteriorFires);
    SootMarks.Reserve(MaxSootMarks);
}

void ARTSDestructionEffects::PlayExplosion(const FRTSBlast& Blast)
{
    const float Scale = FMath::Clamp(static_cast<float>(Blast.GetRadiusScale()), 1.0f, 3.2f);
    const FVector Offset = Blast.SurfaceNormal * 20.0;
    const FVector SurfaceDrift = Blast.SurfaceNormal * 37.0;
    SpawnPuffs(Dust, FMath::RoundToInt(17.0f * Scale), Blast.Origin + Offset + FVector(0, 0, 30),
        SurfaceDrift + FVector(0, 0, 66), 144.0f * Scale, 115.0f * Scale, false);
    SpawnPuffs(Smoke, FMath::RoundToInt(6.0f * Scale), Blast.Origin + Offset + FVector(0, 0, 58),
        SurfaceDrift + FVector(20, -8, 151), 115.0f * Scale, 49.0f * Scale, true);
    AddSootMark(Blast);
    ++ExplosionCount;
}

void ARTSDestructionEffects::AddSootMark(const FRTSBlast& Blast)
{
    if (!SootMaterial)
    {
        return;
    }
    const FVector Normal = Blast.SurfaceNormal.GetSafeNormal();
    FHitResult Surface;
    if (!GetWorld()->LineTraceSingleByChannel(Surface, Blast.Origin + Normal * 10.0,
        Blast.Origin - Normal * 18.0, ECC_Visibility) || !Surface.GetComponent())
    {
        return;
    }

    const double Radius = 62.0 * FMath::Clamp(Blast.GetRadiusScale(), 1.0, 2.8);
    PlaceSootMark(Surface, Radius);
    if (FMath::Abs(Surface.ImpactNormal.Z) < 0.45)
    {
        const FVector BaseProbe = Surface.ImpactPoint + Surface.ImpactNormal * 25.0;
        FHitResult Base;
        if (GetWorld()->LineTraceSingleByChannel(Base, BaseProbe, BaseProbe - FVector(0, 0, Radius * 1.65), ECC_Visibility) &&
            Base.ImpactNormal.Z > 0.6)
        {
            PlaceSootMark(Base, Radius * 0.78);
        }
    }
}

void ARTSDestructionEffects::PlaceSootMark(const FHitResult& Surface, double Radius)
{
    UDecalComponent* Mark;
    if (SootMarks.Num() < MaxSootMarks)
    {
        Mark = NewObject<UDecalComponent>(this);
        Mark->SetupAttachment(GetRootComponent());
        Mark->SetDecalMaterial(SootMaterial);
        Mark->SetFadeScreenSize(0.0f);
        Mark->RegisterComponent();
        SootMarks.Add(Mark);
    }
    else
    {
        Mark = SootMarks[NextSootMark];
        NextSootMark = (NextSootMark + 1) % MaxSootMarks;
    }
    Mark->AttachToComponent(GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
    Mark->DecalSize = FVector(14.0, Radius, Radius * 0.88);
    FRotator Rotation = Surface.ImpactNormal.Rotation();
    Rotation.Roll = GetTypeHash(Surface.ImpactPoint) % 360;
    Mark->SetWorldLocationAndRotation(Surface.ImpactPoint, Rotation);
    Mark->MarkRenderStateDirty();
}

void ARTSDestructionEffects::IgniteFurniture(UPrimitiveComponent& Furniture)
{
    if (!CharredWood || Fires.Num() >= MaxInteriorFires || Furniture.ComponentHasTag(TEXT("RTSBurningWood")))
    {
        return;
    }
    FInteriorFire Fire;
    Fire.Furniture = &Furniture;
    Fire.Phase = (Furniture.GetUniqueID() % 101) / 101.0f;
    for (USceneComponent* Child : Furniture.GetAttachChildren())
    {
        if (UStaticMeshComponent* Wood = Cast<UStaticMeshComponent>(Child); Wood &&
            Wood->ComponentHasTag(TEXT("RTSBurnableWood")))
        {
            if (UMaterialInstanceDynamic* Material = Wood->CreateDynamicMaterialInstance(0, CharredWood))
            {
                Material->SetScalarParameterValue(TEXT("Char"), 0.12f);
                Fire.CharMaterials.Add(Material);
                Fire.WoodMeshes.Add(Wood);
                Wood->ComponentTags.Remove(TEXT("RTSBurnableWood"));
            }
        }
    }
    if (!Fire.CharMaterials.IsEmpty())
    {
        Furniture.ComponentTags.Add(TEXT("RTSBurningWood"));
        Fires.Add(MoveTemp(Fire));
        SetActorTickEnabled(true);
    }
}

void ARTSDestructionEffects::PlayImpact(const FVector& Position, bool bLarge)
{
    if (ImpactFrame != GFrameCounter)
    {
        ImpactFrame = GFrameCounter;
        ImpactBurstsThisFrame = 0;
    }
    if (ImpactBurstsThisFrame >= MaxImpactBurstsPerFrame || Dust.Puffs.Num() >= MaxDustPuffs)
    {
        return;
    }

    const double Now = GetWorld()->GetTimeSeconds();
    const FIntVector Cell(FMath::FloorToInt32(Position.X / ImpactCellSize),
        FMath::FloorToInt32(Position.Y / ImpactCellSize), FMath::FloorToInt32(Position.Z / ImpactCellSize));
    if (RecentImpacts.Num() >= 128)
    {
        for (auto It = RecentImpacts.CreateIterator(); It; ++It)
        {
            if (Now - It.Value() >= ImpactCooldown)
            {
                It.RemoveCurrent();
            }
        }
    }
    if (const double* Last = RecentImpacts.Find(Cell); Last && Now - *Last < ImpactCooldown)
    {
        return;
    }

    RecentImpacts.Add(Cell, Now);
    ++ImpactBurstsThisFrame;
    ++ImpactCount;
    SpawnPuffs(Dust, bLarge ? 10 : 4, Position + FVector(0, 0, bLarge ? 28 : 18), FVector(0, 0, 56),
        bLarge ? 158.0f : 70.0f, bLarge ? 88.0f : 42.0f, false);
}

void ARTSDestructionEffects::SpawnPuffs(FPuffBatch& Batch, int32 Count, const FVector& Position,
    const FVector& Drift, float Size, float Spread, bool bSmoke)
{
    const int32 FreeSlots = Batch.Transforms.Num() - Batch.Puffs.Num();
    for (int32 Index = 0; Index < FMath::Min(Count, FreeSlots); ++Index)
    {
        const double Angle = FMath::FRandRange(0.0, UE_TWO_PI);
        const FVector Outward(FMath::Cos(Angle), FMath::Sin(Angle), 0);
        const float PuffSize = Size * FMath::FRandRange(0.55f, 1.2f);
        const FVector Offset = Outward * FMath::FRandRange(0.0f, Spread) + FVector(0, 0, FMath::FRandRange(8.0f, 34.0f));
        const FVector Velocity = Drift + Outward * FMath::FRandRange(36.0f, 118.0f);
        const float Life = bSmoke ? FMath::FRandRange(2.2f, 3.4f) : FMath::FRandRange(1.6f, 2.6f);
        Batch.Puffs.Add({ Position + Offset, Velocity, Life, PuffSize, PuffSize * (bSmoke ? 2.4f : 2.0f),
            bSmoke ? 0.34f : 0.38f, static_cast<float>(Angle), FMath::FRandRange(-0.75f, 0.75f) });
    }
    if (!Batch.Puffs.IsEmpty())
    {
        SetActorTickEnabled(true);
    }
}

void ARTSDestructionEffects::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    FRotator ViewRotation(-55, -45, 0);
    if (const APlayerController* Player = GetWorld()->GetFirstPlayerController(); Player && Player->PlayerCameraManager)
    {
        ViewRotation = Player->PlayerCameraManager->GetCameraRotation();
    }
    const FVector ViewRight = FRotationMatrix(ViewRotation).GetUnitAxis(EAxis::Y);
    const FQuat Billboard = FRotationMatrix::MakeFromZX(-ViewRotation.Vector(), ViewRight).ToQuat();
    UpdateFires(Billboard, DeltaSeconds);
    UpdateBatch(Dust, *DustMesh, Billboard, DeltaSeconds);
    UpdateBatch(Smoke, *SmokeMesh, Billboard, DeltaSeconds);
    if (Dust.Puffs.IsEmpty() && Smoke.Puffs.IsEmpty() && Fires.IsEmpty())
    {
        SetActorTickEnabled(false);
    }
}

void ARTSDestructionEffects::UpdateFires(const FQuat& Billboard, float DeltaSeconds)
{
    constexpr float BurnSeconds = 6.0f;
    TArray<TWeakObjectPtr<UPrimitiveComponent>, TInlineAllocator<MaxInteriorFires>> Spread;
    for (int32 Index = Fires.Num() - 1; Index >= 0; --Index)
    {
        FInteriorFire& Fire = Fires[Index];
        UPrimitiveComponent* Furniture = Fire.Furniture.Get();
        if (!Furniture)
        {
            Fires.RemoveAtSwap(Index);
            continue;
        }
        Fire.Age += DeltaSeconds;
        const float Progress = FMath::Min(Fire.Age / BurnSeconds, 1.0f);
        for (const TWeakObjectPtr<UMaterialInstanceDynamic>& Entry : Fire.CharMaterials)
        {
            if (UMaterialInstanceDynamic* Material = Entry.Get())
            {
                Material->SetScalarParameterValue(TEXT("Char"), FMath::Lerp(0.12f, 1.0f, Progress));
            }
        }
        if (Fire.Age >= Fire.NextSpreadAt && Fire.Age < BurnSeconds - 0.45f)
        {
            Fire.NextSpreadAt = Fire.Age + 0.42f;
            if (const ARTSMasonryBuilding* Building = Cast<ARTSMasonryBuilding>(Furniture->GetOwner()))
            {
                for (const TWeakObjectPtr<UPrimitiveComponent>& Entry : Building->GetBurnableInteriors())
                {
                    UPrimitiveComponent* Target = Entry.Get();
                    if (Target && !Target->ComponentHasTag(TEXT("RTSBurningWood")) && Building->CanFireReach(*Furniture, *Target))
                    {
                        Spread.AddUnique(Entry);
                    }
                }
            }
        }
        if (Progress >= 1.0f)
        {
            BurnOutFurniture(Fire);
            Fires.RemoveAtSwap(Index);
        }
    }
    for (const TWeakObjectPtr<UPrimitiveComponent>& Entry : Spread)
    {
        if (UPrimitiveComponent* Target = Entry.Get())
        {
            IgniteFurniture(*Target);
        }
    }
    const int32 Count = Fires.Num();
    const int32 UpdatedCount = FMath::Max(Count, VisibleFires);
    for (int32 Index = 0; Index < UpdatedCount; ++Index)
    {
        if (Index >= Count)
        {
            FlameTransforms[Index].SetScale3D(FVector::ZeroVector);
            continue;
        }
        FInteriorFire& Fire = Fires[Index];
        const UPrimitiveComponent* Furniture = Fire.Furniture.Get();
        const FVector Center = Furniture->GetComponentLocation() + FVector(0, 0, Furniture->Bounds.BoxExtent.Z * 0.72);
        const float Size = 0.68f * (1.0f - FMath::SmoothStep(4.0f, BurnSeconds, Fire.Age));
        FlameTransforms[Index] = FTransform(Billboard, Center + FVector(0, 0, Size * 29.0), FVector(Size, Size * 1.2, 1));
        FlameMesh->SetCustomDataValue(Index, 0, Fire.Phase, false);
        if (Fire.Age >= Fire.NextSmokeAt)
        {
            Fire.NextSmokeAt = Fire.Age + 0.36f;
            SpawnPuffs(Smoke, 1, Center + FVector(0, 0, 31.0), FVector(6, -8, 55), 42.0f, 10.0f, true);
        }
    }
    if (UpdatedCount > 0)
    {
        FlameMesh->BatchUpdateInstancesTransforms(0, MakeArrayView(FlameTransforms.GetData(), UpdatedCount), true, true, true);
    }
    VisibleFires = Count;
}

UStaticMeshComponent* ARTSDestructionEffects::AcquireCharredPiece()
{
    if (CharredPieces.Num() == MaxCharredDebris)
    {
        for (int32 Attempt = 0; Attempt < CharredPieces.Num(); ++Attempt)
        {
            UStaticMeshComponent* Piece = CharredPieces[NextCharredPiece];
            NextCharredPiece = (NextCharredPiece + 1) % CharredPieces.Num();
            if (!Piece->IsAnyRigidBodyAwake() || Piece->GetComponentLocation().Z < -600.0)
            {
                return Piece;
            }
        }
        return nullptr;
    }
    if (!CharredShape)
    {
        CharredShape = RTSConcreteFracture::BuildMesh(*this, 0x71);
        CharredFinish = UMaterialInstanceDynamic::Create(CharredWood, this);
        CharredFinish->SetScalarParameterValue(TEXT("Char"), 1.0f);
    }
    UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(this);
    Piece->SetMobility(EComponentMobility::Movable);
    Piece->SetupAttachment(GetRootComponent());
    Piece->SetStaticMesh(CharredShape);
    Piece->SetMaterial(0, CharredFinish);
    Piece->SetMaterial(1, CharredFinish);
    Piece->SetCollisionProfileName(TEXT("PhysicsActor"));
    Piece->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
    Piece->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
    Piece->SetCanEverAffectNavigation(false);
    Piece->SetGenerateOverlapEvents(false);
    Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Piece->RegisterComponent();
    CharredPieces.Add(Piece);
    return Piece;
}

void ARTSDestructionEffects::BurnOutFurniture(FInteriorFire& Fire)
{
    UPrimitiveComponent* Furniture = Fire.Furniture.Get();
    ARTSMasonryBuilding* Building = Cast<ARTSMasonryBuilding>(Furniture->GetOwner());
    if (!Building)
    {
        return;
    }
    FRandomStream Shape(Furniture->GetUniqueID());
    FBox WoodBounds(ForceInit);
    for (const TWeakObjectPtr<UStaticMeshComponent>& Entry : Fire.WoodMeshes)
    {
        if (const UStaticMeshComponent* Wood = Entry.Get())
        {
            WoodBounds += Wood->Bounds.GetBox();
        }
    }
    const FVector Velocity = Furniture->GetPhysicsLinearVelocity();
    Building->CollapseBurnedInterior(*Furniture);
    if (!WoodBounds.IsValid)
    {
        return;
    }
    const FVector Center = WoodBounds.GetCenter();
    const FVector Extent = WoodBounds.GetExtent();
    for (int32 Index = 0; Index < 5; ++Index)
    {
        UStaticMeshComponent* Piece = AcquireCharredPiece();
        if (!Piece)
        {
            break;
        }
        const FVector Offset = Extent * FVector(Shape.FRandRange(-0.74, 0.74), Shape.FRandRange(-0.74, 0.74),
            Shape.FRandRange(-0.38, 0.38));
        const FRotator Rotation(Shape.FRandRange(-38.0, 38.0), Shape.FRandRange(0.0, 360.0), Shape.FRandRange(-25.0, 25.0));
        const FVector Scale(Shape.FRandRange(0.13, 0.29), Shape.FRandRange(0.045, 0.095), Shape.FRandRange(0.025, 0.055));
        Piece->SetSimulatePhysics(false);
        Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Piece->SetWorldTransform(FTransform(Rotation, Center + Offset + FVector(0, 0, 4), Scale), false, nullptr,
            ETeleportType::TeleportPhysics);
        Piece->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Piece->SetSimulatePhysics(true);
        Piece->SetPhysicsLinearVelocity(Velocity + Offset.GetSafeNormal2D() * 38.0 + FVector(0, 0, 23.0));
    }
    SpawnPuffs(Smoke, 3, Center, FVector(14, -5, 65), 49.0f, 19.0f, true);
}

void ARTSDestructionEffects::UpdateBatch(FPuffBatch& Batch, UInstancedStaticMeshComponent& Mesh,
    const FQuat& Billboard, float DeltaSeconds)
{
    for (int32 Index = Batch.Puffs.Num() - 1; Index >= 0; --Index)
    {
        FPuff& Puff = Batch.Puffs[Index];
        Puff.Age += DeltaSeconds;
        if (Puff.Age >= Puff.Life)
        {
            Batch.Puffs.RemoveAtSwap(Index, 1, EAllowShrinking::No);
        }
        else
        {
            Puff.Location += Puff.Velocity * DeltaSeconds;
            Puff.Velocity *= FMath::Exp(-0.95 * DeltaSeconds);
            Puff.Roll += Puff.RollSpeed * DeltaSeconds;
        }
    }

    const int32 Count = Batch.Puffs.Num();
    const int32 UpdatedCount = FMath::Max(Count, Batch.PreviousCount);
    for (int32 Index = 0; Index < UpdatedCount; ++Index)
    {
        if (Index < Count)
        {
            const FPuff& Puff = Batch.Puffs[Index];
            const float Progress = Puff.Age / Puff.Life;
            const float Size = FMath::Lerp(Puff.StartSize, Puff.EndSize, Progress) / 100.0f;
            const float Opacity = Puff.Opacity * FMath::Min(Puff.Age / 0.09f, 1.0f) *
                (1.0f - FMath::SmoothStep(0.27f, 1.0f, Progress));
            Batch.Transforms[Index] = FTransform(Billboard * FQuat(FVector::UpVector, Puff.Roll), Puff.Location, FVector(Size));
            Mesh.SetCustomDataValue(Index, 0, Opacity, false);
        }
        else
        {
            Batch.Transforms[Index].SetScale3D(FVector::ZeroVector);
        }
    }
    if (UpdatedCount > 0)
    {
        Mesh.BatchUpdateInstancesTransforms(0, MakeArrayView(Batch.Transforms.GetData(), UpdatedCount), true, true, true);
    }
    Batch.PreviousCount = Count;
}
