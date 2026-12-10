#pragma once

#include "CoreMinimal.h"

class UStaticMesh;

namespace RTSConcreteFracture
{
    static constexpr int32 MinPieces = 3;
    static constexpr int32 MaxPieces = 10;

    struct FPiece
    {
        UStaticMesh* Mesh;
        FVector LocalCenter;
    };

    uint8 GetDamagePattern(uint8 Pattern, const FVector& LocalImpact, bool bDeep);
    UStaticMesh* BuildMesh(UObject& Owner, uint8 Pattern, bool bRoof = false, bool bBentMetal = false);
    TArray<FPiece, TInlineAllocator<MaxPieces>> SplitMesh(UObject& Owner, uint8 Pattern, const FVector& LocalImpact,
        int32 PieceCount, bool bBentMetal);
}
