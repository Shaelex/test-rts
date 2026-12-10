#include "RTSMasonryBuilding.h"

#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr float WallThickness = 38.0f;
    constexpr float PanelWidth = 175.0f;
    constexpr float PanelHeight = 115.0f;
    constexpr float BrickGap = 2.5f;
    constexpr double LocalDamageRadius = 103.0;
    constexpr double BrickRadiusVariation = 31.0;
    constexpr int32 MaxBricksPerHit = 8;
    constexpr int32 BrickColumns = 3;
    constexpr int32 BrickRows = 4;
    constexpr double RoofTileSize = 125.0;
    constexpr int32 RoofSubdivisions = 2;
    constexpr double RoofTileThickness = 16.0;
    constexpr int32 MaxRoofSupportSteps = 2 * RoofSubdivisions;

    template <typename Allocator>
    void SubtractOpening(TArray<FBox2D, Allocator>& Pieces, const FBox2D& Opening)
    {
        for (int32 Index = Pieces.Num() - 1; Index >= 0; --Index)
        {
            const FBox2D Brick = Pieces[Index];
            const FVector2D Min(FMath::Max(Brick.Min.X, Opening.Min.X), FMath::Max(Brick.Min.Y, Opening.Min.Y));
            const FVector2D Max(FMath::Min(Brick.Max.X, Opening.Max.X), FMath::Min(Brick.Max.Y, Opening.Max.Y));
            if (Max.X <= Min.X || Max.Y <= Min.Y)
            {
                continue;
            }
            Pieces.RemoveAtSwap(Index, 1, EAllowShrinking::No);
            const auto Add = [&](double Left, double Bottom, double Right, double Top)
            {
                if (Right - Left > 2.0 && Top - Bottom > 2.0)
                {
                    Pieces.Emplace(FVector2D(Left, Bottom), FVector2D(Right, Top));
                }
            };
            Add(Brick.Min.X, Brick.Min.Y, Min.X, Brick.Max.Y);
            Add(Max.X, Brick.Min.Y, Brick.Max.X, Brick.Max.Y);
            Add(Min.X, Brick.Min.Y, Max.X, Min.Y);
            Add(Min.X, Max.Y, Max.X, Brick.Max.Y);
        }
    }
}

ARTSMasonryBuilding::ARTSMasonryBuilding()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Foundation")));
    GetRootComponent()->SetMobility(EComponentMobility::Static);
    Bricks = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Bricks"));
    Bricks->SetupAttachment(GetRootComponent());
    Bricks->SetMobility(EComponentMobility::Static);
    Bricks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Bricks->SetCanEverAffectNavigation(false);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    Bricks->SetStaticMesh(Cube.Object);

    WallFootings = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("WallFootings"));
    EmbeddedMasonry = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("EmbeddedMasonry"));
    for (UInstancedStaticMeshComponent* Detail : {WallFootings.Get(), EmbeddedMasonry.Get()})
    {
        Detail->SetupAttachment(GetRootComponent());
        Detail->SetMobility(EComponentMobility::Static);
        Detail->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Detail->SetCanEverAffectNavigation(false);
    }
    WallFootings->ComponentTags.Add(TEXT("RTSWallFooting"));

    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Concrete(
        TEXT("/Game/Art/CityPrototype/M_Concrete.M_Concrete"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Soil(
        TEXT("/Game/Art/CityPrototype/M_FlowerSoil.M_FlowerSoil"));
    WallFootings->SetMaterial(0, Concrete.Object);
    WallFootings->SetMaterial(1, Soil.Succeeded() ? Soil.Object : Concrete.Object);
}

void ARTSMasonryBuilding::BuildFromShell(AStaticMeshActor& Shell, UStaticMesh* FootingShape, UStaticMesh* RoofShape)
{
    UStaticMeshComponent* ShellMesh = Shell.GetStaticMeshComponent();
    const FBox Bounds = ShellMesh->Bounds.GetBox();
    const FVector Size = Bounds.GetSize();
    InteriorBounds = Bounds;
    FacadeMaterial = ShellMesh->GetMaterial(0);
    Bricks->SetMaterial(0, FacadeMaterial);
    WallFootings->SetStaticMesh(FootingShape);
    EmbeddedMasonry->SetStaticMesh(FootingShape);
    EmbeddedMasonry->SetMaterial(0, FacadeMaterial);
    EmbeddedMasonry->SetMaterial(1, WallFootings->GetMaterial(0));
    ShellMesh->SetVisibility(false);
    ShellMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    TArray<AActor*> Details;
    Shell.GetAttachedActors(Details);
    TArray<FBox> Openings;
    Details.RemoveAll([&](AActor* Detail)
    {
        const AStaticMeshActor* Marker = Cast<AStaticMeshActor>(Detail);
        UStaticMeshComponent* Mesh = Marker ? Marker->GetStaticMeshComponent() : nullptr;
        const UMaterialInterface* Material = Mesh ? Mesh->GetMaterial(0) : nullptr;
        if (!Mesh || (!Detail->ActorHasTag(TEXT("RTSMasonryOpening")) &&
            (!Material || Material->GetFName() != TEXT("M_Glass"))))
        {
            return false;
        }
        const FBox MarkerBounds = Mesh->Bounds.GetBox();
        Openings.Add(MarkerBounds.TransformBy(GetActorTransform().Inverse()));
        if (MarkerBounds.Min.Z <= Bounds.Min.Z + 8.0)
        {
            EntranceMarkers.Add(MarkerBounds.GetCenter());
        }
        Mesh->SetVisibility(false);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        return true;
    });

    BuildWall(FVector(0, (Size.Y - WallThickness) / 2, 0), Size.X, Size.Z, 0, Openings);
    BuildWall(FVector(0, -(Size.Y - WallThickness) / 2, 0), Size.X, Size.Z, 0, Openings);
    BuildWall(FVector((Size.X - WallThickness) / 2, 0, 0), Size.Y - 2 * WallThickness, Size.Z, 90, Openings);
    BuildWall(FVector(-(Size.X - WallThickness) / 2, 0, 0), Size.Y - 2 * WallThickness, Size.Z, 90, Openings);
    Bricks->AddInstances(BrickTransforms, false, false, false);
    RemovedBricks.Init(false, BrickTransforms.Num());
    for (int32 Index = 0; Index < Panels.Num(); ++Index)
    {
        if (Panels[Index].bHasOpening)
        {
            RefreshPanelCollision(Index);
        }
    }
    BuildInterior(Shell, Size);

    for (AActor* Detail : Details)
    {
        if (Detail->ActorHasTag(TEXT("RTSMasonryRoof")))
        {
            if (const AStaticMeshActor* Roof = Cast<AStaticMeshActor>(Detail))
            {
                BuildRoof(*Roof->GetStaticMeshComponent(), Shell, RoofShape);
            }
            continue;
        }

        int32 ClosestPanel = INDEX_NONE;
        double ClosestDistance = TNumericLimits<double>::Max();
        for (const TPair<const UPrimitiveComponent*, int32>& Panel : PanelIndices)
        {
            const double Distance = Panel.Key->Bounds.GetBox().ComputeSquaredDistanceToPoint(Detail->GetActorLocation());
            if (Distance < ClosestDistance)
            {
                ClosestDistance = Distance;
                ClosestPanel = Panel.Value;
            }
        }
        if (ClosestPanel != INDEX_NONE)
        {
            Panels[ClosestPanel].FacadeDetails.Add(Detail);
        }
    }
}

void ARTSMasonryBuilding::BuildWall(const FVector& Center, float Length, float Height, float Yaw,
    TConstArrayView<FBox> Openings)
{
    const int32 Columns = FMath::CeilToInt(Length / PanelWidth);
    const int32 Rows = FMath::CeilToInt(Height / PanelHeight);
    const int32 WallIndex = WallSupports.Add({ TBitArray<>(true, Columns), Columns, Panels.Num(), Center.GetSafeNormal2D() });
    const float Width = Length / Columns;
    const float SectionHeight = Height / Rows;
    const float BrickWidth = Width / BrickColumns;
    const float BrickHeight = SectionHeight / BrickRows;
    const FQuat Rotation = FRotator(0, Yaw, 0).Quaternion();
    const FVector WallMidpoint = Center + FVector(0, 0, Height / 2);
    const FVector WallExtent = FBox(-FVector(Length / 2, WallThickness / 2, Height / 2),
        FVector(Length / 2, WallThickness / 2, Height / 2)).TransformBy(FTransform(Rotation)).GetExtent();
    WallSupports[WallIndex].LocalBounds = FBox(WallMidpoint - WallExtent, WallMidpoint + WallExtent);
    TArray<FBox2D> Apertures;
    const FTransform ToWall = FTransform(Rotation, Center).Inverse();
    for (const FBox& Opening : Openings)
    {
        const FBox Local = Opening.TransformBy(ToWall);
        if (FMath::Abs(Local.GetCenter().Y) > WallThickness * 0.5 + 15.0 ||
            Local.GetExtent().Y >= Local.GetExtent().X)
        {
            continue;
        }
        const bool bDoor = Local.Min.Z <= 8.0;
        const double X = Local.GetCenter().X;
        const double HalfWidth = bDoor ? FMath::Max(55.0, Local.GetExtent().X) : Local.GetExtent().X;
        Apertures.Emplace(FVector2D(X - HalfWidth, bDoor ? 0.0 : Local.Min.Z),
            FVector2D(X + HalfWidth, bDoor ? FMath::Max(210.0, Local.Max.Z) : Local.Max.Z));
    }

    for (int32 Row = 0; Row < Rows; ++Row)
    {
        for (int32 Column = 0; Column < Columns; ++Column)
        {
            const float StartX = Column * Width - Length / 2;
            const float StartZ = Row * SectionHeight;
            const FVector PanelCenter = Center + Rotation.RotateVector(FVector(
                StartX + Width / 2, 0, StartZ + SectionHeight / 2));
            const int32 PanelIndex = Panels.AddDefaulted();
            FWallPanel& Panel = Panels[PanelIndex];
            Panel.Center = PanelCenter;
            Panel.FirstBrick = BrickTransforms.Num();
            Panel.WallIndex = WallIndex;
            Panel.Column = Column;
            Panel.Row = Row;
            Panel.WallRows = Rows;
            const FBox2D PanelBounds(FVector2D(StartX, StartZ), FVector2D(StartX + Width, StartZ + SectionHeight));
            Panel.bHasOpening = Apertures.ContainsByPredicate([&PanelBounds](const FBox2D& Opening)
            {
                return PanelBounds.Intersect(Opening);
            });
            if (!Panel.bHasOpening)
            {
                UBoxComponent* Collision = AddCollisionBox(FTransform(Rotation, PanelCenter),
                    FVector(Width / 2, WallThickness / 2, SectionHeight / 2), true);
                PanelIndices.Add(Collision, PanelIndex);
                Panel.Colliders.Add(Collision);
            }
            for (int32 BrickRow = 0; BrickRow < BrickRows; ++BrickRow)
            {
                const float Shift = BrickRow % 2 == 0 ? 0.0f : BrickWidth / 2;
                for (int32 BrickColumn = 0; BrickColumn < BrickColumns + (Shift > 0.0f); ++BrickColumn)
                {
                    const float Left = FMath::Max(BrickColumn * BrickWidth - Shift, 0.0f);
                    const float Right = FMath::Min((BrickColumn + 1) * BrickWidth - Shift, Width);
                    const double Bottom = StartZ + BrickRow * BrickHeight;
                    TArray<FBox2D, TInlineAllocator<4>> Pieces;
                    Pieces.Emplace(FVector2D(StartX + Left, Bottom), FVector2D(StartX + Right, Bottom + BrickHeight));
                    if (Panel.bHasOpening)
                    {
                        for (const FBox2D& Opening : Apertures)
                        {
                            SubtractOpening(Pieces, Opening);
                        }
                    }
                    for (const FBox2D& Piece : Pieces)
                    {
                        const FVector2D Mid = Piece.GetCenter();
                        const FVector2D Span = Piece.GetSize();
                        const FVector Position = Center + Rotation.RotateVector(FVector(Mid.X, 0, Mid.Y));
                        const FVector Scale(FMath::Max(1.0, Span.X - BrickGap) / 100.0, WallThickness / 100.0,
                            FMath::Max(1.0, Span.Y - BrickGap) / 100.0);
                        BrickTransforms.Emplace(Rotation, Position, Scale);
                        BrickCourses.Add(BrickRow);
                    }
                }
            }
            Panel.BrickCount = BrickTransforms.Num() - Panel.FirstBrick;
            Panel.RemainingBricks = Panel.BrickCount;
        }
    }
}

void ARTSMasonryBuilding::BuildRoof(UStaticMeshComponent& Source, const AStaticMeshActor& Shell, UStaticMesh* RoofShape)
{
    const bool bIndustrial = Shell.ActorHasTag(TEXT("RTSWorkshop"));
    const bool bPublic = Shell.ActorHasTag(TEXT("RTSOffice"));
    const auto Material = [&](const TCHAR* Name, UMaterialInterface* Fallback = nullptr)
    {
        const FString Path = FString::Printf(TEXT("/Game/Art/CityPrototype/M_%s.M_%s"), Name, Name);
        UMaterialInterface* Result = LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn);
        return Result ? Result : Fallback;
    };
    UMaterialInterface* Metal = Material(TEXT("Galvanized"), Source.GetMaterial(0));
    UMaterialInterface* Concrete = Material(TEXT("Concrete"), Source.GetMaterial(0));
    UMaterialInterface* DarkMetal = Material(TEXT("CastIron"), Metal);
    RoofMaterial = Material(bIndustrial ? TEXT("RoofRibbed") : bPublic ? TEXT("RoofMembrane") : TEXT("RoofFelt"),
        Source.GetMaterial(0));
    RoofEdgeMaterial = bIndustrial ? Metal : Material(TEXT("RoofConcreteEdge"), Concrete);
    const FBox RoofBounds = Source.Bounds.GetBox();
    const FVector RoofSize = RoofBounds.GetSize();
    RoofColumns = RoofSubdivisions * FMath::Max(1, FMath::CeilToInt(RoofSize.X / RoofTileSize));
    RoofRows = RoofSubdivisions * FMath::Max(1, FMath::CeilToInt(RoofSize.Y / RoofTileSize));
    const double Width = RoofSize.X / RoofColumns;
    const double Depth = RoofSize.Y / RoofRows;
    const double Angle = FMath::DegreesToRadians(bIndustrial ? 4.0 : 0.0);
    const double SlopeDepth = Depth / FMath::Cos(Angle);
    const double Thickness = bIndustrial ? 8.0 : RoofTileThickness;
    const FQuat Rotation(FVector::XAxisVector, Angle);
    const auto RoofTop = [&](double Y) { return RoofBounds.Min.Z + Thickness + (Y - RoofBounds.Min.Y) * FMath::Tan(Angle); };
    const auto AddDetail = [&](UStaticMeshComponent& Parent, const FVector& Position, const FVector& Size,
        UMaterialInterface* Finish, bool bFollowSlope = false)
    {
        UStaticMeshComponent* Detail = AddInteriorBox(Position - GetActorLocation(), Size, Finish, false, &Parent);
        Detail->SetWorldScale3D(Size / 100.0);
        Detail->SetWorldRotation(bFollowSlope ? Rotation : FQuat::Identity);
        return Detail;
    };
    RoofSections.Reserve(RoofColumns * RoofRows);
    for (int32 Row = 0; Row < RoofRows; ++Row)
    {
        for (int32 Column = 0; Column < RoofColumns; ++Column)
        {
            const double X = RoofBounds.Min.X + (Column + 0.5) * Width;
            const double Y = RoofBounds.Min.Y + (Row + 0.5) * Depth;
            const FVector Center = FVector(X, Y, RoofTop(Y)) - Rotation.GetUpVector() * Thickness * 0.5;
            UStaticMeshComponent* Section = NewObject<UStaticMeshComponent>(this);
            Section->SetupAttachment(GetRootComponent());
            Section->SetMobility(EComponentMobility::Movable);
            Section->SetStaticMesh(RoofShape ? RoofShape : Source.GetStaticMesh().Get());
            Section->SetMaterial(0, RoofMaterial);
            Section->SetMaterial(1, RoofEdgeMaterial);
            Section->SetRelativeLocation(Center - GetActorLocation());
            Section->SetRelativeRotation(Rotation);
            Section->SetRelativeScale3D(FVector(Width, SlopeDepth, Thickness) / 100.0);
            // UV zero is the section center. Store its location in the overall roof covering.
            Section->SetCustomPrimitiveDataVector4(0, FVector4((Column + 0.5) * Width, (Row + 0.5) * SlopeDepth,
                Width, SlopeDepth));
            Section->SetCollisionProfileName(TEXT("BlockAll"));
            Section->SetCanEverAffectNavigation(false);
            Section->SetGenerateOverlapEvents(false);
            Section->ComponentTags.Add(TEXT("RTSRoofSection"));
            if (bIndustrial)
            {
                Section->ComponentTags.Add(TEXT("RTSMetalRoof"));
            }
            Section->RegisterComponent();
            RoofIndices.Add(Section, RoofSections.Add({ Section }));

            if (bIndustrial)
            {
                AddDetail(*Section, Center - Rotation.GetUpVector() * (Thickness * 0.5 + 3.0),
                    FVector(Width, 6, 8), DarkMetal, true);
            }
            else if (bPublic && Column == RoofColumns / 2 + 1 && Row < RoofRows / 2)
            {
                AddDetail(*Section, FVector(X, Y, RoofTop(Y) + 1), FVector(52, Depth - 8, 2), DarkMetal);
            }
            for (int32 Side : {-1, 1})
            {
                if (Row == (Side < 0 ? 0 : RoofRows - 1))
                {
                    const double EdgeY = Y + Side * (Depth * 0.5 - 8.0);
                    if (bIndustrial)
                    {
                        const double Flashing = Side < 0 ? 16.0 : RoofSize.Y * FMath::Tan(Angle) + 10.0;
                        AddDetail(*Section, FVector(X, EdgeY + Side * 8.0, RoofTop(EdgeY) - Flashing * 0.5),
                            FVector(Width, Side < 0 ? 18.0 : 9.0, Flashing), Metal);
                    }
                    else
                    {
                        AddDetail(*Section, FVector(X, EdgeY, RoofTop(EdgeY) + 16), FVector(Width, 16, 36), FacadeMaterial);
                        AddDetail(*Section, FVector(X, EdgeY, RoofTop(EdgeY) + 35), FVector(Width, 23, 4), Metal);
                    }
                }
                if (Column == (Side < 0 ? 0 : RoofColumns - 1))
                {
                    const double EdgeX = X + Side * (Width * 0.5 - 8.0);
                    if (bIndustrial)
                    {
                        const double Flashing = (Y - RoofBounds.Min.Y) * FMath::Tan(Angle) + 8.0;
                        AddDetail(*Section, FVector(EdgeX + Side * 8.0, Y, RoofTop(Y) - Flashing * 0.5),
                            FVector(9, SlopeDepth, Flashing), Metal, true);
                    }
                    else
                    {
                        const double TrimAtStart = Row == 0 ? 20.0 : 0.0;
                        const double TrimAtEnd = Row == RoofRows - 1 ? 20.0 : 0.0;
                        const double SideY = Y + (TrimAtStart - TrimAtEnd) * 0.5;
                        const double SideDepth = Depth - TrimAtStart - TrimAtEnd;
                        AddDetail(*Section, FVector(EdgeX, SideY, RoofTop(Y) + 16), FVector(16, SideDepth, 36), FacadeMaterial);
                        AddDetail(*Section, FVector(EdgeX, SideY, RoofTop(Y) + 35), FVector(23, SideDepth, 4), Metal);
                    }
                }
            }

            if (Row == RoofRows / 2 && Column == RoofColumns / 2 + 1)
            {
                const double Z = RoofTop(Y);
                if (bIndustrial)
                {
                    AddDetail(*Section, FVector(X, Y, Z + 10), FVector(67, 94, 20), Metal, true);
                    AddDetail(*Section, FVector(X, Y, Z + 22), FVector(58, 84, 5), Material(TEXT("RoofSkylight"), Metal), true);
                }
                else if (bPublic)
                {
                    AddDetail(*Section, FVector(X, Y, Z + 6), FVector(94, 68, 12), Concrete);
                    AddDetail(*Section, FVector(X, Y, Z + 30), FVector(83, 54, 38), Metal);
                    AddDetail(*Section, FVector(X - 19, Y, Z + 50), FVector(29, 32, 3), DarkMetal);
                    AddDetail(*Section, FVector(X + 19, Y, Z + 50), FVector(29, 32, 3), DarkMetal);
                }
                else
                {
                    AddDetail(*Section, FVector(X, Y, Z + 24), FVector(34, 30, 48), FacadeMaterial);
                    AddDetail(*Section, FVector(X, Y, Z + 49), FVector(43, 39, 5), Metal);
                }
            }
            if (!bIndustrial && Row == 1 && Column == 1)
            {
                AddDetail(*Section, FVector(X, Y, RoofTop(Y) + 1.4), FVector(20, 19, 2.7), DarkMetal);
            }
        }
    }

    const TArray<TObjectPtr<USceneComponent>> Fixtures = Source.GetAttachChildren();
    for (USceneComponent* Fixture : Fixtures)
    {
        if (Fixture->GetOwner()->ActorHasTag(TEXT("RTSLegacyRoofPlaceholder")))
        {
            Fixture->SetVisibility(false, true);
            continue;
        }
        const FVector PositionOnRoof = Fixture->GetComponentLocation() - RoofBounds.Min;
        const int32 Column = FMath::Clamp(FMath::FloorToInt(PositionOnRoof.X / Width), 0, RoofColumns - 1);
        const int32 Row = FMath::Clamp(FMath::FloorToInt(PositionOnRoof.Y / Depth), 0, RoofRows - 1);
        Fixture->SetMobility(EComponentMobility::Movable);
        Fixture->AttachToComponent(RoofSections[Row * RoofColumns + Column].Mesh.Get(),
            FAttachmentTransformRules::KeepWorldTransform);
        Fixture->AddWorldOffset(FVector(0, 0, RoofTop(Fixture->GetComponentLocation().Y) - RoofBounds.Max.Z));
    }
    Source.SetVisibility(false, false);
}

UBoxComponent* ARTSMasonryBuilding::AddCollisionBox(const FTransform& Transform, const FVector& Extent,
    bool bAffectsNavigation)
{
    UBoxComponent* Box = NewObject<UBoxComponent>(this);
    Box->SetupAttachment(GetRootComponent());
    Box->SetMobility(EComponentMobility::Static);
    Box->SetRelativeTransform(Transform);
    Box->InitBoxExtent(Extent);
    Box->SetCollisionProfileName(TEXT("BlockAll"));
    Box->SetGenerateOverlapEvents(false);
    Box->SetCanEverAffectNavigation(bAffectsNavigation);
    Box->RegisterComponent();
    return Box;
}

int32 ARTSMasonryBuilding::GetWallPanelIndex(const UPrimitiveComponent* Component) const
{
    const int32* Index = PanelIndices.Find(Component);
    return Index ? *Index : INDEX_NONE;
}

bool ARTSMasonryBuilding::DamageWallPanel(int32 PanelIndex, const FRTSBlast& Blast, TArray<FTransform>& BrokenBricks)
{
    const FWallPanel& Panel = Panels[PanelIndex];
    const FVector LocalImpact = GetActorTransform().InverseTransformPosition(Blast.Origin);
    const double RadiusScale = Blast.GetRadiusScale();
    TArray<TPair<double, int32>, TInlineAllocator<16>> Nearby;
    for (int32 Index = Panel.FirstBrick; Index < Panel.FirstBrick + Panel.BrickCount; ++Index)
    {
        const double Variation = static_cast<double>((Index * 13 + PanelIndex * 17) % 29) / 28.0;
        const double Radius = LocalDamageRadius * RadiusScale + (Variation - 0.5) * 2.0 * BrickRadiusVariation;
        const double Score = FVector::DistSquared(LocalImpact, BrickTransforms[Index].GetLocation()) / FMath::Square(Radius);
        if (!RemovedBricks[Index] && Score <= 1.0)
        {
            Nearby.Emplace(Score, Index);
        }
    }
    Nearby.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
    TArray<int32, TInlineAllocator<16>> Indices;
    const int32 BrickLimit = FMath::Min(Nearby.Num(), FMath::RoundToInt32(MaxBricksPerHit * RadiusScale));
    for (int32 Index = 0; Index < BrickLimit; ++Index)
    {
        Indices.Add(Nearby[Index].Value);
    }
    return RemoveBricks(PanelIndex, MakeArrayView(Indices), Blast, BrokenBricks);
}

bool ARTSMasonryBuilding::BreakPanel(int32 PanelIndex, const FRTSBlast& Cause, TArray<FTransform>& BrokenBricks)
{
    const FWallPanel& Panel = Panels[PanelIndex];
    TArray<int32, TInlineAllocator<16>> Indices;
    for (int32 Index = Panel.FirstBrick; Index < Panel.FirstBrick + Panel.BrickCount; ++Index)
    {
        if (!RemovedBricks[Index])
        {
            Indices.Add(Index);
        }
    }
    return RemoveBricks(PanelIndex, MakeArrayView(Indices), Cause, BrokenBricks);
}

bool ARTSMasonryBuilding::RemoveBricks(int32 PanelIndex, TConstArrayView<int32> Indices,
    const FRTSBlast& Cause, TArray<FTransform>& BrokenBricks)
{
    if (Indices.IsEmpty())
    {
        return false;
    }
    FWallPanel& Panel = Panels[PanelIndex];
    for (const int32 Index : Indices)
    {
        RemovedBricks[Index] = true;
        BrokenBricks.Add(BrickTransforms[Index] * GetActorTransform());
    }
    Panel.RemainingBricks -= Indices.Num();

    TArray<FTransform, TInlineAllocator<16>> HiddenTransforms;
    for (int32 Index = Panel.FirstBrick; Index < Panel.FirstBrick + Panel.BrickCount; ++Index)
    {
        FTransform& Instance = HiddenTransforms.Add_GetRef(BrickTransforms[Index]);
        if (RemovedBricks[Index])
        {
            Instance.SetScale3D(FVector::ZeroVector);
        }
    }

    Bricks->BatchUpdateInstancesTransforms(Panel.FirstBrick, MakeArrayView(HiddenTransforms), false, false, true);
    if (Panel.Row == 0)
    {
        RevealWallFootings(Panel, Indices);
    }
    RefreshPanelCollision(PanelIndex);
    if (!Panel.bSupportLost && (Panel.RemainingBricks * 3 <= Panel.BrickCount || HasBrokenCourse(Panel)))
    {
        Panel.bSupportLost = true;
        for (const TWeakObjectPtr<AActor>& Detail : Panel.FacadeDetails)
        {
            if (AActor* Actor = Detail.Get())
            {
                Actor->SetActorHiddenInGame(true);
            }
        }
        CheckWallSupport(Panel, Cause);
    }
    return true;
}

void ARTSMasonryBuilding::RevealWallFootings(const FWallPanel& Panel, TConstArrayView<int32> RemovedIndices)
{
    const FVector Outward = WallSupports[Panel.WallIndex].Outward;
    TArray<FTransform> FootingTransforms;
    TArray<FTransform> EmbeddedTransforms;
    for (const int32 Index : RemovedIndices)
    {
        if (BrickCourses[Index] != 0)
        {
            continue;
        }

        const FTransform& Brick = BrickTransforms[Index];
        const double Width = Brick.GetScale3D().X * 100.0;
        const FVector CourseCenter(Brick.GetLocation().X, Brick.GetLocation().Y, 0);
        const FVector Along = Brick.GetRotation().GetForwardVector();
        FRandomStream Shape(Index);
        const double Top = Shape.FRandRange(7.5, 14.5);
        const FQuat FootingRotation = Brick.GetRotation() * FQuat(FVector::UpVector, Index % 2 == 0 ? 0.0 : UE_DOUBLE_PI);
        FootingTransforms.Emplace(FootingRotation, CourseCenter + FVector(0, 0, (Top - 2.0) * 0.5),
            FVector(Width + BrickGap + 2.0, WallThickness + Shape.FRandRange(5.0, 14.0), Top + 2.0) / 100.0);

        // Leave a low brick stub on the footing and mortar chips just beyond its ragged edge.
        const FVector StubCenter = CourseCenter + Along * Shape.FRandRange(-0.2 * Width, 0.2 * Width) +
            Outward * Shape.FRandRange(-8.0, 10.0) + FVector(0, 0, Top);
        const FRotator StubRotation(Shape.FRandRange(-14.0, 14.0), Shape.FRandRange(-24.0, 24.0),
            Shape.FRandRange(-15.0, 15.0));
        EmbeddedTransforms.Emplace(Brick.GetRotation() * StubRotation.Quaternion(), StubCenter,
            FVector(FMath::Min(Width * 0.65, 24.0), Shape.FRandRange(9.0, 16.0), Shape.FRandRange(6.0, 13.0)) / 100.0);
        const FVector ChipCenter = CourseCenter + Along * Shape.FRandRange(-0.35 * Width, 0.35 * Width) +
            Outward * Shape.FRandRange(25.0, 43.0) + FVector(0, 0, Shape.FRandRange(1.0, 3.0));
        EmbeddedTransforms.Emplace(StubRotation.Quaternion(), ChipCenter,
            FVector(Shape.FRandRange(7.0, 14.0), Shape.FRandRange(4.0, 8.0), Shape.FRandRange(2.0, 4.0)) / 100.0);
    }
    if (!FootingTransforms.IsEmpty())
    {
        WallFootings->AddInstances(FootingTransforms, false, false, false);
        EmbeddedMasonry->AddInstances(EmbeddedTransforms, false, false, false);
    }
}

void ARTSMasonryBuilding::RefreshPanelCollision(int32 PanelIndex)
{
    FWallPanel& Panel = Panels[PanelIndex];
    for (const TWeakObjectPtr<UPrimitiveComponent>& Entry : Panel.Colliders)
    {
        if (UPrimitiveComponent* Collider = Entry.Get())
        {
            PanelIndices.Remove(Collider);
            Collider->DestroyComponent();
        }
    }
    Panel.Colliders.Reset();
    if (Panel.BrickCount == 0)
    {
        return;
    }

    const FQuat Rotation = BrickTransforms[Panel.FirstBrick].GetRotation();
    FBox RowSpan(ForceInit);
    const auto AddSpan = [&]()
    {
        if (RowSpan.IsValid)
        {
            UBoxComponent* Collision = AddCollisionBox(FTransform(Rotation, Rotation.RotateVector(RowSpan.GetCenter())),
                RowSpan.GetExtent(), true);
            Panel.Colliders.Add(Collision);
            PanelIndices.Add(Collision, PanelIndex);
            RowSpan.Init();
        }
    };

    for (int32 Index = Panel.FirstBrick; Index < Panel.FirstBrick + Panel.BrickCount; ++Index)
    {
        if (RemovedBricks[Index])
        {
            AddSpan();
            continue;
        }
        const FTransform& Brick = BrickTransforms[Index];
        const FVector Center = Rotation.UnrotateVector(Brick.GetLocation());
        const FVector Extent = Brick.GetScale3D() * 50.0 + FVector(BrickGap / 2.0, 0, BrickGap / 2.0);
        const FBox BrickBounds(Center - Extent, Center + Extent);
        if (RowSpan.IsValid && (!FMath::IsNearlyEqual(RowSpan.Min.Z, BrickBounds.Min.Z) ||
            !FMath::IsNearlyEqual(RowSpan.Max.Z, BrickBounds.Max.Z) ||
            RowSpan.Max.X + 0.1 < BrickBounds.Min.X || BrickBounds.Max.X + 0.1 < RowSpan.Min.X))
        {
            AddSpan();
        }
        RowSpan += BrickBounds;
    }
    AddSpan();
}

bool ARTSMasonryBuilding::HasBrokenCourse(const FWallPanel& Panel) const
{
    uint8 Course = BrickCourses[Panel.FirstBrick];
    bool bCourseIntact = false;
    for (int32 Index = Panel.FirstBrick; Index < Panel.FirstBrick + Panel.BrickCount; ++Index)
    {
        const uint8 BrickCourse = BrickCourses[Index];
        if (BrickCourse != Course)
        {
            if (!bCourseIntact)
            {
                return true;
            }
            Course = BrickCourse;
            bCourseIntact = false;
        }
        bCourseIntact |= !RemovedBricks[Index];
    }
    return !bCourseIntact;
}

void ARTSMasonryBuilding::CheckWallSupport(const FWallPanel& Panel, const FRTSBlast& Cause)
{
    FWallSupport& Support = WallSupports[Panel.WallIndex];
    Support.SupportedColumns[Panel.Column] = false;
    const int32 Columns = Support.SupportedColumns.Num();
    // Queue top to bottom so the section immediately above the opening falls first.
    for (int32 Row = Panel.WallRows - 1; Row > Panel.Row; --Row)
    {
        const int32 Above = Support.FirstPanelIndex + Row * Columns + Panel.Column;
        QueueUnsupportedPanel(Above, Cause);
    }

    if (Panel.Row == 0 && --Support.GroundPanelsRemaining * 4 <= Columns && !Support.bCollapsed)
    {
        Support.bCollapsed = true;
        for (int32 Index = 0; Index < Panels.Num(); ++Index)
        {
            const FWallPanel& Candidate = Panels[Index];
            const bool bReturnWall = FVector::DotProduct(WallSupports[Candidate.WallIndex].Outward, Support.Outward) == 0.0;
            const bool bNearLostSide = FVector::DotProduct(Candidate.Center, Support.Outward) > 100.0;
            if (Candidate.RemainingBricks > 0 && (Candidate.WallIndex == Panel.WallIndex ||
                (bReturnWall && bNearLostSide && Candidate.Row >= Candidate.WallRows / 2)))
            {
                QueueUnsupportedPanel(Index, Cause);
            }
        }
    }
    UpdateRoofSupport(Cause);
    UpdateInteriorSupport(Cause);
}

void ARTSMasonryBuilding::QueueUnsupportedPanel(int32 PanelIndex, const FRTSBlast& Cause)
{
    FWallPanel& Panel = Panels[PanelIndex];
    if (Panel.RemainingBricks > 0 && !Panel.bQueuedToFall)
    {
        Panel.bQueuedToFall = true;
        UnsupportedPanels.Add({ PanelIndex, Cause });
    }
}

bool ARTSMasonryBuilding::BreakUnsupportedPanel(TArray<FTransform>& BrokenBricks, FRTSBlast& Cause)
{
    while (!UnsupportedPanels.IsEmpty())
    {
        const FUnsupportedPanel Panel = UnsupportedPanels.Pop(EAllowShrinking::No);
        if (BreakPanel(Panel.Index, Panel.Cause, BrokenBricks))
        {
            Cause = Panel.Cause;
            return true;
        }
    }
    return false;
}

bool ARTSMasonryBuilding::IsHeldRoofSection(const UPrimitiveComponent* Component) const
{
    const int32* Index = RoofIndices.Find(Component);
    return Index && RoofSections[*Index].bHeld;
}

bool ARTSMasonryBuilding::IsHeldStructuralSection(const UPrimitiveComponent* Component) const
{
    return Component && (IsHeldRoofSection(Component) || Component == StairRamp.Get() ||
        UpperFloor.ContainsByPredicate([Component](const FInteriorDeckSection& Deck)
        {
            return Deck.bHeld && Deck.Mesh.Get() == Component;
        }));
}

bool ARTSMasonryBuilding::DamageStructuralSection(const UPrimitiveComponent* Component, const FRTSBlast& Blast)
{
    const int32* Index = RoofIndices.Find(Component);
    if (Index && RoofSections[*Index].bHeld)
    {
        QueueRoofSection(*Index, Blast, true);
        UpdateRoofSupport(Blast);
        return true;
    }
    if (Component && Component == StairRamp.Get())
    {
        DropStaircase(Blast);
        return true;
    }
    if (FInteriorDeckSection* Deck = UpperFloor.FindByPredicate([Component](const FInteriorDeckSection& Candidate)
        { return Candidate.bHeld && Candidate.Mesh.Get() == Component; }))
    {
        DropDeckSection(*Deck, Blast);
        UpdateInteriorSupport(Blast);
        return true;
    }
    return false;
}

bool ARTSMasonryBuilding::HasLocalRoofSupport(int32 Column, int32 Row) const
{
    const auto Supported = [this](int32 Wall, int32 Cell, int32 CellCount)
    {
        const TBitArray<>& Columns = WallSupports[Wall].SupportedColumns;
        return Columns[FMath::Min(Columns.Num() - 1, (2 * Cell + 1) * Columns.Num() / (2 * CellCount))];
    };
    return (Row == RoofRows - 1 && Supported(0, Column, RoofColumns)) ||
        (Row == 0 && Supported(1, Column, RoofColumns)) ||
        (Column == RoofColumns - 1 && Supported(2, Row, RoofRows)) ||
        (Column == 0 && Supported(3, Row, RoofRows));
}

void ARTSMasonryBuilding::UpdateRoofSupport(const FRTSBlast& Cause)
{
    if (RoofSections.IsEmpty())
    {
        return;
    }

    TArray<int32, TInlineAllocator<96>> Distance;
    Distance.Init(INDEX_NONE, RoofSections.Num());
    TArray<int32, TInlineAllocator<96>> Frontier;
    for (int32 Index = 0; Index < RoofSections.Num(); ++Index)
    {
        if (RoofSections[Index].bHeld && HasLocalRoofSupport(Index % RoofColumns, Index / RoofColumns))
        {
            Distance[Index] = 0;
            Frontier.Add(Index);
        }
    }
    for (int32 Entry = 0; Entry < Frontier.Num(); ++Entry)
    {
        const int32 Index = Frontier[Entry];
        if (Distance[Index] == MaxRoofSupportSteps)
        {
            continue;
        }
        const int32 Column = Index % RoofColumns;
        const int32 Neighbors[] = { Column > 0 ? Index - 1 : INDEX_NONE,
            Column + 1 < RoofColumns ? Index + 1 : INDEX_NONE, Index - RoofColumns, Index + RoofColumns };
        for (const int32 Neighbor : Neighbors)
        {
            if (RoofSections.IsValidIndex(Neighbor) && RoofSections[Neighbor].bHeld && Distance[Neighbor] == INDEX_NONE)
            {
                Distance[Neighbor] = Distance[Index] + 1;
                Frontier.Add(Neighbor);
            }
        }
    }
    for (int32 Index = 0; Index < RoofSections.Num(); ++Index)
    {
        if (RoofSections[Index].bHeld && Distance[Index] == INDEX_NONE)
        {
            QueueRoofSection(Index, Cause);
        }
    }
}

void ARTSMasonryBuilding::QueueRoofSection(int32 Index, const FRTSBlast& Cause, bool bDirectHit)
{
    FRoofSection& Section = RoofSections[Index];
    Section.bHeld = false;
    if (const UStaticMeshComponent* Mesh = Section.Mesh.Get())
    {
        Section.InitialVelocity = Cause.GetDebrisVelocity(Mesh->GetComponentLocation()) * (bDirectHit ? 0.28 : 0.07);
        Section.InitialVelocity = Section.InitialVelocity.GetClampedToMaxSize(bDirectHit ? 175.0 : 55.0);
        Section.InitialVelocity.Z = FMath::Min(Section.InitialVelocity.Z, bDirectHit ? 65.0 : 0.0);
    }
    PendingRoofSections.Add(Index);
}

UStaticMeshComponent* ARTSMasonryBuilding::ReleaseNextStructuralSection(FVector& InitialVelocity)
{
    UStaticMeshComponent* Mesh = nullptr;
    while (!PendingRoofSections.IsEmpty() && !Mesh)
    {
        FRoofSection& Section = RoofSections[PendingRoofSections[0]];
        PendingRoofSections.RemoveAt(0, EAllowShrinking::No);
        InitialVelocity = Section.InitialVelocity;
        Mesh = Section.Mesh.Get();
        if (Mesh)
        {
            Mesh->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
            Mesh->SetWorldScale3D(Mesh->GetComponentScale() * FVector(0.96, 0.96, 1.0));
            SetRoofCutaway(*Mesh, false);
        }
    }
    while (!PendingInteriorSections.IsEmpty() && !Mesh)
    {
        const FFallingInteriorSection Section = PendingInteriorSections.Pop(EAllowShrinking::No);
        Mesh = Section.Mesh.Get();
        InitialVelocity = Section.InitialVelocity;
        if (Mesh)
        {
            Mesh->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
        }
    }
    if (Mesh)
    {
        Mesh->SetCollisionObjectType(ECC_PhysicsBody);
        Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
        Mesh->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
        Mesh->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
        Mesh->SetCollisionResponseToChannel(RTSBrickCollisionChannel, ECR_Block);
    }
    return Mesh;
}

TOptional<FVector> ARTSMasonryBuilding::GetWallContact(int32 PanelIndex, const FVector& Origin) const
{
    TOptional<FVector> Contact;
    double Nearest = TNumericLimits<double>::Max();
    for (const TWeakObjectPtr<UPrimitiveComponent>& Collider : Panels[PanelIndex].Colliders)
    {
        if (const UPrimitiveComponent* Component = Collider.Get())
        {
            const FVector Point = Component->Bounds.GetBox().GetClosestPointTo(Origin);
            const double Distance = FVector::DistSquared(Point, Origin);
            if (Distance < Nearest)
            {
                Contact = Point;
                Nearest = Distance;
            }
        }
    }
    return Contact;
}

FBox ARTSMasonryBuilding::GetFacadeBounds(const UPrimitiveComponent* Component) const
{
    const int32 PanelIndex = GetWallPanelIndex(Component);
    return PanelIndex == INDEX_NONE ? Component->Bounds.GetBox() :
        WallSupports[Panels[PanelIndex].WallIndex].LocalBounds.TransformBy(GetActorTransform());
}

void ARTSMasonryBuilding::RefreshBrickRendering()
{
    Bricks->MarkRenderStateDirty();
}
