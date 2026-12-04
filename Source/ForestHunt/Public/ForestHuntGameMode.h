#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "ForestHuntGameMode.generated.h"

/** Hunter pawn, controller and HUD; adds a herd spawner when the level has none. */
UCLASS()
class FORESTHUNT_API AForestHuntGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AForestHuntGameMode();
	virtual void StartPlay() override;
	virtual AActor* FindPlayerStart_Implementation(AController* Player, const FString& IncomingName) override;

	/** Where the hunter starts when the level has no Player Start (meadow edge; dropped onto the ground). */
	UPROPERTY(EditAnywhere, Category = "Hunt") FVector DefaultStart = FVector(129500.f, 135500.f, 8450.f);   // ground is ~8286 here (Terrain/Heightmap.png)
	UPROPERTY(EditAnywhere, Category = "Hunt") float DefaultStartYaw = 200.f;
};
