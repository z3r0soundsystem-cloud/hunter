#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "ForestHuntGameMode.generated.h"

/** Base game mode. The hunter pawn and controller are added in step 3. */
UCLASS()
class FORESTHUNT_API AForestHuntGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AForestHuntGameMode();
};
