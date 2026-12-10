#include "RTSWavePath.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "RTSMasonryBuilding.h"

FVector FRTSWavePath::GetSource(const FRTSBlast& Blast)
{
    return Blast.Origin + Blast.SurfaceNormal.GetSafeNormal() * 4.0;
}

bool FRTSWavePath::Trace(const UWorld& World, const FVector& Start, const FVector& End, FHitResult& Hit)
{
    return World.LineTraceSingleByObjectType(Hit, Start, End, FCollisionObjectQueryParams(ECC_WorldStatic));
}

FRTSWavePath FRTSWavePath::Find(const UWorld& World, const FRTSBlast& Blast, const FVector& Target,
    bool bAllowDetour)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(RTS_WavePath);
    const FVector Source = GetSource(Blast);
    const FVector Direction = (Target - Source).GetSafeNormal();
    const double Distance = FVector::Dist(Blast.Origin, Target);
    FHitResult Block;
    if (Distance < 6.0 || !Trace(World, Source, Target, Block) ||
        (!Block.bStartPenetrating && FVector::DistSquared(Block.ImpactPoint, Target) < FMath::Square(3.0)))
    {
        return { Distance, 1.0f, Direction };
    }

    const UPrimitiveComponent* Wall = Block.GetComponent();
    if (!bAllowDetour || !Wall || Block.bStartPenetrating || FMath::Abs(Block.ImpactNormal.Z) > 0.6)
    {
        return {};
    }

    // Test a short route around either edge of the first obstacle. Both legs must clear live geometry.
    const FVector Normal = Block.ImpactNormal.GetSafeNormal2D();
    const FVector Tangent = FVector::CrossProduct(FVector::UpVector, Normal);
    const FBox Bounds = Wall->Bounds.GetBox();
    const ARTSMasonryBuilding* Building = Cast<ARTSMasonryBuilding>(Wall->GetOwner());
    const FBox Facade = Building ? Building->GetFacadeBounds(Wall) : Bounds;
    constexpr double EdgeClearance = 14.0;
    FRTSWavePath Best;
    const FBox Spans[] = { Bounds, Facade };
    const int32 SpanCount = Facade == Bounds ? 1 : 2;
    for (int32 Index = 0; Index < SpanCount && Best.Transmission == 0.0f; ++Index)
    {
        const FBox& Span = Spans[Index];
        const double Width = FVector::DotProduct(Span.GetExtent(), Tangent.GetAbs());
        const double Thickness = FVector::DotProduct(Span.GetExtent(), Normal.GetAbs());
        for (double Side : { -1.0, 1.0 })
        {
            FVector Edge = Span.GetCenter() + Tangent * Side * (Width + EdgeClearance);
            Edge.Z = Block.ImpactPoint.Z;
            const FVector Entry = Edge + Normal * (Thickness + 4.0);
            const FVector Exit = Edge - Normal * (Thickness + 4.0);
            const double PathDistance = FVector::Dist(Source, Entry) + FVector::Dist(Entry, Exit) +
                FVector::Dist(Exit, Target) + 70.0;
            if (PathDistance >= Best.Distance || PathDistance > Blast.GetWaveRadius(FRTSBlast::WaveDuration))
            {
                continue;
            }
            FHitResult Hit;
            if (!Trace(World, Source, Entry, Hit) && !Trace(World, Entry, Exit, Hit) &&
                (!Trace(World, Exit, Target, Hit) || (!Hit.bStartPenetrating &&
                    FVector::DistSquared(Hit.ImpactPoint, Target) < FMath::Square(3.0))))
            {
                Best = { PathDistance, 0.24f, (Target - Exit).GetSafeNormal() };
            }
        }
    }
    return Best;
}
