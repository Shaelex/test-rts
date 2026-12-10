#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"

inline constexpr ECollisionChannel RTSBrickCollisionChannel = ECC_GameTraceChannel1;

struct FRTSBlast
{
    static constexpr double WaveDuration = 0.48;
    static constexpr double BaseWaveRadius = 430.0;

    FVector Origin = FVector::ZeroVector;
    FVector SurfaceNormal = FVector::UpVector;
    float Strength = 1.0f;
    uint32 EventId = 0;

    double GetRadiusScale() const { return FMath::Sqrt(static_cast<double>(Strength)); }
    double GetWaveRadius(double Elapsed) const
    {
        return BaseWaveRadius * GetRadiusScale() * FMath::Clamp(Elapsed / WaveDuration, 0.0, 1.0);
    }

    bool CrossesWavefront(const FVector& Position, double PreviousRadius, double Radius) const
    {
        const double DistanceSquared = FVector::DistSquared(Position, Origin);
        return DistanceSquared >= FMath::Square(PreviousRadius) && DistanceSquared <= FMath::Square(Radius);
    }

    FVector GetDebrisVelocity(const FVector& Position) const
    {
        const FVector Offset = Position - Origin;
        const double RadiusScale = GetRadiusScale();
        const double Distance = Offset.Size();
        const FVector Direction = Distance > UE_SMALL_NUMBER ? Offset / Distance :
            (SurfaceNormal.Z > 0.5 ? SurfaceNormal : -SurfaceNormal);
        const double Falloff = 1.0 - FMath::Clamp(Distance / (270.0 * RadiusScale), 0.0, 1.0);
        return Direction * (FMath::Lerp(180.0, 540.0, Falloff) * RadiusScale);
    }
};
