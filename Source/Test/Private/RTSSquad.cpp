#include "RTSSquad.h"

#include "Algo/Sort.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "RTSSoldier.h"

namespace
{
    constexpr double StandOff = 65.0;
    constexpr double SlotSpacing = 90.0;
    constexpr double FormationSpacing = 110.0;
    // Cover that the threat sees nearly end-on protects nobody.
    constexpr double MinFacing = 0.4;
}

void RTSSquad::CollectCovers(UWorld& World, TArray<TWeakObjectPtr<AActor>>& Covers)
{
    Covers.Reset();
    for (TActorIterator<AActor> Actor(&World); Actor; ++Actor)
    {
        if (Actor->ActorHasTag(TEXT("RTSCover")))
        {
            Covers.Add(*Actor);
        }
    }
}

void RTSSquad::FindCoverSpots(TConstArrayView<TWeakObjectPtr<AActor>> Covers, const FVector& Threat, TArray<FCoverSpot>& Spots)
{
    for (const TWeakObjectPtr<AActor>& Entry : Covers)
    {
        const AActor* Cover = Entry.Get();
        if (!Cover)
        {
            continue;
        }

        // The cover is treated as a box in its own frame, so walls and wrecks can stand at any angle.
        const FTransform Frame = Cover->GetActorTransform();
        const FBox Local = Cover->CalculateComponentsBoundingBoxInLocalSpace();
        const FVector Half = Local.GetExtent() * Frame.GetScale3D().GetAbs();
        const FVector Centre = Frame.TransformPosition(Local.GetCenter());
        const bool bLongX = Half.X >= Half.Y;
        const FVector Along = Frame.GetUnitAxis(bLongX ? EAxis::X : EAxis::Y);
        const FVector Across = Frame.GetUnitAxis(bLongX ? EAxis::Y : EAxis::X);
        const double HalfLength = bLongX ? Half.X : Half.Y;
        const double HalfThickness = bLongX ? Half.Y : Half.X;

        const double Facing = FVector::DotProduct(Across, (Threat - Centre).GetSafeNormal2D());
        if (FMath::Abs(Facing) < MinFacing)
        {
            continue;
        }

        const FVector Side = Facing > 0.0 ? -Across : Across;
        const FVector Middle = FVector(Centre.X, Centre.Y, Centre.Z - Half.Z) + Side * (HalfThickness + StandOff);
        Spots.Add({ Middle, Side });
        for (double Offset = SlotSpacing; Offset <= HalfLength - 25.0; Offset += SlotSpacing)
        {
            Spots.Add({ Middle + Along * Offset, Side });
            Spots.Add({ Middle - Along * Offset, Side });
        }
    }
}

bool RTSSquad::IsShielded(const FCoverSpot& Spot, const FVector& Threat)
{
    return FVector::DotProduct(Spot.Side, (Threat - Spot.Location).GetSafeNormal2D()) < -MinFacing;
}

bool RTSSquad::OrderMove(TConstArrayView<ARTSSoldier*> Soldiers, const FVector& GroundPoint)
{
    if (Soldiers.Num() == 1)
    {
        return Soldiers[0]->MoveToGroundPoint(GroundPoint);
    }

    FVector Centre = FVector::ZeroVector;
    for (const ARTSSoldier* Soldier : Soldiers)
    {
        Centre += Soldier->GetActorLocation();
    }
    FVector Forward = (GroundPoint - Centre / FMath::Max(Soldiers.Num(), 1)).GetSafeNormal2D();
    if (Forward.IsNearlyZero())
    {
        Forward = FVector::ForwardVector;
    }
    const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);

    // Keep the soldiers in the order they already stand in, so their paths do not cross.
    TArray<ARTSSoldier*> Line(Soldiers);
    Algo::Sort(Line, [&Right](const ARTSSoldier* A, const ARTSSoldier* B)
    {
        return FVector::DotProduct(A->GetActorLocation(), Right) < FVector::DotProduct(B->GetActorLocation(), Right);
    });

    bool bAnyMoved = false;
    for (int32 Index = 0; Index < Line.Num(); ++Index)
    {
        // A slot inside a wall is refused by the soldier; then try a column, then the point itself.
        const double Offset = (Index - (Line.Num() - 1) / 2.0) * FormationSpacing;
        bAnyMoved |= Line[Index]->MoveToGroundPoint(GroundPoint + Right * Offset) ||
            Line[Index]->MoveToGroundPoint(GroundPoint - Forward * (Index * FormationSpacing)) ||
            Line[Index]->MoveToGroundPoint(GroundPoint);
    }
    return bAnyMoved;
}
