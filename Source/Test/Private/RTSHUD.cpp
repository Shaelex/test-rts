#include "RTSHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "RTSGameMode.h"
#include "RTSPlayerController.h"
#include "RTSSoldier.h"

void ARTSHUD::DrawHUD()
{
    Super::DrawHUD();
    const ARTSGameMode* GameMode = GetWorld()->GetAuthGameMode<ARTSGameMode>();
    if (!GameMode || !Canvas)
    {
        return;
    }

    const float Unit = FMath::Max(1.0f, Canvas->ClipY / 1080.0f);
    const ERTSTeam OwnTeam = GameMode->GetPlayerTeam();
    const FLinearColor Friendly(0.20f, 0.95f, 0.35f);
    const FLinearColor Hostile(0.95f, 0.22f, 0.18f);
    const FLinearColor Lost(0.05f, 0.05f, 0.05f, 0.75f);
    bool bSquadFight = false;
    for (const ARTSSoldier* Soldier : GameMode->GetSoldiers())
    {
        if (!Soldier || Soldier->GetTeam() == ERTSTeam::None)
        {
            continue;
        }
        bSquadFight = true;
        const FVector Screen = Project(Soldier->GetActorLocation() + FVector(0, 0, 128));
        if (!Soldier->IsAlive() || Screen.Z <= 0.0)
        {
            continue;
        }
        for (int32 Pip = 0; Pip < ARTSSoldier::MaxHealth; ++Pip)
        {
            const FLinearColor& Colour = Pip >= Soldier->GetHealth() ? Lost :
                Soldier->GetTeam() == OwnTeam ? Friendly : Hostile;
            DrawRect(Colour, Screen.X + (Pip - 1.5f) * 12.0f * Unit + 1.0f * Unit, Screen.Y - 4.0f * Unit,
                10.0f * Unit, 6.0f * Unit);
        }
    }

    FVector2D CornerA;
    FVector2D CornerB;
    const ARTSPlayerController* Player = Cast<ARTSPlayerController>(PlayerOwner);
    if (Player && Player->GetSelectionBox(CornerA, CornerB))
    {
        const FVector2D Min = FVector2D::Min(CornerA, CornerB);
        const FVector2D Max = FVector2D::Max(CornerA, CornerB);
        DrawRect(FLinearColor(0.20f, 0.95f, 0.35f, 0.12f), Min.X, Min.Y, Max.X - Min.X, Max.Y - Min.Y);
        DrawLine(Min.X, Min.Y, Max.X, Min.Y, Friendly, Unit);
        DrawLine(Max.X, Min.Y, Max.X, Max.Y, Friendly, Unit);
        DrawLine(Max.X, Max.Y, Min.X, Max.Y, Friendly, Unit);
        DrawLine(Min.X, Max.Y, Min.X, Min.Y, Friendly, Unit);
    }

    if (!bSquadFight)
    {
        return;
    }
    const int32 Own = GameMode->CountAlive(OwnTeam);
    const int32 Enemies = GameMode->CountAlive(ERTSTeam::Russia);
    UFont* Font = GEngine->GetLargeFont();
    DrawText(FString::Printf(TEXT("Polska %d : %d Rosja"), Own, Enemies), FLinearColor::White,
        24.0f * Unit, 20.0f * Unit, Font, 1.4f * Unit);
    if (Own == 0 || Enemies == 0)
    {
        const FString Result = Enemies == 0 ? TEXT("ZWYCI\u0118STWO") : TEXT("PORA\u017BKA");
        const float Scale = 4.0f * Unit;
        float Width = 0.0f;
        float Height = 0.0f;
        GetTextSize(Result, Width, Height, Font, Scale);
        DrawText(Result, Enemies == 0 ? Friendly : Hostile, (Canvas->ClipX - Width) / 2.0f, Canvas->ClipY * 0.18f, Font, Scale);
    }
}
