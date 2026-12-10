#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "RTSSoldier.generated.h"

class ARTSGrenade;

UCLASS()
class ARTSSoldier : public ACharacter
{
    GENERATED_BODY()

public:
    ARTSSoldier();

    bool MoveToGroundPoint(const FVector& GroundPoint);
    ARTSGrenade* ThrowGrenadeAt(const FVector& TargetPoint);

private:
    TArray<TWeakObjectPtr<ARTSGrenade>> ActiveGrenades;
};
