#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "RTSHUD.generated.h"

// Screen overlay: health pips above riflemen, the selection box and the score of a squad fight.
UCLASS()
class ARTSHUD : public AHUD
{
    GENERATED_BODY()

public:
    virtual void DrawHUD() override;
};
