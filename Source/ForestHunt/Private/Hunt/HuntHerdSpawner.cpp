#include "Hunt/HuntHerdSpawner.h"

#include "Hunt/HuntDeer.h"
#include "Hunt/HuntLog.h"
#include "Hunt/HuntWorldSubsystem.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

AHuntHerdSpawner::AHuntHerdSpawner()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.5f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

AHuntDeer* AHuntHerdSpawner::SpawnDeer(UObject* WorldContext, FVector Location, float Yaw, int32 HerdId)
{
	UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull);
	UHuntWorldSubsystem* Sub = World ? World->GetSubsystem<UHuntWorldSubsystem>() : nullptr;
	FVector Ground;
	if (!Sub || !Sub->GroundAt(FVector2D(Location), Ground))
	{
		return nullptr;
	}
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	const FVector At = Ground + FVector(0, 0, 62.f);   // capsule half height plus a little
	AHuntDeer* Deer = World->SpawnActor<AHuntDeer>(AHuntDeer::StaticClass(), At, FRotator(0, Yaw, 0), P);
	if (Deer)
	{
		Deer->HerdId = HerdId;
		Deer->HomeLocation = At;
	}
	return Deer;
}

void AHuntHerdSpawner::RemoveAllDeer(UObject* WorldContext)
{
	UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull);
	if (UHuntWorldSubsystem* Sub = World ? World->GetSubsystem<UHuntWorldSubsystem>() : nullptr)
	{
		const TArray<TWeakObjectPtr<AHuntDeer>> Copy = Sub->GetDeer();
		for (const TWeakObjectPtr<AHuntDeer>& W : Copy)
		{
			if (AHuntDeer* D = W.Get())
			{
				if (AController* C = D->GetController())
				{
					C->Destroy();
				}
				D->Destroy();
			}
		}
	}
}

bool AHuntHerdSpawner::TrySpawnHerd(const FVector& Around)
{
	UHuntWorldSubsystem* Sub = GetWorld()->GetSubsystem<UHuntWorldSubsystem>();
	const FBox2D Map = Sub->GetMapBounds();
	for (int32 Attempt = 0; Attempt < 40; ++Attempt)
	{
		const float Angle = FMath::FRandRange(0.f, 2 * PI);
		const float Dist = FMath::FRandRange(MinDistance, MaxDistance);
		const FVector C = Around + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * Dist;
		if (!Map.IsInside(FVector2D(C)) || (Sub->HasMasks() && Sub->SampleMeadow(C) < MinMeadow))
		{
			continue;
		}
		const int32 Count = FMath::RandRange(HerdSize.X, HerdSize.Y);
		const int32 Herd = NextHerdId++;
		const float Yaw = FMath::FRandRange(0.f, 360.f);
		int32 Made = 0;
		for (int32 i = 0; i < Count; ++i)
		{
			const FVector2D Off = FMath::RandPointInCircle(1200.f);
			if (SpawnDeer(this, C + FVector(Off.X, Off.Y, 0), Yaw + FMath::FRandRange(-60.f, 60.f), Herd))
			{
				++Made;
			}
		}
		if (Made > 0)
		{
			UE_LOG(LogHunt, Log, TEXT("Herd %d: %d deer at %.0f m (meadow %.2f)"), Herd, Made, Dist / 100.f, Sub->SampleMeadow(C));
			return true;
		}
	}
	return false;
}

void AHuntHerdSpawner::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	UHuntWorldSubsystem* Sub = GetWorld()->GetSubsystem<UHuntWorldSubsystem>();
	if (!Player || !Sub || !bAutoSpawn)
	{
		return;
	}
	const FVector P = Player->GetActorLocation();

	// Drop live deer that wandered or fled far away; dead ones stay where they fell.
	TSet<int32> Herds;
	const TArray<TWeakObjectPtr<AHuntDeer>> Copy = Sub->GetDeer();
	for (const TWeakObjectPtr<AHuntDeer>& W : Copy)
	{
		AHuntDeer* D = W.Get();
		if (!D)
		{
			continue;
		}
		if (!D->IsDead() && FVector::Dist2D(D->GetActorLocation(), P) > DespawnDistance)
		{
			if (AController* C = D->GetController()) { C->Destroy(); }
			D->Destroy();
			continue;
		}
		if (!D->IsDead())
		{
			Herds.Add(D->HerdId);
		}
	}

	Timer -= DeltaSeconds;
	if (Herds.Num() < MaxHerds && Timer <= 0.f)
	{
		Timer = 5.f;
		TrySpawnHerd(P);
	}
}
