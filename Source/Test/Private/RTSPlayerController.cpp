#include "RTSPlayerController.h"

#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Engine/World.h"
#include "InputCoreTypes.h"
#include "RTSCameraPawn.h"
#include "RTSGameMode.h"
#include "RTSMasonryBuilding.h"
#include "RTSSoldier.h"
#include "RTSSquad.h"

namespace
{
    // A shorter drag counts as a click.
    constexpr double MinDragPixels = 8.0;
    constexpr double PickRadius = 55.0;
}

void ARTSPlayerController::BeginPlay()
{
    Super::BeginPlay();
    if (IsLocalController())
    {
        SetShowMouseCursor(true);
        FInputModeGameAndUI InputMode;
        InputMode.SetHideCursorDuringCapture(false);
        InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        SetInputMode(InputMode);
    }
}

void ARTSPlayerController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &ARTSPlayerController::ZoomIn);
    InputComponent->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &ARTSPlayerController::ZoomOut);
    InputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &ARTSPlayerController::OrderMove);
    InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ARTSPlayerController::BeginSelection);
    InputComponent->BindKey(EKeys::G, IE_Pressed, this, &ARTSPlayerController::ThrowGrenade);
}

void ARTSPlayerController::OrderMove()
{
    FVector RayOrigin;
    FVector RayDirection;
    if (GetCursorRay(RayOrigin, RayDirection))
    {
        OrderMoveAlongRay(RayOrigin, RayDirection);
    }
}

bool ARTSPlayerController::OrderMoveAlongRay(const FVector& RayOrigin, const FVector& RayDirection)
{
    TArray<ARTSSoldier*> Squad;
    GetCommandedSoldiers(Squad);
    if (Squad.IsEmpty())
    {
        return false;
    }
    UpdateInteriorView(Squad[0]);

    if (ARTSSoldier* Enemy = FindSoldierAlongRay(RayOrigin, RayDirection, true))
    {
        for (ARTSSoldier* Soldier : Squad)
        {
            Soldier->OrderAttack(Enemy);
        }
        return true;
    }

    FHitResult Hit;
    return TraceCommandRay(RayOrigin, RayDirection, Squad[0], Hit, true) &&
        ((Hit.GetActor() && Hit.GetActor()->ActorHasTag(TEXT("RTSMoveSurface"))) ||
            (Hit.GetComponent() && Hit.GetComponent()->ComponentHasTag(TEXT("RTSMoveSurface")))) &&
        RTSSquad::OrderMove(Squad, Hit.ImpactPoint);
}

void ARTSPlayerController::BeginSelection()
{
    if (GetMousePosition(DragStart.X, DragStart.Y))
    {
        DragEnd = DragStart;
        bDragging = true;
    }
}

void ARTSPlayerController::EndSelection()
{
    bDragging = false;
    const bool bAdditive = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);
    FVector RayOrigin;
    FVector RayDirection;
    if (FVector2D::Distance(DragStart, DragEnd) >= MinDragPixels)
    {
        SelectInScreenBox(DragStart, DragEnd, bAdditive);
    }
    else if (DeprojectScreenPositionToWorld(DragEnd.X, DragEnd.Y, RayOrigin, RayDirection))
    {
        SelectAlongRay(RayOrigin, RayDirection, bAdditive);
    }
}

bool ARTSPlayerController::GetSelectionBox(FVector2D& CornerA, FVector2D& CornerB) const
{
    CornerA = DragStart;
    CornerB = DragEnd;
    return bDragging && FVector2D::Distance(DragStart, DragEnd) >= MinDragPixels;
}

ARTSSoldier* ARTSPlayerController::SelectAlongRay(const FVector& RayOrigin, const FVector& RayDirection, bool bAdditive)
{
    ARTSSoldier* Picked = FindSoldierAlongRay(RayOrigin, RayDirection, false);
    if (!bAdditive)
    {
        ClearSelection();
    }
    if (Picked)
    {
        Select(*Picked);
    }
    return Picked;
}

int32 ARTSPlayerController::SelectInScreenBox(const FVector2D& CornerA, const FVector2D& CornerB, bool bAdditive)
{
    if (!bAdditive)
    {
        ClearSelection();
    }
    const ARTSGameMode* GameMode = GetWorld()->GetAuthGameMode<ARTSGameMode>();
    if (!GameMode)
    {
        return 0;
    }

    const FBox2D Box = FBox2D(FVector2D::Min(CornerA, CornerB), FVector2D::Max(CornerA, CornerB)).ExpandBy(10.0);
    int32 Count = 0;
    for (ARTSSoldier* Soldier : GameMode->GetSoldiers())
    {
        FVector2D Screen;
        if (Soldier && Soldier->IsAlive() && Soldier->GetTeam() == GameMode->GetPlayerTeam() &&
            ProjectWorldLocationToScreen(Soldier->GetActorLocation(), Screen) && Box.IsInside(Screen))
        {
            Select(*Soldier);
            ++Count;
        }
    }
    return Count;
}

void ARTSPlayerController::Select(ARTSSoldier& Soldier)
{
    Selection.AddUnique(&Soldier);
    Soldier.SetSelected(true);
}

void ARTSPlayerController::ClearSelection()
{
    for (const TWeakObjectPtr<ARTSSoldier>& Entry : Selection)
    {
        if (ARTSSoldier* Soldier = Entry.Get())
        {
            Soldier->SetSelected(false);
        }
    }
    Selection.Reset();
}

void ARTSPlayerController::GetSelectedSoldiers(TArray<ARTSSoldier*>& Soldiers) const
{
    for (const TWeakObjectPtr<ARTSSoldier>& Entry : Selection)
    {
        if (ARTSSoldier* Soldier = Entry.Get(); Soldier && Soldier->IsAlive())
        {
            Soldiers.Add(Soldier);
        }
    }
}

ARTSSoldier* ARTSPlayerController::FindSoldierAlongRay(const FVector& RayOrigin, const FVector& RayDirection, bool bEnemy) const
{
    const ARTSGameMode* GameMode = GetWorld()->GetAuthGameMode<ARTSGameMode>();
    if (!GameMode)
    {
        return nullptr;
    }

    // Soldiers do not block the visibility channel, so the ray is tested against their bodies directly.
    const FVector RayEnd = RayOrigin + RayDirection * HitResultTraceDistance;
    ARTSSoldier* Picked = nullptr;
    double Nearest = TNumericLimits<double>::Max();
    for (ARTSSoldier* Soldier : GameMode->GetSoldiers())
    {
        if (!Soldier || !Soldier->IsAlive() || Soldier->GetTeam() == ERTSTeam::None ||
            (Soldier->GetTeam() != GameMode->GetPlayerTeam()) != bEnemy)
        {
            continue;
        }
        const FVector Spine(0, 0, Soldier->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 20.0f);
        FVector OnRay;
        FVector OnBody;
        FMath::SegmentDistToSegmentSafe(RayOrigin, RayEnd, Soldier->GetActorLocation() - Spine,
            Soldier->GetActorLocation() + Spine, OnRay, OnBody);
        const double Along = FVector::DistSquared(RayOrigin, OnRay);
        if (FVector::DistSquared(OnRay, OnBody) <= FMath::Square(PickRadius) && Along < Nearest)
        {
            Nearest = Along;
            Picked = Soldier;
        }
    }
    return Picked;
}

void ARTSPlayerController::ThrowGrenade()
{
    FVector RayOrigin;
    FVector RayDirection;
    if (GetCursorRay(RayOrigin, RayDirection))
    {
        ThrowGrenadeAlongRay(RayOrigin, RayDirection);
    }
}

ARTSGrenade* ARTSPlayerController::ThrowGrenadeAlongRay(const FVector& RayOrigin, const FVector& RayDirection)
{
    ARTSSoldier* Soldier = GetCommandedSoldier();
    FHitResult Hit;
    UpdateInteriorView(Soldier);
    return IsValid(Soldier) && TraceCommandRay(RayOrigin, RayDirection, Soldier, Hit, false)
        ? Soldier->ThrowGrenadeAt(Hit.ImpactPoint) : nullptr;
}

bool ARTSPlayerController::GetCursorRay(FVector& RayOrigin, FVector& RayDirection) const
{
    FVector2D ScreenPosition;
    return GetMousePosition(ScreenPosition.X, ScreenPosition.Y) &&
        DeprojectScreenPositionToWorld(ScreenPosition.X, ScreenPosition.Y, RayOrigin, RayDirection);
}

void ARTSPlayerController::GetCommandedSoldiers(TArray<ARTSSoldier*>& Soldiers) const
{
    GetSelectedSoldiers(Soldiers);
    if (Soldiers.IsEmpty())
    {
        // Maps with one soldier and no teams keep him under command without any selection.
        const ARTSGameMode* GameMode = GetWorld()->GetAuthGameMode<ARTSGameMode>();
        if (ARTSSoldier* Lone = GameMode ? GameMode->GetSoldier() : nullptr)
        {
            Soldiers.Add(Lone);
        }
    }
}

ARTSSoldier* ARTSPlayerController::GetCommandedSoldier() const
{
    TArray<ARTSSoldier*> Soldiers;
    GetCommandedSoldiers(Soldiers);
    return Soldiers.IsEmpty() ? nullptr : Soldiers[0];
}

void ARTSPlayerController::UpdateInteriorView(const ARTSSoldier* Soldier)
{
    if (!IsLocalController())
    {
        return;
    }
    const ARTSGameMode* GameMode = GetWorld()->GetAuthGameMode<ARTSGameMode>();
    const FVector Feet = Soldier ? Soldier->GetActorLocation() -
        FVector(0, 0, Soldier->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()) : FVector::ZeroVector;
    ARTSMasonryBuilding* Building = Soldier && GameMode ? GameMode->FindInterior(Feet) : nullptr;
    if (InteriorView != Building)
    {
        if (ARTSMasonryBuilding* Previous = InteriorView.Get())
        {
            Previous->SetCutawayFloor(INDEX_NONE);
        }
        InteriorView = Building;
    }
    if (Building)
    {
        Building->SetCutawayFloor(Building->GetInteriorFloor(Feet));
    }
}

bool ARTSPlayerController::TraceCommandRay(const FVector& RayOrigin, const FVector& RayDirection,
    const ARTSSoldier* Soldier, FHitResult& Hit, bool bMoveOrder) const
{
    FCollisionQueryParams QueryParams;
    QueryParams.AddIgnoredActor(Soldier);
    const FVector End = RayOrigin + RayDirection * HitResultTraceDistance;
    const ARTSMasonryBuilding* Building = InteriorView.Get();
    while (GetWorld()->LineTraceSingleByChannel(Hit, RayOrigin, End, ECC_Visibility, QueryParams))
    {
        if (!Building || Hit.GetActor() != Building || !Hit.GetComponent() || !Building->IsCutawayHit(Hit, bMoveOrder))
        {
            return true;
        }
        QueryParams.AddIgnoredComponent(Hit.GetComponent());
    }
    return false;
}

void ARTSPlayerController::PlayerTick(float DeltaSeconds)
{
    Super::PlayerTick(DeltaSeconds);

    ARTSCameraPawn* Camera = Cast<ARTSCameraPawn>(GetPawn());
    if (!IsLocalController() || !Camera)
    {
        return;
    }
    UpdateInteriorView(GetCommandedSoldier());

    if (bDragging)
    {
        GetMousePosition(DragEnd.X, DragEnd.Y);
        if (!IsInputKeyDown(EKeys::LeftMouseButton))
        {
            EndSelection();
        }
    }

    const bool bRight = IsInputKeyDown(EKeys::D) || IsInputKeyDown(EKeys::Right);
    const bool bLeft = IsInputKeyDown(EKeys::A) || IsInputKeyDown(EKeys::Left);
    const bool bForward = IsInputKeyDown(EKeys::W) || IsInputKeyDown(EKeys::Up);
    const bool bBackward = IsInputKeyDown(EKeys::S) || IsInputKeyDown(EKeys::Down);
    const bool bOrbitRight = IsInputKeyDown(EKeys::E);
    const bool bOrbitLeft = IsInputKeyDown(EKeys::Q);
    Camera->Orbit(bOrbitRight - bOrbitLeft, DeltaSeconds);
    Camera->Pan(FVector2D(bRight - bLeft, bForward - bBackward), DeltaSeconds);
}

void ARTSPlayerController::ZoomIn()
{
    if (ARTSCameraPawn* Camera = Cast<ARTSCameraPawn>(GetPawn()))
    {
        Camera->Zoom(1.0f);
    }
}

void ARTSPlayerController::ZoomOut()
{
    if (ARTSCameraPawn* Camera = Cast<ARTSCameraPawn>(GetPawn()))
    {
        Camera->Zoom(-1.0f);
    }
}
