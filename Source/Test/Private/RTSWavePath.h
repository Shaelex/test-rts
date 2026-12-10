#pragma once

#include "RTSBlast.h"

class UWorld;

struct FRTSWavePath
{
    static constexpr double ProbeInterval = 0.055;
    static constexpr double BreachDelay = 0.08;
    static constexpr float BreachTransmission = 0.38f;
    static constexpr double MaxElapsed = FRTSBlast::WaveDuration + BreachDelay + ProbeInterval;

    double Distance = TNumericLimits<double>::Max();
    float Transmission = 0.0f;
    FVector Direction = FVector::ZeroVector;

    static FVector GetSource(const FRTSBlast& Blast);
    static bool Trace(const UWorld& World, const FVector& Start, const FVector& End, FHitResult& Hit);
    static FRTSWavePath Find(const UWorld& World, const FRTSBlast& Blast, const FVector& Target,
        bool bAllowDetour = true);
};
