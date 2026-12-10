#include "RTSPlayerController.h"

#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Engine/World.h"
#include "InputCoreTypes.h"
#include "RTSCameraPawn.h"
#include "RTSGameMode.h"
#include "RTSMasonryBuilding.h"
#include "RTSSoldier.h"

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
    InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ARTSPlayerController::ThrowGrenade);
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
    ARTSSoldier* Soldier = GetCommandedSoldier();
    FHitResult Hit;
    UpdateInteriorView(Soldier);
    return IsValid(Soldier) && TraceCommandRay(RayOrigin, RayDirection, Soldier, Hit, true) &&
        ((Hit.GetActor() && Hit.GetActor()->ActorHasTag(TEXT("RTSMoveSurface"))) ||
            (Hit.GetComponent() && Hit.GetComponent()->ComponentHasTag(TEXT("RTSMoveSurface")))) &&
        Soldier->MoveToGroundPoint(Hit.ImpactPoint);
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

ARTSSoldier* ARTSPlayerController::GetCommandedSoldier() const
{
    const ARTSGameMode* GameMode = GetWorld()->GetAuthGameMode<ARTSGameMode>();
    return GameMode ? GameMode->GetSoldier() : nullptr;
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
