#include "Hunt/HuntDeer.h"

#include "Hunt/HuntDeerAnimInstance.h"
#include "Hunt/HuntDeerController.h"
#include "Hunt/HuntEffects.h"
#include "Hunt/HuntLog.h"
#include "Hunt/HuntWorldSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace HuntDeerShape
{
	constexpr float CapsuleHalfHeight = 60.f;
	constexpr float CapsuleRadius = 38.f;
	const FLinearColor Coat(0.42f, 0.24f, 0.11f);
	const FLinearColor Belly(0.62f, 0.52f, 0.40f);
	const FLinearColor Dark(0.08f, 0.06f, 0.05f);
}

AHuntDeer::AHuntDeer()
{
	PrimaryActorTick.bCanEverTick = true;
	AIControllerClass = AHuntDeerController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	UCapsuleComponent* Cap = GetCapsuleComponent();
	Cap->InitCapsuleSize(HuntDeerShape::CapsuleRadius, HuntDeerShape::CapsuleHalfHeight);
	// Bullets and sight traces use Visibility: let them through the capsule and stop on the body parts.
	Cap->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	Cap->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	// The skinned model (if imported) stands on the ground under the capsule. It was exported facing
	// +Y, so turn it to face the actor's +X. Hidden until BeginPlay finds the model.
	GetMesh()->SetVisibility(false);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetRelativeLocation(FVector(0, 0, -HuntDeerShape::CapsuleHalfHeight));
	GetMesh()->SetRelativeRotation(FRotator(0, -90, 0));
	// Distant deer animate at a lower rate, and not at all when off screen.
	GetMesh()->bEnableUpdateRateOptimizations = true;
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = true;
	Move->RotationRate = FRotator(0, 220, 0);
	Move->MaxWalkSpeed = 120.f;
	Move->MaxAcceleration = 900.f;
	Move->BrakingDecelerationWalking = 600.f;
	Move->MaxStepHeight = 50.f;
	Move->SetWalkableFloorAngle(50.f);
	bUseControllerRotationYaw = false;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cyl(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sph(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UStaticMesh* CubeM = Cube.Object;
	UStaticMesh* CylM = Cyl.Object;
	UStaticMesh* SphM = Sph.Object;

	// Visual root sits on the ground under the capsule; X forward.
	Visual = CreateDefaultSubobject<USceneComponent>(TEXT("Visual"));
	Visual->SetupAttachment(Cap);
	Visual->SetRelativeLocation(FVector(0, 0, -HuntDeerShape::CapsuleHalfHeight));

	// Torso (two overlapping shapes read better than one box), sizes in cm.
	// With the skinned model these are hidden and only used as hit geometry (sized to its body).
	AddPart(TEXT("Torso"), Visual, CubeM, FVector(0, 0, 88), FVector(120, 36, 50));
	AddPart(TEXT("Chest"), Visual, SphM, FVector(38, 0, 86), FVector(52, 40, 56));
	AddPart(TEXT("Haunch"), Visual, SphM, FVector(-45, 0, 90), FVector(50, 38, 46));
	AddPart(TEXT("Belly"), Visual, CubeM, FVector(0, 0, 70), FVector(90, 30, 10), FRotator::ZeroRotator, false);
	AddPart(TEXT("Tail"), Visual, CubeM, FVector(-72, 0, 100), FVector(8, 8, 14), FRotator(-30, 0, 0), false);

	// Legs swing about the hip/shoulder.
	const FVector Hips[4] = { FVector(42, 12, 72), FVector(42, -12, 72), FVector(-46, 12, 76), FVector(-46, -12, 76) };
	for (int32 i = 0; i < 4; ++i)
	{
		USceneComponent* Pivot = CreateDefaultSubobject<USceneComponent>(*FString::Printf(TEXT("LegPivot%d"), i));
		Pivot->SetupAttachment(Visual);
		Pivot->SetRelativeLocation(Hips[i]);
		LegPivots.Add(Pivot);
		const float Len = Hips[i].Z;
		AddPart(*FString::Printf(TEXT("Leg%d"), i), Pivot, CylM, FVector(0, 0, -Len * 0.5f), FVector(7, 7, Len), FRotator::ZeroRotator, false);
		AddPart(*FString::Printf(TEXT("Hoof%d"), i), Pivot, CubeM, FVector(2, 0, -Len + 3), FVector(9, 7, 6), FRotator::ZeroRotator, false);
	}

	// Neck and head pivot at the front of the chest.
	NeckPivot = CreateDefaultSubobject<USceneComponent>(TEXT("NeckPivot"));
	NeckPivot->SetupAttachment(Visual);
	NeckPivot->SetRelativeLocation(FVector(55, 0, 100));
	AddPart(TEXT("Neck"), NeckPivot, CylM, FVector(14, 0, 22), FVector(16, 16, 52), FRotator(-35, 0, 0));
	AddPart(TEXT("Head"), NeckPivot, CubeM, FVector(34, 0, 48), FVector(32, 15, 16), FRotator(-20, 0, 0));
	AddPart(TEXT("Muzzle"), NeckPivot, CubeM, FVector(50, 0, 42), FVector(10, 10, 10), FRotator(-20, 0, 0), false);
	AddPart(TEXT("EarL"), NeckPivot, CubeM, FVector(24, 9, 60), FVector(4, 10, 14), FRotator(0, 0, 30), false);
	AddPart(TEXT("EarR"), NeckPivot, CubeM, FVector(24, -9, 60), FVector(4, 10, 14), FRotator(0, 0, -30), false);
}

UStaticMeshComponent* AHuntDeer::AddPart(const TCHAR* Name, USceneComponent* Parent, UStaticMesh* Mesh, const FVector& Loc, const FVector& Size, const FRotator& Rot, bool bCollide)
{
	UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
	C->SetupAttachment(Parent);
	C->SetStaticMesh(Mesh);
	C->SetRelativeLocation(Loc);
	C->SetRelativeRotation(Rot);
	C->SetRelativeScale3D(Size / 100.f);   // basic shapes are 1 m
	C->SetCanEverAffectNavigation(false);
	if (bCollide)
	{
		// Query only: bullets, sight and the camera boom; never blocks movement.
		C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		C->SetCollisionResponseToAllChannels(ECR_Ignore);
		C->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	}
	else
	{
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	Parts.Add(C);
	return C;
}

void AHuntDeer::BeginPlay()
{
	Super::BeginPlay();
	if (HomeLocation.IsZero())
	{
		HomeLocation = GetActorLocation();
	}
	if (UHuntWorldSubsystem* Sub = GetWorld()->GetSubsystem<UHuntWorldSubsystem>())
	{
		Sub->RegisterDeer(this);
	}
	// Colour the stand-in: coat, pale belly and tail, dark hooves.
	for (UStaticMeshComponent* P : Parts)
	{
		if (!P->GetMaterial(0))
		{
			continue;
		}
		const FString N = P->GetName();
		const FLinearColor C = N.StartsWith(TEXT("Hoof")) || N.StartsWith(TEXT("Muzzle")) ? HuntDeerShape::Dark
			: (N == TEXT("Belly") || N == TEXT("Tail")) ? HuntDeerShape::Belly : HuntDeerShape::Coat;
		UMaterialInstanceDynamic* Mid = P->CreateDynamicMaterialInstance(0);
		if (Mid)
		{
			Mid->SetVectorParameterValue(TEXT("Color"), C);
		}
	}
	WeightKg = FMath::FRandRange(55.f, 95.f);
	LastBloodAt = GetActorLocation();
	UseModelIfAvailable();
}

void AHuntDeer::UseModelIfAvailable()
{
	USkeletalMesh* Model = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/ForestHunt/Models/Deer/SK_RedDeer.SK_RedDeer"));
	if (!Model)
	{
		return;
	}
	USkeletalMeshComponent* M = GetMesh();
	M->SetSkeletalMesh(Model);
	M->SetAnimInstanceClass(UHuntDeerAnimInstance::StaticClass());
	UHuntDeerAnimInstance* Anim = Cast<UHuntDeerAnimInstance>(M->GetAnimInstance());
	if (!Anim || !Anim->LoadClips())
	{
		UE_LOG(LogHunt, Warning, TEXT("%s: SK_RedDeer found but its animations are missing; keeping the stand-in"), *GetName());
		M->SetSkeletalMesh(nullptr);
		return;
	}
	M->SetVisibility(true);
	for (UStaticMeshComponent* P : Parts)
	{
		P->SetVisibility(false);   // still block Visibility traces: they are the hit geometry
	}
	bUsingModel = true;
}

void AHuntDeer::UpdateTickRate()
{
	// The visual/blood tick only needs full rate near the player; AI and movement tick on their own.
	float Interval = 0.f;
	if (FallAlpha < 0.f || FallAlpha >= 1.f)
	{
		if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
		{
			if (PC->PlayerCameraManager)
			{
				const float Dist = FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), GetActorLocation());
				Interval = Dist > 20000.f ? 0.25f : (Dist > 8000.f ? 0.1f : 0.f);
			}
		}
	}
	if (!FMath::IsNearlyEqual(GetActorTickInterval(), Interval))
	{
		SetActorTickInterval(Interval);
	}
}

void AHuntDeer::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UWorld* World = GetWorld())
	{
		if (UHuntWorldSubsystem* Sub = World->GetSubsystem<UHuntWorldSubsystem>())
		{
			Sub->UnregisterDeer(this);
		}
	}
	Super::EndPlay(Reason);
}

FVector AHuntDeer::LocalToWorld(const FVector& Local) const
{
	return Visual->GetComponentTransform().TransformPosition(Local);
}

FVector AHuntDeer::GetHeartLocation() const { return LocalToWorld(HeartOffset); }
FVector AHuntDeer::GetLungsLocation() const { return LocalToWorld(LungsOffset); }
FVector AHuntDeer::GetHeadLocation() const { return NeckPivot->GetComponentTransform().TransformPosition(FVector(34, 0, 48)); }
FVector AHuntDeer::GetFeetLocation() const { return Visual->GetComponentLocation(); }

EDeerState AHuntDeer::GetDeerState() const
{
	const AHuntDeerController* C = Cast<AHuntDeerController>(GetController());
	return C ? C->GetState() : (FallAlpha >= 0.f ? EDeerState::Dead : EDeerState::Graze);
}

FString AHuntDeer::GetDeerStateName() const
{
	return StaticEnum<EDeerState>()->GetNameStringByValue(static_cast<int64>(GetDeerState()));
}

float AHuntDeer::GetAwareness() const
{
	const AHuntDeerController* C = Cast<AHuntDeerController>(GetController());
	return C ? C->GetAwareness() : 0.f;
}

FString AHuntDeer::TakeBulletHit(const FVector& Point, const FVector& Dir, AActor* Shooter)
{
	// Which zone did the bullet's path cross? The path is a straight line through the body.
	auto Crosses = [&](const FVector& Centre, float Radius)
	{
		const FVector Closest = FMath::ClosestPointOnSegment(Centre, Point, Point + Dir * 200.f);
		return FVector::DistSquared(Closest, Centre) <= Radius * Radius;
	};
	FString Zone = TEXT("Body");
	if (Crosses(GetHeartLocation(), HeartRadius))
	{
		Zone = TEXT("Heart");
	}
	else if (Crosses(GetLungsLocation(), LungsRadius))
	{
		Zone = TEXT("Lungs");
	}
	LastHitZone = Zone;

	UHuntEffects::SpawnBloodSplat(this, Point, -Dir, 6.f);
	UHuntEffects::SpawnBloodDrop(this, Point + Dir * 60.f, 18.f);   // exit spray on the ground

	Bleed = Zone == TEXT("Body") ? 0.25f : 1.2f;
	if (AHuntDeerController* C = Cast<AHuntDeerController>(GetController()))
	{
		C->OnShot(Zone, Shooter ? Shooter->GetActorLocation() : Point - Dir * 1000.f);
	}
	UE_LOG(LogHunt, Log, TEXT("%s hit: %s"), *GetName(), *Zone);
	return Zone;
}

void AHuntDeer::HearNoise(const FVector& Location, float Distance01, AActor* Instigator, bool bGunshot)
{
	if (AHuntDeerController* C = Cast<AHuntDeerController>(GetController()))
	{
		C->OnHeard(Location, Distance01, bGunshot);
	}
}

void AHuntDeer::FallDead()
{
	if (FallAlpha < 0.f)
	{
		FallAlpha = 0.f;
		GetCharacterMovement()->StopMovementImmediately();
		GetCharacterMovement()->DisableMovement();
		Bleed = 0.f;
		UHuntEffects::SpawnBloodDrop(this, GetActorLocation(), 45.f);
	}
}

void AHuntDeer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateTickRate();

	// Legs: swing with ground speed.
	const float Speed = GetVelocity().Size2D();
	if (bUsingModel)
	{
		if (UHuntDeerAnimInstance* Anim = Cast<UHuntDeerAnimInstance>(GetMesh()->GetAnimInstance()))
		{
			Anim->Inputs.Speed = Speed;
			Anim->Inputs.bHeadDown = bHeadDown;
			Anim->Inputs.bDead = FallAlpha >= 0.f;
		}
	}
	if (FallAlpha < 0.f)
	{
		const float Stride = Speed > 500.f ? 150.f : 70.f;
		GaitPhase += DeltaSeconds * Speed / Stride * PI;
		const float Amp = FMath::Clamp(Speed / 300.f, 0.f, 1.f) * (Speed > 500.f ? 40.f : 22.f);
		const float Phases[4] = { 0.f, PI, PI * 0.5f, PI * 1.5f };
		for (int32 i = 0; i < LegPivots.Num(); ++i)
		{
			LegPivots[i]->SetRelativeRotation(FRotator(FMath::Sin(GaitPhase + Phases[i]) * Amp, 0, 0));
		}
	}

	// Neck: down to graze, up when alert, turned toward what it looks at.
	float TargetPitch = bHeadDown ? -62.f : (bLooking ? 8.f : 0.f);
	NeckPitch = FMath::FInterpTo(NeckPitch, TargetPitch, DeltaSeconds, 3.f);
	float Yaw = 0.f;
	if (bLooking && FallAlpha < 0.f)
	{
		const FVector Local = GetActorTransform().InverseTransformPosition(LookTarget);
		Yaw = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X)), -70.f, 70.f);
	}
	NeckPivot->SetRelativeRotation(FRotator(NeckPitch, Yaw, 0));

	// Blood trail while bleeding.
	if (Bleed > 0.f && FVector::Dist2D(GetActorLocation(), LastBloodAt) > 100.f / Bleed)
	{
		LastBloodAt = GetActorLocation();
		UHuntEffects::SpawnBloodDrop(this, GetActorLocation() + FMath::VRand() * 20.f, FMath::FRandRange(5.f, 12.f));
	}

	// Dropping over on its side (the model plays its death clip instead).
	if (bUsingModel && FallAlpha >= 0.f && FallAlpha < 1.f)
	{
		FallAlpha = 1.f;
		for (UStaticMeshComponent* P : Parts)
		{
			P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
	if (FallAlpha >= 0.f && FallAlpha < 1.f)
	{
		FallAlpha = FMath::Min(1.f, FallAlpha + DeltaSeconds * 1.6f);
		const float A = FMath::InterpEaseIn(0.f, 1.f, FallAlpha, 2.f);
		Visual->SetRelativeRotation(FRotator(0, 0, 82.f * A));
		Visual->SetRelativeLocation(FVector(0, 0, -HuntDeerShape::CapsuleHalfHeight + 20.f * A));
		NeckPitch = FMath::Lerp(NeckPitch, -20.f, A);
	}
}
