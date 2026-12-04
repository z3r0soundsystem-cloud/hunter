#include "Hunt/HuntDeerController.h"

#include "Hunt/HuntCharacter.h"
#include "Hunt/HuntLog.h"
#include "Hunt/HuntWorldSubsystem.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"

static TAutoConsoleVariable<int32> CVarDeerStay(TEXT("hunt.DeerStay"), 0, TEXT("1: calm deer keep grazing in place (tests); they still flee and run when shot"));
static TAutoConsoleVariable<int32> CVarDeerSenses(TEXT("hunt.DeerSenses"), 7, TEXT("Deer senses bitmask: 1 sight, 2 hearing, 4 smell (tests turn some off)"));

AHuntDeerController::AHuntDeerController()
{
	PrimaryActorTick.bCanEverTick = true;
	bAttachToPawn = true;
}

void AHuntDeerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	SetState(EDeerState::Graze);
	StateDuration = FMath::FRandRange(2.f, 12.f);
	SenseTimer = FMath::FRand() * 0.2f;   // spread the herd's sensing over frames
	LastPos = InPawn->GetActorLocation();
}

void AHuntDeerController::SetState(EDeerState NewState)
{
	if (State != NewState)
	{
		UE_LOG(LogHunt, Verbose, TEXT("%s: %d -> %d"), *GetNameSafe(GetPawn()), (int32)State, (int32)NewState);
	}
	State = NewState;
	StateTime = 0.f;
	if (AHuntDeer* D = Deer())
	{
		D->SetHeadDown(NewState == EDeerState::Graze);
		D->SetLookAt(Threat, NewState == EDeerState::Alert);
		UCharacterMovementComponent* Move = D->GetCharacterMovement();
		switch (NewState)
		{
		case EDeerState::Flee: Move->MaxWalkSpeed = FleeSpeed; Move->MaxAcceleration = 2500.f; break;
		case EDeerState::DeathRun: Move->MaxWalkSpeed = FleeSpeed * 0.85f; Move->MaxAcceleration = 2500.f; break;
		default: Move->MaxWalkSpeed = WalkSpeed; Move->MaxAcceleration = 600.f; break;
		}
	}
}

void AHuntDeerController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AHuntDeer* D = Deer();
	if (!D || State == EDeerState::Dead)
	{
		return;
	}
	StateTime += DeltaSeconds;
	SenseTimer -= DeltaSeconds;
	if (SenseTimer <= 0.f)
	{
		Sense(0.2f - SenseTimer);
		SenseTimer = 0.2f;
	}
	Think(DeltaSeconds);
}

void AHuntDeerController::Sense(float Dt)
{
	AHuntDeer* D = Deer();
	UHuntWorldSubsystem* Sub = GetWorld()->GetSubsystem<UHuntWorldSubsystem>();
	if (State == EDeerState::DeathRun || !Sub)
	{
		return;
	}
	float Gain = 0.f;
	FString Why;

	AHuntCharacter* Hunter = Cast<AHuntCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (Hunter)
	{
		const FVector Eye = D->GetHeadLocation();
		const FVector Target = Hunter->GetActorLocation() + FVector(0, 0, Hunter->IsCrouched() ? 20.f : 50.f);
		const float Dist = FVector::Dist(Eye, Target);

		const int32 Senses = CVarDeerSenses.GetValueOnGameThread();

		// --- Sight ---
		const float Half = State == EDeerState::Graze ? GrazeHalfAngle : SightHalfAngle;
		const FVector To = (Target - Eye).GetSafeNormal();
		const float Angle = FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(D->GetActorForwardVector(), To)));
		if ((Senses & 1) && Angle <= Half && Dist < SightRange * 2.f)
		{
			// Cover: forest density sampled along the line, plus grass around a crouched hunter.
			float Cover = 0.f;
			for (int32 i = 1; i <= 4; ++i)
			{
				Cover += Sub->SampleForest(FMath::Lerp(Eye, Target, i / 5.f));
			}
			Cover = Cover / 4.f;
			if (Hunter->IsCrouched())
			{
				Cover += 0.35f * Sub->SampleMeadow(Target);
			}
			Cover = FMath::Clamp(Cover, 0.f, 0.95f);
			float Range = SightRange * Hunter->GetVisibilityFactor() * (1.f - 0.8f * Cover);
			if (Angle > 60.f)
			{
				Range *= 0.5f;   // peripheral vision: sees movement, not detail
			}
			if (Dist < Range)
			{
				FHitResult Hit;
				FCollisionQueryParams P(SCENE_QUERY_STAT(DeerSight), false, D);
				P.AddIgnoredActor(Hunter);
				const bool bBlocked = GetWorld()->LineTraceSingleByChannel(Hit, Eye, Target, ECC_Visibility, P);
				if (!bBlocked)
				{
					// Deer pick out movement far better than a still shape.
					const bool bMoving = Hunter->GetVelocity().Size2D() > 20.f;
					const float G = (bMoving ? 1.5f : 0.4f) * FMath::Sqrt(1.f - Dist / Range);
					if (G > Gain) { Gain = G; Why = TEXT("sight"); }
					Threat = Hunter->GetActorLocation();
				}
			}
		}

		// --- Smell: scent drifts downwind from the hunter ---
		const FVector FromHunter = D->GetActorLocation() - Hunter->GetActorLocation();
		const float ScentDist = FromHunter.Size2D();
		const float WindAngle = FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(Sub->GetWindDirection(), FromHunter.GetSafeNormal2D())));
		const float Reach = ScentRange * FMath::Clamp(Sub->GetWindSpeed() / 3.f, 0.5f, 1.5f);
		if ((Senses & 4) && ScentDist < Reach && WindAngle < ScentHalfAngle)
		{
			const float G = 3.f * (1.f - ScentDist / Reach) + 1.f;
			if (G > Gain) { Gain = G; Why = TEXT("scent"); }
			Threat = Hunter->GetActorLocation();
		}
	}

	if (Gain > 0.f)
	{
		Awareness += Gain * Dt;
		LastStimulus = Why;
	}
	else
	{
		Awareness = FMath::Max(0.f, Awareness - 0.08f * Dt);
	}
}

void AHuntDeerController::OnHeard(const FVector& Location, float Distance01, bool bGunshot)
{
	if (State == EDeerState::Dead || State == EDeerState::DeathRun || !(CVarDeerSenses.GetValueOnGameThread() & 2))
	{
		return;
	}
	Threat = Location;
	if (bGunshot)
	{
		LastStimulus = TEXT("gunshot");
		if (Distance01 < 0.6f)
		{
			Awareness = FMath::Max(Awareness, 1.2f);
			StartFlee(Location, true);
		}
		else
		{
			Awareness = FMath::Max(Awareness, 0.6f);
		}
		return;
	}
	LastStimulus = TEXT("sound");
	Awareness += 0.35f * (1.f - Distance01);
}

void AHuntDeerController::OnShot(const FString& Zone, const FVector& From)
{
	Threat = From;
	LastStimulus = TEXT("shot");
	if (Zone == TEXT("Heart") || Zone == TEXT("Lungs"))
	{
		// A vital hit kills: the deer bolts a short way (heart shorter than lungs) and drops.
		DeathRunLeft = Zone == TEXT("Heart") ? FMath::FRandRange(1000.f, 3000.f) : FMath::FRandRange(3000.f, 6000.f);
		Awareness = 2.f;
		MoveTarget = Deer()->GetActorLocation() + (Deer()->GetActorLocation() - From).GetSafeNormal2D() * 10000.f;
		SetState(EDeerState::DeathRun);
		StartFlee(From, true);   // tells the herd; our own state stays DeathRun
		SetState(EDeerState::DeathRun);
	}
	else
	{
		StartFlee(From, true);
		StateDuration = 40.f;   // wounded: runs further
	}
}

void AHuntDeerController::OnHerdFlee(const FVector& ThreatLocation)
{
	if (State != EDeerState::Flee && State != EDeerState::DeathRun && State != EDeerState::Dead)
	{
		Awareness = FMath::Max(Awareness, 1.f);
		LastStimulus = TEXT("herd");
		StartFlee(ThreatLocation, false);
	}
}

void AHuntDeerController::StartFlee(const FVector& ThreatLocation, bool bTellHerd)
{
	AHuntDeer* D = Deer();
	Threat = ThreatLocation;
	if (State != EDeerState::DeathRun)
	{
		FVector Away = (D->GetActorLocation() - ThreatLocation).GetSafeNormal2D();
		if (Away.IsNearlyZero())
		{
			Away = FMath::VRand().GetSafeNormal2D();
		}
		Away = Away.RotateAngleAxis(FMath::FRandRange(-25.f, 25.f), FVector::UpVector);
		MoveTarget = D->GetActorLocation() + Away * FMath::FRandRange(25000.f, 35000.f);
		SetState(EDeerState::Flee);
		StateDuration = FMath::FRandRange(14.f, 22.f);
	}
	if (bTellHerd)
	{
		if (UHuntWorldSubsystem* Sub = GetWorld()->GetSubsystem<UHuntWorldSubsystem>())
		{
			for (const TWeakObjectPtr<AHuntDeer>& W : Sub->GetDeer())
			{
				AHuntDeer* Other = W.Get();
				if (Other && Other != D && Other->HerdId == D->HerdId && FVector::Dist(Other->GetActorLocation(), D->GetActorLocation()) < 15000.f)
				{
					if (AHuntDeerController* C = Cast<AHuntDeerController>(Other->GetController()))
					{
						C->OnHerdFlee(ThreatLocation);
					}
				}
			}
		}
	}
}

bool AHuntDeerController::PickWanderTarget(FVector& Out) const
{
	const AHuntDeer* D = Deer();
	const UHuntWorldSubsystem* Sub = GetWorld()->GetSubsystem<UHuntWorldSubsystem>();
	FVector Best = FVector::ZeroVector;
	float BestScore = -1.f;
	for (int32 i = 0; i < 8; ++i)
	{
		const FVector2D R = FMath::RandPointInCircle(3000.f);
		const FVector C = D->HomeLocation + FVector(R.X, R.Y, 0);
		// Prefer meadow and forest edge (some meadow, some trees nearby).
		float Score = FMath::FRand() * 0.3f;
		if (Sub && Sub->HasMasks())
		{
			Score += Sub->SampleMeadow(C) + 0.5f * FMath::Min(Sub->SampleForest(C), 0.5f);
		}
		if (Score > BestScore)
		{
			BestScore = Score;
			Best = C;
		}
	}
	Out = Best;
	return BestScore >= 0.f;
}

void AHuntDeerController::Steer(const FVector& Target, float Speed)
{
	AHuntDeer* D = Deer();
	FVector Dir = (Target - D->GetActorLocation()).GetSafeNormal2D();
	if (Dir.IsNearlyZero())
	{
		return;
	}
	// Feel ahead at chest height; turn away from trunks and rocks.
	const FVector Chest = D->GetActorLocation() + FVector(0, 0, 20.f);
	const float Look = FMath::Clamp(Speed * 0.35f, 150.f, 500.f);
	FCollisionQueryParams P(SCENE_QUERY_STAT(DeerSteer), false, D);
	FHitResult Hit;
	if (GetWorld()->SweepSingleByChannel(Hit, Chest, Chest + Dir * Look, FQuat::Identity, ECC_WorldStatic, FCollisionShape::MakeSphere(30.f), P))
	{
		for (float Turn : { 40.f, -40.f, 80.f, -80.f, 120.f, -120.f })
		{
			const FVector Alt = Dir.RotateAngleAxis(Turn, FVector::UpVector);
			if (!GetWorld()->SweepTestByChannel(Chest, Chest + Alt * Look, FQuat::Identity, ECC_WorldStatic, FCollisionShape::MakeSphere(30.f), P))
			{
				Dir = Alt;
				break;
			}
		}
	}
	D->AddMovementInput(Dir, 1.f);
}

void AHuntDeerController::Think(float Dt)
{
	AHuntDeer* D = Deer();
	const FVector Pos = D->GetActorLocation();
	const float Moved = FVector::Dist2D(Pos, LastPos);
	LastPos = Pos;

	if (State != EDeerState::Flee && State != EDeerState::DeathRun)
	{
		if (Awareness >= 1.f)
		{
			StartFlee(Threat, true);
			return;
		}
		if (Awareness >= 0.35f && State != EDeerState::Alert)
		{
			SetState(EDeerState::Alert);
			StateDuration = FMath::FRandRange(6.f, 12.f);
		}
	}

	switch (State)
	{
	case EDeerState::Graze:
		if (StateTime > StateDuration && CVarDeerStay.GetValueOnGameThread() == 0)
		{
			if (PickWanderTarget(MoveTarget))
			{
				SetState(EDeerState::Wander);
				StateDuration = 20.f;
			}
		}
		break;

	case EDeerState::Wander:
		Steer(MoveTarget, WalkSpeed);
		if (FVector::Dist2D(Pos, MoveTarget) < 150.f || StateTime > StateDuration)
		{
			SetState(EDeerState::Graze);
			StateDuration = FMath::FRandRange(6.f, 20.f);
		}
		break;

	case EDeerState::Alert:
		D->SetLookAt(Threat, true);
		// Turn the body a little toward the threat while watching.
		if (StateTime > StateDuration && Awareness < 0.35f)
		{
			SetState(EDeerState::Graze);
			StateDuration = FMath::FRandRange(3.f, 8.f);
		}
		break;

	case EDeerState::Flee:
		Steer(MoveTarget, FleeSpeed);
		if (StateTime > StateDuration)
		{
			Awareness = 0.5f;
			D->HomeLocation = Pos;   // settle where it stopped
			SetState(EDeerState::Alert);
			Threat = Pos - (MoveTarget - Pos).GetSafeNormal2D() * 1000.f;
			StateDuration = 10.f;
		}
		break;

	case EDeerState::DeathRun:
		Steer(MoveTarget, FleeSpeed);
		DeathRunLeft -= Moved;
		if (DeathRunLeft <= 0.f || StateTime > 12.f)
		{
			SetState(EDeerState::Dead);
			D->FallDead();
			UE_LOG(LogHunt, Log, TEXT("%s dropped after the death run"), *D->GetName());
		}
		break;

	default:
		break;
	}
}
