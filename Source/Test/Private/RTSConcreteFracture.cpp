#include "RTSConcreteFracture.h"

#include "Engine/StaticMesh.h"
#include "MeshDescription.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"

namespace
{
    const FVector2D Corners[] = { {-50, -50}, {50, -50}, {50, 50}, {-50, 50} };
}

uint8 RTSConcreteFracture::GetDamagePattern(uint8 Pattern, const FVector& LocalImpact, bool bDeep)
{
    const int32 Corner = LocalImpact.Y < 0.0 ? (LocalImpact.X < 0.0 ? 0 : 1) : (LocalImpact.X < 0.0 ? 3 : 2);
    const int32 Offset = Corner * 2;
    const int32 Previous = (Pattern >> Offset) & 3;
    const int32 Damage = FMath::Min(2, FMath::Max(Previous + 1, bDeep ? 2 : 1));
    return static_cast<uint8>((Pattern & ~(3 << Offset)) | (Damage << Offset));
}

namespace
{
    using FOutline = TArray<FVector2D, TInlineAllocator<12>>;
    using FEdgeFlags = TArray<bool, TInlineAllocator<12>>;

    void BuildOutline(uint8 Pattern, FOutline& Outline, FEdgeFlags& CutEdge)
    {
        for (int32 Index = 0; Index < 4; ++Index)
        {
            const FVector2D Corner = Corners[Index];
            const int32 Damage = (Pattern >> (Index * 2)) & 3;
            if (Damage == 0)
            {
                Outline.Add(Corner);
                CutEdge.Add(false);
                continue;
            }
            const double Cut = Damage == 1 ? 17.0 : 37.0;
            const FVector2D Previous = Corners[(Index + 3) % 4];
            const FVector2D Next = Corners[(Index + 1) % 4];
            const FVector2D Start = FMath::Lerp(Corner, Previous, Cut / 100.0);
            const FVector2D End = FMath::Lerp(Corner, Next, Cut * (Index % 2 ? 0.73 : 1.16) / 100.0);
            Outline.Add(Start);
            Outline.Add(FMath::Lerp((Start + End) * 0.5, Corner, Index % 2 ? -0.16 : -0.31));
            Outline.Add(End);
            CutEdge.Add(true);
            CutEdge.Add(true);
            CutEdge.Add(false);
        }
    }

    UStaticMesh* BuildPrism(UObject& Owner, const FOutline& Outline, const FEdgeFlags& CutEdge, int32 ProxyBands,
        bool bRoof, bool bBentMetal)
    {
        FMeshDescription Description;
        FStaticMeshAttributes Attributes(Description);
        Attributes.Register();
        Attributes.GetVertexInstanceUVs().SetNumChannels(bRoof ? 2 : 1);
        FPolygonGroupID Surface = Description.CreatePolygonGroup();
        FPolygonGroupID Fracture = Description.CreatePolygonGroup();
        Attributes.GetPolygonGroupMaterialSlotNames()[Surface] = TEXT("Concrete");
        Attributes.GetPolygonGroupMaterialSlotNames()[Fracture] = TEXT("Fracture");

        TArray<FVertexID, TInlineAllocator<26>> Vertices;
        TArray<FVector3f, TInlineAllocator<26>> Positions;
        const auto AddVertex = [&](const FVector3f& Position)
        {
            const FVertexID Vertex = Description.CreateVertex();
            Attributes.GetVertexPositions()[Vertex] = Position;
            Vertices.Add(Vertex);
            Positions.Add(Position);
        };
        for (float Height : { -50.0f, 50.0f })
        {
            for (int32 Index = 0; Index < Outline.Num(); ++Index)
            {
                const FVector2D Point = Outline[Index];
                const bool bFracture = CutEdge[Index] || CutEdge[(Index + Outline.Num() - 1) % Outline.Num()];
                const double Bevel = Height < 0.0f && bFracture ? 0.93 : 1.0;
                const double Bend = bBentMetal ? 26.0 * FMath::Sin(Point.X * 0.075 + Point.Y * 0.041) +
                    FMath::Abs(Point.Y) * 0.35 : 0.0;
                AddVertex(FVector3f(Point.X * Bevel, Point.Y * Bevel, Height + Bend));
            }
        }
        const int32 Count = Outline.Num();
        AddVertex(FVector3f(0, 0, -50));
        AddVertex(FVector3f(0, 0, 50));
        const auto AddTriangle = [&](int32 A, int32 B, int32 C, FPolygonGroupID Group)
        {
            const FVector3f Normal = FVector3f::CrossProduct(Positions[B] - Positions[A], Positions[C] - Positions[A]).GetSafeNormal();
            const FVector3f Tangent = bRoof && Group == Surface ? FVector3f::VectorPlaneProject(
                FVector3f::XAxisVector, Normal).GetSafeNormal() : (Positions[B] - Positions[A]).GetSafeNormal();
            TArray<FVertexInstanceID, TInlineAllocator<3>> Instances;
            for (int32 Index : { A, C, B })
            {
                const FVertexInstanceID Instance = Description.CreateVertexInstance(Vertices[Index]);
                Attributes.GetVertexInstanceNormals()[Instance] = Normal;
                Attributes.GetVertexInstanceTangents()[Instance] = Tangent;
                Attributes.GetVertexInstanceBinormalSigns()[Instance] = 1.0f;
                Attributes.GetVertexInstanceUVs().Set(Instance, 0, FVector2f(Positions[Index].X, Positions[Index].Y) / 100.0f);
                if (bRoof)
                {
                    Attributes.GetVertexInstanceUVs().Set(Instance, 1, FVector2f(
                        (FMath::Abs(Normal.X) > FMath::Abs(Normal.Y) ? Positions[Index].Y : Positions[Index].X) / 100.0f,
                        (Positions[Index].Z + 50.0f) / 100.0f));
                }
                Instances.Add(Instance);
            }
            Description.CreateTriangle(Group, Instances);
        };
        for (int32 Index = 0; Index < Count; ++Index)
        {
            const int32 Next = (Index + 1) % Count;
            AddTriangle(Count * 2, Next, Index, bRoof ? Fracture : Surface);
            AddTriangle(Count * 2 + 1, Count + Index, Count + Next, Surface);
            const FPolygonGroupID Edge = bRoof || CutEdge[Index] ? Fracture : Surface;
            AddTriangle(Index, Next, Count + Next, Edge);
            AddTriangle(Index, Count + Next, Count + Index, Edge);
        }

        UStaticMesh* Mesh = NewObject<UStaticMesh>(&Owner, NAME_None, RF_Transient);
        Mesh->GetStaticMaterials().Add(FStaticMaterial(nullptr, TEXT("Concrete")));
        Mesh->GetStaticMaterials().Add(FStaticMaterial(nullptr, TEXT("Fracture")));
        UStaticMesh::FBuildMeshDescriptionsParams Params;
        Params.bFastBuild = true;
        Params.bCommitMeshDescription = false;
        if (!Mesh->BuildFromMeshDescriptions({ &Description }, Params))
        {
            return nullptr;
        }
        UBodySetup* Body = Mesh->GetBodySetup();
        // Cover the retained footprint with a small compound shape. It needs no runtime collision cooking.
        double MinY = TNumericLimits<double>::Max();
        double MaxY = TNumericLimits<double>::Lowest();
        for (const FVector2D& Point : Outline)
        {
            MinY = FMath::Min(MinY, Point.Y);
            MaxY = FMath::Max(MaxY, Point.Y);
        }
        const double BandWidth = (MaxY - MinY) / ProxyBands;
        for (int32 Band = 0; Band < ProxyBands; ++Band)
        {
            const double Y = MinY + (Band + 0.5) * BandWidth;
            double Min = TNumericLimits<double>::Max();
            double Max = TNumericLimits<double>::Lowest();
            for (int32 Index = 0; Index < Count; ++Index)
            {
                const FVector2D A = Outline[Index];
                const FVector2D B = Outline[(Index + 1) % Count];
                if ((A.Y <= Y && B.Y > Y) || (B.Y <= Y && A.Y > Y))
                {
                    const double X = FMath::Lerp(A.X, B.X, (Y - A.Y) / (B.Y - A.Y));
                    Min = FMath::Min(Min, X);
                    Max = FMath::Max(Max, X);
                }
            }
            if (Max > Min)
            {
                FKBoxElem& Box = Body->AggGeom.BoxElems.AddDefaulted_GetRef();
                Box.Center = FVector((Min + Max) * 0.5, Y, 0.0);
                Box.X = Max - Min;
                Box.Y = BandWidth;
                Box.Z = 100.0;
            }
        }
        Body->CollisionTraceFlag = CTF_UseSimpleAsComplex;
        Body->bNeverNeedsCookedCollisionData = true;
        return Mesh;
    }

    FOutline ClipOutline(const FOutline& Outline, const FVector2D& Origin, const FVector2D& Direction)
    {
        FOutline Result;
        for (int32 Index = 0; Index < Outline.Num(); ++Index)
        {
            const FVector2D A = Outline[Index];
            const FVector2D B = Outline[(Index + 1) % Outline.Num()];
            const double SideA = FVector2D::CrossProduct(Direction, A - Origin);
            const double SideB = FVector2D::CrossProduct(Direction, B - Origin);
            if (SideA >= 0.0)
            {
                Result.Add(A);
            }
            if ((SideA >= 0.0) != (SideB >= 0.0) && FMath::Abs(SideA) > UE_SMALL_NUMBER &&
                FMath::Abs(SideB) > UE_SMALL_NUMBER)
            {
                Result.Add(FMath::Lerp(A, B, SideA / (SideA - SideB)));
            }
        }
        return Result;
    }
}

UStaticMesh* RTSConcreteFracture::BuildMesh(UObject& Owner, uint8 Pattern, bool bRoof, bool bBentMetal)
{
    FOutline Outline;
    FEdgeFlags CutEdge;
    BuildOutline(Pattern, Outline, CutEdge);
    return BuildPrism(Owner, Outline, CutEdge, Pattern == 0 ? 1 : 5, bRoof, bBentMetal);
}

TArray<RTSConcreteFracture::FPiece, TInlineAllocator<RTSConcreteFracture::MaxPieces>>
RTSConcreteFracture::SplitMesh(UObject& Owner, uint8 Pattern, const FVector& LocalImpact, int32 PieceCount,
    bool bBentMetal)
{
    FOutline Slab;
    FEdgeFlags ExistingEdges;
    BuildOutline(Pattern, Slab, ExistingEdges);
    const FVector2D Pivot(FMath::Clamp(LocalImpact.X * 0.48 + 11.0, -25.0, 25.0),
        FMath::Clamp(LocalImpact.Y * 0.46 - 9.0, -25.0, 25.0));
    const double AngleOffset = FMath::Atan2(LocalImpact.Y + 9.0, LocalImpact.X + 13.0) + 0.29;
    PieceCount = FMath::Clamp(PieceCount, MinPieces, MaxPieces);
    const double Weights[MaxPieces] = { 0.72, 1.26, 0.84, 1.13, 0.93, 1.22, 0.78, 1.08, 0.90, 1.14 };
    double TotalWeight = 0.0;
    for (int32 Index = 0; Index < PieceCount; ++Index)
    {
        TotalWeight += Weights[Index];
    }
    FVector2D Rays[MaxPieces];
    double Angle = AngleOffset;
    for (int32 Index = 0; Index < PieceCount; ++Index)
    {
        Rays[Index] = FVector2D(FMath::Cos(Angle), FMath::Sin(Angle));
        Angle += 2.0 * UE_DOUBLE_PI * Weights[Index] / TotalWeight;
    }

    TArray<FPiece, TInlineAllocator<MaxPieces>> Pieces;
    for (int32 Index = 0; Index < PieceCount; ++Index)
    {
        const FVector2D A = Rays[Index];
        const FVector2D B = Rays[(Index + 1) % PieceCount];
        FOutline Outline = ClipOutline(ClipOutline(Slab, Pivot, A), Pivot, -B);
        double DoubleArea = 0.0;
        FVector2D Centroid = FVector2D::ZeroVector;
        FEdgeFlags CutEdges;
        for (int32 Corner = 0; Corner < Outline.Num(); ++Corner)
        {
            const FVector2D Start = Outline[Corner];
            const FVector2D End = Outline[(Corner + 1) % Outline.Num()];
            const double Cross = FVector2D::CrossProduct(Start, End);
            DoubleArea += Cross;
            Centroid += (Start + End) * Cross;
            const FVector2D Midpoint = (Start + End) * 0.5 - Pivot;
            CutEdges.Add(FMath::Abs(FVector2D::CrossProduct(A, Midpoint)) < 0.05 ||
                FMath::Abs(FVector2D::CrossProduct(B, Midpoint)) < 0.05);
        }
        if (Outline.Num() < 3 || DoubleArea < 155.0)
        {
            continue;
        }
        Centroid /= 3.0 * DoubleArea;
        FOutline JaggedOutline;
        FEdgeFlags JaggedEdges;
        for (int32 Corner = 0; Corner < Outline.Num(); ++Corner)
        {
            const FVector2D Start = Outline[Corner];
            const FVector2D End = Outline[(Corner + 1) % Outline.Num()];
            JaggedOutline.Add((Start - Centroid) * 0.94);
            JaggedEdges.Add(CutEdges[Corner]);
            if (CutEdges[Corner] && FVector2D::DistSquared(Start, End) > FMath::Square(14.0))
            {
                const FVector2D Mid = (Start + End) * 0.5;
                const FVector2D Along = (Mid - Pivot).GetSafeNormal();
                const FVector2D Across(-Along.Y, Along.X);
                const double Step = 2.8 * FMath::Sin(Mid.X * 0.07 + Mid.Y * 0.11 + AngleOffset);
                JaggedOutline.Add((Mid + Across * Step - Centroid) * 0.94);
                JaggedEdges.Add(true);
            }
        }
        if (UStaticMesh* Mesh = BuildPrism(Owner, JaggedOutline, JaggedEdges, 3, true, bBentMetal))
        {
            Pieces.Add({ Mesh, FVector(Centroid.X, Centroid.Y, 0) });
        }
    }
    return Pieces;
}
