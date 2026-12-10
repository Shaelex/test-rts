#include "RTSMasonryBuilding.h"

#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Materials/MaterialInterface.h"
#include "Navigation/NavLinkProxy.h"
#include "NavigationSystem.h"
#include "RTSDestructionEffects.h"
#include "RTSDestructionManager.h"
#include "RTSGameMode.h"

namespace
{
    constexpr double GroundFloorHeight = 4.0;
    constexpr double DeckThickness = 13.0;
    constexpr double UpperFloorMinBuildingHeight = 407.0;

    UMaterialInterface* InteriorMaterial(const TCHAR* Name, UMaterialInterface* Fallback = nullptr)
    {
        const FString Path = FString::Printf(TEXT("/Game/Art/CityPrototype/M_%s.M_%s"), Name, Name);
        UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn);
        return Material ? Material : Fallback;
    }
}

UStaticMeshComponent* ARTSMasonryBuilding::AddInteriorBox(const FVector& Center, const FVector& Size,
    UMaterialInterface* Material, bool bWalkable, USceneComponent* Parent, bool bMovable)
{
    UStaticMeshComponent* Box = NewObject<UStaticMeshComponent>(this);
    Box->SetupAttachment(Parent ? Parent : GetRootComponent());
    Box->SetMobility((Parent || bMovable) ? EComponentMobility::Movable : EComponentMobility::Static);
    Box->SetStaticMesh(Bricks->GetStaticMesh());
    Box->SetMaterial(0, Material);
    Box->SetRelativeLocation(Parent ? Parent->GetComponentTransform().InverseTransformPosition(
        GetActorTransform().TransformPosition(Center)) : Center);
    Box->SetRelativeScale3D(Size / 100.0);
    Box->SetCanEverAffectNavigation(bWalkable);
    Box->SetCollisionProfileName(bWalkable ? TEXT("BlockAll") : TEXT("NoCollision"));
    Box->SetGenerateOverlapEvents(false);
    if (bWalkable)
    {
        Box->ComponentTags.Add(TEXT("RTSMoveSurface"));
    }
    Box->RegisterComponent();
    return Box;
}

void ARTSMasonryBuilding::BuildInterior(const AStaticMeshActor& Shell, const FVector& Size)
{
    const bool bIndustrial = Shell.ActorHasTag(TEXT("RTSWorkshop"));
    const bool bPublic = Shell.ActorHasTag(TEXT("RTSOffice"));
    UMaterialInterface* Concrete = InteriorMaterial(TEXT("Concrete"), FacadeMaterial);
    UMaterialInterface* Wood = InteriorMaterial(TEXT("InteriorWood"), FacadeMaterial);
    UMaterialInterface* Fabric = InteriorMaterial(TEXT("InteriorFabric"), FacadeMaterial);
    UMaterialInterface* Linen = InteriorMaterial(TEXT("InteriorLinen"), Concrete);
    UMaterialInterface* Steel = InteriorMaterial(TEXT("Galvanized"), Concrete);
    FloorMaterial = bIndustrial ? Concrete : (bPublic ? InteriorMaterial(TEXT("InteriorTile"), Concrete) : Wood);
    CutawayMaterial = InteriorMaterial(TEXT("InteriorCutaway"));

    const FVector2D HalfRoom(FMath::Max(65.0, Size.X * 0.5 - 36.0), FMath::Max(65.0, Size.Y * 0.5 - 36.0));
    AddInteriorBox(FVector(0, 0, GroundFloorHeight - 5.0), FVector(2 * HalfRoom.X, 2 * HalfRoom.Y, 10.0),
        FloorMaterial, true);

    if (Size.Z >= UpperFloorMinBuildingHeight && HalfRoom.X >= 290.0)
    {
        UpperFloorHeight = Size.Z * 0.5 + 6.0;
        const double RampLeft = -HalfRoom.X + 66.0;
        const double RampRight = FMath::Min(RampLeft + 430.0, HalfRoom.X - 95.0);
        constexpr double RampY = 92.0;
        constexpr double RampWidth = 142.0;
        const FBox2D Opening(FVector2D(RampLeft - 15.0, RampY - RampWidth * 0.5 - 2.0),
            FVector2D(RampRight, RampY + RampWidth * 0.5 + 2.0));
        const auto AddDeck = [&](double Left, double Bottom, double Right, double Top)
        {
            const FIntPoint Count(FMath::CeilToInt((Right - Left) / 138.0), FMath::CeilToInt((Top - Bottom) / 138.0));
            const FVector2D Size((Right - Left) / Count.X, (Top - Bottom) / Count.Y);
            for (int32 X = 0; X < Count.X; ++X)
            {
                for (int32 Y = 0; Y < Count.Y; ++Y)
                {
                    const FVector2D Start(Left + X * Size.X, Bottom + Y * Size.Y);
                    const FVector2D Midpoint = Start + Size * 0.5;
                    UStaticMeshComponent* Piece = AddInteriorBox(
                        FVector(Midpoint, UpperFloorHeight - DeckThickness * 0.5),
                        FVector(Size + FVector2D(0.6, 0.6), DeckThickness),
                        FloorMaterial, true, nullptr, true);
                    Piece->ComponentTags.Add(TEXT("RTSInteriorDeck"));
                    UpperFloor.Add({ Piece, FBox2D(Start, Start + Size) });
                }
            }
        };
        AddDeck(-HalfRoom.X, -HalfRoom.Y, Opening.Min.X, HalfRoom.Y);
        AddDeck(Opening.Max.X, -HalfRoom.Y, HalfRoom.X, HalfRoom.Y);
        AddDeck(Opening.Min.X, -HalfRoom.Y, Opening.Max.X, Opening.Min.Y);
        AddDeck(Opening.Min.X, Opening.Max.Y, Opening.Max.X, HalfRoom.Y);

        const FVector RampTravel(RampRight - RampLeft, 0, UpperFloorHeight - GroundFloorHeight);
        const FQuat Rotation = RampTravel.Rotation().Quaternion();
        const FVector Mid = FVector(RampLeft, RampY, GroundFloorHeight) + RampTravel * 0.5;
        UBoxComponent* Ramp = AddCollisionBox(FTransform(Rotation, Mid - Rotation.GetUpVector() * 5.0),
            FVector(RampTravel.Size() * 0.5 + 5.0, RampWidth * 0.5, 5), true);
        Ramp->ComponentTags.Add(TEXT("RTSMoveSurface"));
        StairRamp = Ramp;
        StairLanding = FVector2D(RampRight + 49.0, RampY);
        const FTransform LinkTransform(GetActorLocation());
        if (ANavLinkProxy* Proxy = GetWorld()->SpawnActorDeferred<ANavLinkProxy>(
            ANavLinkProxy::StaticClass(), LinkTransform, this))
        {
            Proxy->PointLinks.Reset();
            FNavigationLink& Link = Proxy->PointLinks.AddDefaulted_GetRef();
            Link.Left = FVector(RampLeft + 8.0, RampY, GroundFloorHeight + 8.0);
            Link.Right = FVector(StairLanding, UpperFloorHeight + 2.0);
            Link.Direction = ENavLinkDirection::BothWays;
            Proxy->FinishSpawning(LinkTransform);
            UNavigationSystemV1::UpdateActorInNavOctree(*Proxy);
            StairLink = Proxy;
        }
        constexpr int32 Steps = 16;
        constexpr int32 StepsPerPiece = 4;
        const FVector Step = RampTravel / Steps;
        const FVector RampStart(RampLeft, RampY, GroundFloorHeight);
        for (int32 First = 0; First < Steps; First += StepsPerPiece)
        {
            UStaticMeshComponent* Carrier = AddInteriorBox(
                RampStart + (First + StepsPerPiece * 0.5) * Step - Rotation.GetUpVector() * 8.0,
                FVector(Step.Size() * StepsPerPiece - 1.0, RampWidth - 8.0, 15.0), bIndustrial ? Steel : Wood,
                false, nullptr, true);
            Carrier->SetRelativeRotation(Rotation);
            Carrier->ComponentTags.Add(TEXT("RTSInteriorStairPiece"));
            StairPieces.Add(Carrier);
            if (!bIndustrial)
            {
                BurnableInteriors.Add(Carrier);
            }
            for (int32 Index = First; Index < First + StepsPerPiece; ++Index)
            {
                const FVector TreadSize(Step.X + 0.5, RampWidth, Step.Z + 8.0);
                UStaticMeshComponent* Tread = AddInteriorBox(RampStart + (Index + 0.5) * Step, TreadSize,
                    bIndustrial ? Steel : Wood, false, Carrier);
                Tread->SetWorldRotation(FQuat::Identity);
                Tread->SetWorldScale3D(TreadSize / 100.0);
                if (!bIndustrial)
                {
                    Tread->ComponentTags.Add(TEXT("RTSBurnableWood"));
                }
            }
        }
    }

    const auto Furnish = [&](double Floor, bool bUpper)
    {
        UBoxComponent* Furniture = nullptr;
        const auto Body = [&](double X, double Y, FVector Size, float Mass)
        {
            Furniture = NewObject<UBoxComponent>(this);
            Furniture->SetMobility(EComponentMobility::Movable);
            Furniture->SetupAttachment(GetRootComponent());
            Furniture->SetRelativeLocation(FVector(X, Y, Floor + Size.Z * 0.5 + 0.5));
            Furniture->InitBoxExtent(Size * 0.5);
            Furniture->SetCollisionProfileName(TEXT("PhysicsActor"));
            Furniture->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
            Furniture->SetCollisionResponseToChannel(RTSBrickCollisionChannel, ECR_Block);
            Furniture->SetGenerateOverlapEvents(false);
            Furniture->SetCanEverAffectNavigation(Mass >= 25.0f);
            if (Mass < 25.0f)
            {
                Furniture->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
            }
            Furniture->ComponentTags.Add(TEXT("RTSPhysicsFurniture"));
            if (bUpper)
            {
                Furniture->ComponentTags.Add(TEXT("RTSUpperFurniture"));
            }
            Furniture->BodyInstance.bStartAwake = false;
            Furniture->RegisterComponent();
            Furniture->SetMassOverrideInKg(NAME_None, Mass, true);
            Furniture->SetSimulatePhysics(true);
            Furniture->PutRigidBodyToSleep();
        };
        const auto Box = [&](double X, double Y, double Z, double Width, double Depth, double Height,
            UMaterialInterface* Material)
        {
            USceneComponent* Parent = Furniture;
            if (!Parent && bUpper)
            {
                const FInteriorDeckSection* Deck = UpperFloor.FindByPredicate([X, Y](const FInteriorDeckSection& Section)
                {
                    return Section.Footprint.IsInside(FVector2D(X, Y));
                });
                Parent = Deck ? Deck->Mesh.Get() : nullptr;
            }
            const FVector Size(Width, Depth, Height);
            UStaticMeshComponent* Item = AddInteriorBox(FVector(X, Y, Floor + Z), Size, Material, false, Parent);
            if (Parent && !Furniture)
            {
                Item->SetWorldScale3D(Size / 100.0);
            }
            if (Furniture && Material == Wood)
            {
                Item->ComponentTags.Add(TEXT("RTSBurnableWood"));
                BurnableInteriors.AddUnique(Furniture);
            }
            if (bUpper)
            {
                UpperFurniture.Add(Item);
            }
        };
        const double Left = -HalfRoom.X * 0.62;
        const double Right = HalfRoom.X * 0.61;
        const double Back = -HalfRoom.Y * 0.70;
        const double CabinetY = HalfRoom.Y - 22.0;
        const auto Obstacle = [&](double X, double Y, double Width, double Depth, double Height)
        {
            UBoxComponent* Collision = AddCollisionBox(FTransform(FVector(X, Y, Floor + Height * 0.5)),
                FVector(Width, Depth, Height) * 0.5, true);
            Collision->ComponentTags.Add(TEXT("RTSInteriorObstacle"));
            if (bUpper)
            {
                Collision->ComponentTags.Add(TEXT("RTSUpperFurniture"));
            }
        };
        if (bIndustrial)
        {
            Body(Left, Back, FVector(154, 52, 94), 58.0f);
            Box(Left, Back, 45, 154, 52, 90, Steel);
            Box(Left, Back, 94, 172, 65, 9, Wood);
            Furniture = nullptr;
            for (double Level : { 22.0, 69.0, 116.0 })
            {
                Box(Right, Back, Level, 155, 48, 8, Steel);
                Box(Right - 35.0, Back, Level + 16, 45, 35, 29, Wood);
                Box(Right + 38.0, Back, Level + 12, 38, 35, 23, Concrete);
            }
            Box(Right - 74.0, Back, 63, 6, 48, 127, Steel);
            Box(Right + 74.0, Back, 63, 6, 48, 127, Steel);
            Body(0, Back - 14, FVector(75, 58, 65), 17.0f);
            Box(0, Back - 14, 33, 75, 58, 65, Wood);
            Obstacle(Right, Back, 155, 48, 127);
        }
        else if (bPublic)
        {
            for (double X : { Left, Right })
            {
                Body(X, Back, FVector(138, 64, 77), 42.0f);
                Box(X, Back, 73, 138, 64, 8, Wood);
                Box(X - 58.0, Back, 35, 12, 60, 70, Steel);
                Box(X + 58.0, Back, 35, 12, 60, 70, Steel);
                Box(X + 16.0, Back - 14.0, 94, 41, 5, 29, Fabric);
                Body(X, Back + 69, FVector(44, 44, 76), 9.0f);
                Box(X, Back + 64, 44, 44, 44, 8, Fabric);
                Box(X, Back + 84, 67, 44, 6, 55, Fabric);
                Box(X, Back + 64, 20, 8, 8, 40, Steel);
            }
            Body(0, CabinetY, FVector(66, 34, 95), 45.0f);
            Box(0, CabinetY, 48, 66, 34, 95, Steel);
        }
        else
        {
            Body(Left, Back, FVector(154, 60, 82), 49.0f);
            Box(Left, Back, 27, 149, 58, 51, Fabric);
            Box(Left, Back - 26.0, 56, 149, 13, 61, Fabric);
            Box(Left - 71.0, Back, 43, 13, 62, 33, Fabric);
            Box(Left + 71.0, Back, 43, 13, 62, 33, Fabric);
            Furniture = nullptr;
            Box(Left, Back + 78, 4, 182, 91, 2, Linen);
            Body(Left, Back + 79, FVector(83, 44, 35), 11.0f);
            Box(Left, Back + 79, 32, 83, 44, 7, Wood);
            Box(Left - 35.0, Back + 79, 15, 7, 37, 29, Wood);
            Box(Left + 35.0, Back + 79, 15, 7, 37, 29, Wood);
            Body(Right, Back + 24, FVector(107, 160, 55), 52.0f);
            Box(Right, Back + 24, 21, 107, 160, 38, Wood);
            Box(Right, Back + 24, 47, 105, 154, 16, Linen);
            Box(Right, Back - 30.0, 58, 80, 31, 8, Concrete);
            Box(Right, Back + 64, 58, 100, 65, 4, Fabric);
            Body(0, CabinetY, FVector(106, 34, 92), 31.0f);
            Box(0, CabinetY, 44, 106, 34, 88, Wood);
            Box(0, CabinetY, 90, 110, 38, 5, Concrete);
        }
    };
    Furnish(GroundFloorHeight, false);
    if (UpperFloorHeight > 0.0)
    {
        Furnish(UpperFloorHeight, true);
    }
}

void ARTSMasonryBuilding::UpdateInteriorSupport(const FRTSBlast& Cause)
{
    if (UpperFloor.IsEmpty())
    {
        return;
    }
    TArray<int32, TInlineAllocator<48>> Frontier;
    TArray<int32, TInlineAllocator<48>> Distance;
    Distance.Init(INDEX_NONE, UpperFloor.Num());
    const auto Overlap = [](double A, double B, double C, double D)
    {
        return FMath::Min(B, D) - FMath::Max(A, C);
    };
    for (const FWallSupport& Support : WallSupports)
    {
        const bool bAcrossX = FMath::Abs(Support.Outward.Y) > 0.5;
        const bool bPositive = bAcrossX ? Support.Outward.Y > 0.0 : Support.Outward.X > 0.0;
        const FBox& Bounds = Support.LocalBounds;
        const double InnerEdge = bAcrossX ? (bPositive ? Bounds.Min.Y : Bounds.Max.Y) :
            (bPositive ? Bounds.Min.X : Bounds.Max.X);
        const double Start = bAcrossX ? Bounds.Min.X : Bounds.Min.Y;
        const int32 Columns = Support.SupportedColumns.Num();
        const double Width = (bAcrossX ? Bounds.Max.X - Bounds.Min.X : Bounds.Max.Y - Bounds.Min.Y) / Columns;
        const int32 Rows = Panels[Support.FirstPanelIndex].WallRows;
        const int32 BearingRows = FMath::Clamp(FMath::CeilToInt((UpperFloorHeight - DeckThickness) * Rows /
            Bounds.GetSize().Z), 1, Rows);
        for (int32 Column = 0; Column < Columns; ++Column)
        {
            bool bGrounded = true;
            for (int32 Row = 0; Row < BearingRows; ++Row)
            {
                const FWallPanel& Panel = Panels[Support.FirstPanelIndex + Row * Columns + Column];
                bGrounded &= !Panel.bSupportLost && !Panel.bQueuedToFall;
            }
            if (!bGrounded)
            {
                continue;
            }
            for (int32 Index = 0; Index < UpperFloor.Num(); ++Index)
            {
                const FInteriorDeckSection& Deck = UpperFloor[Index];
                const FBox2D& Footprint = Deck.Footprint;
                const FVector2D Edge = bPositive ? Footprint.Max : Footprint.Min;
                const double AlongMin = bAcrossX ? Footprint.Min.X : Footprint.Min.Y;
                const double AlongMax = bAcrossX ? Footprint.Max.X : Footprint.Max.Y;
                if (Deck.bHeld && Distance[Index] == INDEX_NONE &&
                    FMath::Abs((bAcrossX ? Edge.Y : Edge.X) - InnerEdge) < 9.0 &&
                    Overlap(AlongMin, AlongMax, Start + Column * Width, Start + (Column + 1) * Width) > 14.0)
                {
                    Distance[Index] = 0;
                    Frontier.Add(Index);
                }
            }
        }
    }
    for (int32 Entry = 0; Entry < Frontier.Num(); ++Entry)
    {
        const int32 Index = Frontier[Entry];
        if (Distance[Index] >= 2)
        {
            continue;
        }
        const FBox2D& A = UpperFloor[Index].Footprint;
        for (int32 Neighbor = 0; Neighbor < UpperFloor.Num(); ++Neighbor)
        {
            if (!UpperFloor[Neighbor].bHeld || Distance[Neighbor] != INDEX_NONE)
            {
                continue;
            }
            const FBox2D& B = UpperFloor[Neighbor].Footprint;
            const double IntersectX = Overlap(A.Min.X, A.Max.X, B.Min.X, B.Max.X);
            const double IntersectY = Overlap(A.Min.Y, A.Max.Y, B.Min.Y, B.Max.Y);
            if ((FMath::IsNearlyZero(IntersectX, 0.1) && IntersectY > 14.0) ||
                (FMath::IsNearlyZero(IntersectY, 0.1) && IntersectX > 14.0))
            {
                Distance[Neighbor] = Distance[Index] + 1;
                Frontier.Add(Neighbor);
            }
        }
    }
    for (int32 Index = 0; Index < UpperFloor.Num(); ++Index)
    {
        if (UpperFloor[Index].bHeld && Distance[Index] == INDEX_NONE)
        {
            DropDeckSection(UpperFloor[Index], Cause);
        }
    }
}

void ARTSMasonryBuilding::DropDeckSection(FInteriorDeckSection& Section, const FRTSBlast& Cause)
{
    Section.bHeld = false;
    if (UStaticMeshComponent* Mesh = Section.Mesh.Get())
    {
        Mesh->SetMaterial(0, FloorMaterial);
        QueueInteriorSection(*Mesh, Cause);
        // The intact slabs overlap slightly to keep the walking surface closed. Clear the adjoining slabs and wall on release.
        Mesh->SetWorldScale3D(Mesh->GetComponentScale() * FVector(0.94, 0.94, 1.0));
        UpperFurniture.RemoveAll([&](const TWeakObjectPtr<UStaticMeshComponent>& Entry)
        {
            UStaticMeshComponent* Item = Entry.Get();
            if (!Item)
            {
                return true;
            }
            UPrimitiveComponent* Parent = Cast<UPrimitiveComponent>(Item->GetAttachParent());
            const bool bOnSlab = Parent && (Parent == Mesh || (Parent->IsSimulatingPhysics() &&
                Section.Footprint.IsInside(FVector2D(Parent->GetComponentLocation() - GetActorLocation()))));
            if (bOnSlab)
            {
                Item->SetVisibility(true);
                if (Parent->IsSimulatingPhysics())
                {
                    Parent->ComponentTags.Remove(TEXT("RTSUpperFurniture"));
                    Parent->WakeAllRigidBodies();
                }
            }
            return bOnSlab;
        });
    }
    if (Section.Footprint.IsInside(StairLanding))
    {
        DropStaircase(Cause);
    }
}

bool ARTSMasonryBuilding::CanFireReach(const UPrimitiveComponent& Source, const UPrimitiveComponent& Target) const
{
    const FVector From = Source.Bounds.Origin + FVector(0, 0, Source.Bounds.BoxExtent.Z * 0.35);
    const FVector To = Target.Bounds.GetBox().GetClosestPointTo(From);
    if (FVector::DistSquared(From, To) > FMath::Square(165.0))
    {
        return false;
    }
    FCollisionQueryParams Query;
    Query.AddIgnoredComponent(&Source);
    Query.AddIgnoredComponent(&Target);
    if (StairRamp.IsValid() && (Source.ComponentHasTag(TEXT("RTSInteriorStairPiece")) ||
        Target.ComponentHasTag(TEXT("RTSInteriorStairPiece"))))
    {
        Query.AddIgnoredComponent(StairRamp.Get());
    }
    FHitResult Hit;
    return !GetWorld()->LineTraceSingleByObjectType(Hit, From, To, FCollisionObjectQueryParams(ECC_WorldStatic), Query);
}

void ARTSMasonryBuilding::CollapseBurnedInterior(UPrimitiveComponent& Piece)
{
    if (Piece.ComponentHasTag(TEXT("RTSInteriorStairPiece")) && StairRamp.IsValid())
    {
        DropStaircase(FRTSBlast{Piece.GetComponentLocation()}, false);
        const ARTSGameMode* GameMode = GetWorld()->GetAuthGameMode<ARTSGameMode>();
        if (ARTSDestructionManager* Manager = GameMode ? GameMode->GetDestructionManager() : nullptr)
        {
            Manager->QueueStructuralCollapse(*this);
        }
    }
    PendingInteriorSections.RemoveAll([&Piece](const FFallingInteriorSection& Section)
    {
        return Section.Mesh.Get() == &Piece;
    });
    BurnableInteriors.RemoveSingleSwap(&Piece);
    const TArray<TObjectPtr<USceneComponent>> VisualParts = Piece.GetAttachChildren();
    for (USceneComponent* Child : VisualParts)
    {
        Child->DestroyComponent();
    }
    Piece.DestroyComponent();
}

void ARTSMasonryBuilding::DropStaircase(const FRTSBlast& Cause, bool bIgnite)
{
    if (ANavLinkProxy* Proxy = StairLink.Get())
    {
        Proxy->Destroy();
    }
    if (UBoxComponent* Ramp = StairRamp.Get())
    {
        Ramp->DestroyComponent();
    }
    StairRamp.Reset();
    StairLink.Reset();
    for (const TWeakObjectPtr<UStaticMeshComponent>& Piece : StairPieces)
    {
        if (UStaticMeshComponent* Mesh = Piece.Get())
        {
            QueueInteriorSection(*Mesh, Cause);
            if (bIgnite && FVector::DistSquared(Mesh->GetComponentLocation(), Cause.Origin) < FMath::Square(155.0 * Cause.GetRadiusScale()))
            {
                const ARTSGameMode* GameMode = GetWorld()->GetAuthGameMode<ARTSGameMode>();
                if (ARTSDestructionEffects* Effects = GameMode ? GameMode->GetDestructionEffects() : nullptr)
                {
                    Effects->IgniteFurniture(*Mesh);
                }
            }
        }
    }
    StairPieces.Reset();
}

void ARTSMasonryBuilding::QueueInteriorSection(UStaticMeshComponent& Mesh, const FRTSBlast& Cause)
{
    Mesh.ComponentTags.Remove(TEXT("RTSMoveSurface"));
    Mesh.SetCanEverAffectNavigation(false);
    Mesh.SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh.SetVisibility(true);
    Mesh.SetCastShadow(true);
    FVector Velocity = (Cause.GetDebrisVelocity(Mesh.GetComponentLocation()) * 0.17).GetClampedToMaxSize(85.0);
    Velocity.Z = FMath::Min(Velocity.Z, -40.0);
    PendingInteriorSections.Add({ &Mesh, Velocity });
}

int32 ARTSMasonryBuilding::GetInteriorFloor(const FVector& Feet) const
{
    if (!InteriorBounds.IsValid)
    {
        return INDEX_NONE;
    }
    if (!InteriorBounds.ExpandBy(FVector(2, 2, 12)).IsInsideOrOn(Feet))
    {
        return FMath::Abs(Feet.Z - GetActorLocation().Z) <= 23.0 &&
            EntranceMarkers.ContainsByPredicate([&Feet](const FVector& Marker)
            {
                return FVector::DistSquared2D(Feet, Marker) <= FMath::Square(51.0);
            }) ? 0 : INDEX_NONE;
    }
    return UpperFloorHeight > 0.0 && Feet.Z >= GetActorLocation().Z + UpperFloorHeight - 18.0 ? 1 : 0;
}

void ARTSMasonryBuilding::SetRoofCutaway(UStaticMeshComponent& Roof, bool bCutaway)
{
    const bool bGhost = bCutaway && CutawayMaterial;
    Roof.SetMaterial(0, bGhost ? CutawayMaterial.Get() : RoofMaterial.Get());
    if (Roof.GetNumMaterials() > 1)
    {
        Roof.SetMaterial(1, bGhost ? CutawayMaterial.Get() : RoofEdgeMaterial.Get());
    }
    Roof.SetVisibility(!bCutaway || bGhost);
    Roof.SetCastShadow(!bCutaway);
    for (USceneComponent* Child : Roof.GetAttachChildren())
    {
        Child->SetVisibility(!bCutaway, true);
    }
}

void ARTSMasonryBuilding::SetCutawayFloor(int32 Floor)
{
    if (CutawayFloor == Floor)
    {
        return;
    }
    CutawayFloor = Floor;
    const bool bInside = Floor != INDEX_NONE;
    const bool bGhost = bInside && CutawayMaterial;
    Bricks->SetMaterial(0, bGhost ? CutawayMaterial.Get() : FacadeMaterial.Get());
    Bricks->SetVisibility(!bInside || bGhost);
    Bricks->SetCastShadow(!bInside);

    for (const FRoofSection& Section : RoofSections)
    {
        if (UStaticMeshComponent* Roof = Section.Mesh.Get(); Roof && Section.bHeld)
        {
            SetRoofCutaway(*Roof, bInside);
        }
    }
    for (const FInteriorDeckSection& Piece : UpperFloor)
    {
        if (UStaticMeshComponent* Deck = Piece.Mesh.Get(); Deck && Piece.bHeld)
        {
            Deck->SetMaterial(0, Floor == 0 && bGhost ? CutawayMaterial.Get() : FloorMaterial.Get());
            Deck->SetVisibility(Floor != 0 || bGhost);
            Deck->SetCastShadow(Floor != 0);
        }
    }
    for (const TWeakObjectPtr<UStaticMeshComponent>& Piece : UpperFurniture)
    {
        if (UStaticMeshComponent* Item = Piece.Get())
        {
            Item->SetVisibility(Floor != 0);
        }
    }
}

bool ARTSMasonryBuilding::IsCutawayHit(const FHitResult& Hit, bool bMoveOrder) const
{
    if (CutawayFloor == INDEX_NONE)
    {
        return false;
    }
    const UPrimitiveComponent* Component = Hit.GetComponent();
    if (IsHeldRoofSection(Component) || (CutawayFloor == 0 && Component &&
        (Component->ComponentHasTag(TEXT("RTSUpperFurniture")) ||
            UpperFloor.ContainsByPredicate([Component](const FInteriorDeckSection& Deck)
        {
            return Deck.bHeld && Deck.Mesh.Get() == Component;
        }))))
    {
        return true;
    }
    return GetWallPanelIndex(Component) != INDEX_NONE || (bMoveOrder && Component &&
        (Component->ComponentHasTag(TEXT("RTSPhysicsFurniture")) || Component->ComponentHasTag(TEXT("RTSInteriorObstacle"))));
}
