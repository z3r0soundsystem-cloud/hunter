#include "ForestHuntGameMode.h"

#include "Hunt/HuntCharacter.h"
#include "Hunt/HuntHerdSpawner.h"
#include "Hunt/HuntHUD.h"
#include "Hunt/HuntPlayerController.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"

AForestHuntGameMode::AForestHuntGameMode()
{
	DefaultPawnClass = AHuntCharacter::StaticClass();
	PlayerControllerClass = AHuntPlayerController::StaticClass();
	HUDClass = AHuntHUD::StaticClass();
}

void AForestHuntGameMode::StartPlay()
{
	Super::StartPlay();
	if (!TActorIterator<AHuntHerdSpawner>(GetWorld()))
	{
		GetWorld()->SpawnActor<AHuntHerdSpawner>();
	}
}

AActor* AForestHuntGameMode::FindPlayerStart_Implementation(AController* Player, const FString& IncomingName)
{
	if (AActor* Found = Super::FindPlayerStart_Implementation(Player, IncomingName))
	{
		if (Found->IsA<APlayerStart>())
		{
			return Found;
		}
	}
	// No Player Start: make one high above the default spot; the hunter waits there for the
	// ground to stream in, then drops onto it (AHuntCharacter::Tick).
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return GetWorld()->SpawnActor<APlayerStart>(DefaultStart, FRotator(0, DefaultStartYaw, 0), P);
}
