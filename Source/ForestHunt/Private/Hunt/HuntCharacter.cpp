#include "Hunt/HuntCharacter.h"

#include "Hunt/HuntDeer.h"
#include "Hunt/HuntLog.h"
#include "Hunt/HuntPlayerController.h"
#include "Hunt/HuntRifleComponent.h"
#include "Hunt/HuntWorldSubsystem.h"
#include "Animation/AnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "UnrealClient.h"

namespace HuntAssets
{
	const TCHAR* Body = TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple");
	const TCHAR* Anim = TEXT("/Game/Variant_Shooter/Anims/ABP_TP_Rifle.ABP_TP_Rifle_C");
	const TCHAR* AnimFallback = TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed_C");
	const TCHAR* Rifle = TEXT("/Game/Weapons/Rifle/Meshes/SM_Rifle.SM_Rifle");
	// "Hunting Rifle" by Charlie Tinley, CC BY 4.0 (Tools/unreal/import_hunt_models.py).
	const TCHAR* HuntingRifle = TEXT("/Game/ForestHunt/Models/Rifle/SM_HuntingRifle.SM_HuntingRifle");
	// Maps the hunting rifle into the template rifle's frame (barrel +Y, grip at the origin):
	// its barrel points -Y, it's normalised to 2 m long (real length about 1.1 m) and the grip sits 40 cm behind the centre.
	const FTransform HuntingRifleFix(FRotator(0, 180.f, 0), FVector(0, 30.f, 1.5f), FVector(0.56f));
}

AHuntCharacter::AHuntCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(34.f, 92.f);
	BaseEyeHeight = 70.f;
	CrouchedEyeHeight = 40.f;
	GetMesh()->SetRelativeLocationAndRotation(FVector(0, 0, -92.f), FRotator(0, -90.f, 0));
	GetMesh()->bCastHiddenShadow = true;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = true;
	Move->RotationRate = FRotator(0, 400.f, 0);
	Move->MaxWalkSpeed = WalkSpeed;
	Move->MaxWalkSpeedCrouched = CrouchSpeed;
	Move->GetNavAgentPropertiesRef().bCanCrouch = true;
	Move->SetCrouchedHalfHeight(58.f);
	Move->JumpZVelocity = 420.f;
	Move->AirControl = 0.2f;
	Move->BrakingDecelerationWalking = 1400.f;
	Move->SetWalkableFloorAngle(50.f);
	Move->MaxStepHeight = 50.f;
	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	Boom = CreateDefaultSubobject<USpringArmComponent>(TEXT("Boom"));
	Boom->SetupAttachment(GetCapsuleComponent());
	Boom->SetRelativeLocation(FVector(0, 0, BaseEyeHeight));
	Boom->TargetArmLength = ThirdPersonArm;
	Boom->SocketOffset = ThirdPersonOffset;
	Boom->bUsePawnControlRotation = true;
	Boom->bDoCollisionTest = true;
	Boom->ProbeSize = 10.f;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Boom, USpringArmComponent::SocketName);
	Camera->bUsePawnControlRotation = false;
	Camera->SetFieldOfView(ThirdPersonFOV);

	RifleThirdPerson = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RifleThirdPerson"));
	RifleThirdPerson->SetupAttachment(GetMesh());
	RifleThirdPerson->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	RifleFirstPerson = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RifleFirstPerson"));
	RifleFirstPerson->SetupAttachment(Camera);
	RifleFirstPerson->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RifleFirstPerson->SetOnlyOwnerSee(true);
	RifleFirstPerson->CastShadow = false;
	RifleFirstPerson->SetVisibility(false);

	Rifle = CreateDefaultSubobject<UHuntRifleComponent>(TEXT("Rifle"));
}

void AHuntCharacter::BeginPlay()
{
	Super::BeginPlay();

	// Free UE5 mannequin, rifle animation set and rifle from the engine templates
	// (copied into Content by Tools/unreal/setup_hunt_assets.py). Blueprint children may override them.
	USkeletalMeshComponent* Body = GetMesh();
	if (!Body->GetSkeletalMeshAsset())
	{
		if (USkeletalMesh* M = LoadObject<USkeletalMesh>(nullptr, HuntAssets::Body, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			Body->SetSkeletalMeshAsset(M);
		}
	}
	if (!Body->GetAnimClass())
	{
		UClass* Anim = LoadObject<UClass>(nullptr, HuntAssets::Anim, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Anim)
		{
			Anim = LoadObject<UClass>(nullptr, HuntAssets::AnimFallback, nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		if (Anim)
		{
			Body->SetAnimInstanceClass(Anim);
		}
	}
	FTransform RifleFix = FTransform::Identity;
	UStaticMesh* RifleMesh = LoadObject<UStaticMesh>(nullptr, HuntAssets::HuntingRifle, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (RifleMesh)
	{
		RifleFix = HuntAssets::HuntingRifleFix;
	}
	else
	{
		RifleMesh = LoadObject<UStaticMesh>(nullptr, HuntAssets::Rifle, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	if (RifleMesh)
	{
		if (!RifleThirdPerson->GetStaticMesh())
		{
			RifleThirdPerson->SetStaticMesh(RifleMesh);
		}
		if (!RifleFirstPerson->GetStaticMesh())
		{
			RifleFirstPerson->SetStaticMesh(RifleMesh);
		}
	}
	const FName Socket = Body->DoesSocketExist(TEXT("HandGrip_R")) ? FName(TEXT("HandGrip_R")) : FName(TEXT("hand_r"));
	RifleThirdPerson->AttachToComponent(Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale, Socket);
	RifleThirdPerson->SetRelativeTransform(RifleFix);
	// First-person rifle (iron-sight view): barrel along the view, held low and to the right.
	RifleFirstPerson->SetRelativeTransform(RifleFix * FTransform(FRotator(0, -90.f, 0), FVector(22.f, 9.f, -16.f)));

	LastLocation = GetActorLocation();
	// Hold still until the landscape under us has streamed in (World Partition), then stand on it.
	bWaitingForGround = true;
	GetCharacterMovement()->DisableMovement();
}

// --- Input ---------------------------------------------------------------------------------

namespace HuntInput
{
	UInputAction* Action(UObject* Outer, const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* A = NewObject<UInputAction>(Outer, Name);
		A->ValueType = Type;
		return A;
	}

	template <typename T>
	T* Mod(UInputMappingContext* Ctx, FEnhancedActionKeyMapping& Map)
	{
		T* M = NewObject<T>(Ctx);
		Map.Modifiers.Add(M);
		return M;
	}

	void StickDeadZone(UInputMappingContext* Ctx, FEnhancedActionKeyMapping& Map, float Lower, float Exponent)
	{
		UInputModifierDeadZone* D = Mod<UInputModifierDeadZone>(Ctx, Map);
		D->LowerThreshold = Lower;
		D->UpperThreshold = 0.98f;
		D->Type = EDeadZoneType::Radial;
		if (Exponent != 1.f)
		{
			Mod<UInputModifierResponseCurveExponential>(Ctx, Map)->CurveExponent = FVector(Exponent, Exponent, 1.f);
		}
	}
}

void AHuntCharacter::BuildInput()
{
	using namespace HuntInput;
	Mapping = NewObject<UInputMappingContext>(this, TEXT("IMC_Hunt"));

	IA_Move = Action(this, TEXT("IA_Move"), EInputActionValueType::Axis2D);
	IA_LookMouse = Action(this, TEXT("IA_LookMouse"), EInputActionValueType::Axis2D);
	IA_LookStick = Action(this, TEXT("IA_LookStick"), EInputActionValueType::Axis2D);
	IA_Aim = Action(this, TEXT("IA_Aim"), EInputActionValueType::Boolean);
	IA_Fire = Action(this, TEXT("IA_Fire"), EInputActionValueType::Boolean);
	IA_Reload = Action(this, TEXT("IA_Reload"), EInputActionValueType::Boolean);
	IA_Crouch = Action(this, TEXT("IA_Crouch"), EInputActionValueType::Boolean);
	IA_Jump = Action(this, TEXT("IA_Jump"), EInputActionValueType::Boolean);
	IA_Interact = Action(this, TEXT("IA_Interact"), EInputActionValueType::Boolean);
	IA_Binoculars = Action(this, TEXT("IA_Binoculars"), EInputActionValueType::Boolean);
	IA_Breath = Action(this, TEXT("IA_Breath"), EInputActionValueType::Boolean);
	IA_Scope = Action(this, TEXT("IA_Scope"), EInputActionValueType::Boolean);
	IA_Zoom = Action(this, TEXT("IA_Zoom"), EInputActionValueType::Axis1D);

	UInputMappingContext* C = Mapping;

	// Move: WASD (keys give 1D values; swizzle/negate into a 2D vector, X = right, Y = forward).
	C->MapKey(IA_Move, EKeys::D);
	Mod<UInputModifierNegate>(C, C->MapKey(IA_Move, EKeys::A));
	Mod<UInputModifierSwizzleAxis>(C, C->MapKey(IA_Move, EKeys::W))->Order = EInputAxisSwizzle::YXZ;
	{
		FEnhancedActionKeyMapping& S = C->MapKey(IA_Move, EKeys::S);
		Mod<UInputModifierSwizzleAxis>(C, S)->Order = EInputAxisSwizzle::YXZ;
		Mod<UInputModifierNegate>(C, S);
	}
	StickDeadZone(C, C->MapKey(IA_Move, EKeys::Gamepad_Left2D), 0.18f, 1.f);

	// Look: raw mouse; right stick with a radial dead zone and an exponential curve for fine aim.
	C->MapKey(IA_LookMouse, EKeys::Mouse2D);
	StickDeadZone(C, C->MapKey(IA_LookStick, EKeys::Gamepad_Right2D), 0.12f, 2.2f);

	// Buttons (DualShock 4 names in the comments).
	C->MapKey(IA_Aim, EKeys::RightMouseButton);
	C->MapKey(IA_Aim, EKeys::Gamepad_LeftTrigger);          // L2
	C->MapKey(IA_Fire, EKeys::LeftMouseButton);
	C->MapKey(IA_Fire, EKeys::Gamepad_RightTrigger);        // R2
	C->MapKey(IA_Reload, EKeys::R);
	C->MapKey(IA_Reload, EKeys::Gamepad_RightShoulder);     // R1
	C->MapKey(IA_Crouch, EKeys::C);
	C->MapKey(IA_Crouch, EKeys::LeftControl);
	C->MapKey(IA_Crouch, EKeys::Gamepad_FaceButton_Right);  // Circle
	C->MapKey(IA_Jump, EKeys::SpaceBar);
	C->MapKey(IA_Jump, EKeys::Gamepad_FaceButton_Bottom);   // Cross
	C->MapKey(IA_Interact, EKeys::E);
	C->MapKey(IA_Interact, EKeys::Gamepad_FaceButton_Left); // Square
	C->MapKey(IA_Binoculars, EKeys::B);
	C->MapKey(IA_Binoculars, EKeys::Gamepad_FaceButton_Top);// Triangle
	C->MapKey(IA_Breath, EKeys::LeftShift);
	C->MapKey(IA_Breath, EKeys::Gamepad_LeftThumbstick);    // L3
	C->MapKey(IA_Scope, EKeys::T);
	C->MapKey(IA_Scope, EKeys::Gamepad_DPad_Up);
	C->MapKey(IA_Zoom, EKeys::MouseScrollUp);
	Mod<UInputModifierNegate>(C, C->MapKey(IA_Zoom, EKeys::MouseScrollDown));
	C->MapKey(IA_Zoom, EKeys::Gamepad_DPad_Right);
	Mod<UInputModifierNegate>(C, C->MapKey(IA_Zoom, EKeys::Gamepad_DPad_Left));
}

void AHuntCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	BuildInput();

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			Sub->ClearAllMappings();
			Sub->AddMappingContext(Mapping, 0);
		}
	}

	UEnhancedInputComponent* In = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!In)
	{
		UE_LOG(LogHunt, Error, TEXT("Enhanced Input is not the default input component class"));
		return;
	}
	In->BindAction(IA_Move, ETriggerEvent::Triggered, this, &AHuntCharacter::OnMove);
	In->BindAction(IA_LookMouse, ETriggerEvent::Triggered, this, &AHuntCharacter::OnLookMouse);
	In->BindAction(IA_LookStick, ETriggerEvent::Triggered, this, &AHuntCharacter::OnLookStick);
	In->BindAction(IA_Aim, ETriggerEvent::Started, this, &AHuntCharacter::OnAimStart);
	In->BindAction(IA_Aim, ETriggerEvent::Completed, this, &AHuntCharacter::OnAimStop);
	In->BindAction(IA_Fire, ETriggerEvent::Started, this, &AHuntCharacter::OnFire);
	In->BindAction(IA_Reload, ETriggerEvent::Started, this, &AHuntCharacter::OnReload);
	In->BindAction(IA_Crouch, ETriggerEvent::Started, this, &AHuntCharacter::OnCrouch);
	In->BindAction(IA_Jump, ETriggerEvent::Started, this, &AHuntCharacter::OnJump);
	In->BindAction(IA_Interact, ETriggerEvent::Started, this, &AHuntCharacter::OnInteract);
	In->BindAction(IA_Binoculars, ETriggerEvent::Started, this, &AHuntCharacter::OnBinocularsStart);
	In->BindAction(IA_Binoculars, ETriggerEvent::Completed, this, &AHuntCharacter::OnBinocularsStop);
	In->BindAction(IA_Breath, ETriggerEvent::Started, this, &AHuntCharacter::OnBreathStart);
	In->BindAction(IA_Breath, ETriggerEvent::Completed, this, &AHuntCharacter::OnBreathStop);
	In->BindAction(IA_Scope, ETriggerEvent::Started, this, &AHuntCharacter::OnScopeToggle);
	In->BindAction(IA_Zoom, ETriggerEvent::Started, this, &AHuntCharacter::OnZoom);
}

bool AHuntCharacter::UsingGamepad() const
{
	const AHuntPlayerController* PC = Cast<AHuntPlayerController>(GetController());
	return PC && PC->IsUsingGamepad();
}

void AHuntCharacter::OnMove(const FInputActionValue& V)
{
	const FVector2D In = V.Get<FVector2D>();
	if (!Controller)
	{
		return;
	}
	const FRotator Yaw(0, Controller->GetControlRotation().Yaw, 0);
	AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::X), In.Y);
	AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y), In.X);
	if (bRunToggle && In.Size() < 0.3f)
	{
		bRunToggle = false;   // gamepad run stops when the stick is let go
	}
}

void AHuntCharacter::AddLook(float YawDeg, float PitchDeg)
{
	if (!Controller)
	{
		return;
	}
	FRotator R = Controller->GetControlRotation();
	R.Yaw += YawDeg;
	R.Pitch = FMath::Clamp(FRotator::NormalizeAxis(R.Pitch + PitchDeg), -80.f, 80.f);
	Controller->SetControlRotation(R);
}

void AHuntCharacter::OnLookMouse(const FInputActionValue& V)
{
	// Scale with the field of view so a zoomed scope isn't twitchy.
	const float Scale = MouseDegreesPerCount * (Camera->FieldOfView / ThirdPersonFOV);
	const FVector2D In = V.Get<FVector2D>();
	AddLook(In.X * Scale, In.Y * Scale);
}

void AHuntCharacter::OnLookStick(const FInputActionValue& V)
{
	const float Dt = GetWorld()->GetDeltaSeconds();
	const float Scale = FMath::Pow(Camera->FieldOfView / ThirdPersonFOV, 0.9f);
	const FVector2D In = V.Get<FVector2D>();
	AddLook(In.X * StickDegreesPerSecond.X * Scale * Dt, In.Y * StickDegreesPerSecond.Y * Scale * Dt);
}

void AHuntCharacter::OnFire()
{
	if (bBinoculars || !Controller)
	{
		return;
	}
	if (Rifle->GetRounds() == 0 && !Rifle->IsReloading())
	{
		ShowMessage(UsingGamepad() ? TEXT("Empty - R1 to reload") : TEXT("Empty - R to reload"));
		return;
	}
	FVector Eye;
	FRotator Aim;
	const bool bAimed = bAiming && AimAlpha > 0.8f;
	if (bAimed)
	{
		Eye = Camera->GetComponentLocation();
		Aim = Camera->GetComponentRotation();
	}
	else
	{
		// From the hip: toward what the third-person camera centres on, with some spread.
		const FVector From = Camera->GetComponentLocation();
		const FVector Dir = Camera->GetForwardVector();
		FHitResult Hit;
		FCollisionQueryParams P(SCENE_QUERY_STAT(HuntHip), false, this);
		const FVector Target = GetWorld()->LineTraceSingleByChannel(Hit, From, From + Dir * 100000.f, ECC_Visibility, P) ? Hit.ImpactPoint : From + Dir * 100000.f;
		Eye = GetPawnViewLocation();
		Aim = (Target - Eye).Rotation() + FRotator(FMath::FRandRange(-1.5f, 1.5f), FMath::FRandRange(-1.5f, 1.5f), 0);
	}
	if (Rifle->Fire(Eye, Aim, bScope && bAimed) == 0)
	{
		return;
	}
	if (!bTestNoSway)
	{
		Recoil += FRotator(bAimed ? 3.5f : 5.f, FMath::FRandRange(-0.8f, 0.8f), 0);
		AddLook(FMath::FRandRange(-0.2f, 0.2f), 0.6f);   // a little muzzle rise stays
	}
	if (AHuntPlayerController* PC = Cast<AHuntPlayerController>(GetController()))
	{
		PC->PlayShotRumble();
	}
}

void AHuntCharacter::OnReload()
{
	if (Rifle->StartReload())
	{
		ShowMessage(TEXT("Reloading"));
	}
}

void AHuntCharacter::OnCrouch()
{
	if (bIsCrouched)
	{
		UnCrouch();
	}
	else
	{
		bRunning = bRunToggle = false;
		Crouch();
	}
}

void AHuntCharacter::OnJump()
{
	if (bIsCrouched)
	{
		UnCrouch();
		return;
	}
	if (!bAiming)
	{
		Jump();
	}
}

void AHuntCharacter::OnBinocularsStart()
{
	bBinoculars = true;
	bRunning = bRunToggle = false;
}

void AHuntCharacter::OnBreathStart()
{
	if (bAiming || bBinoculars)
	{
		if (Breath > 0.1f && BreathPenalty <= 0.f)
		{
			bHoldingBreath = true;
		}
		return;
	}
	if (UsingGamepad())
	{
		bRunToggle = !bRunToggle;
	}
	else
	{
		bRunning = true;
	}
	if (bIsCrouched)
	{
		UnCrouch();
	}
}

void AHuntCharacter::OnBreathStop()
{
	bHoldingBreath = false;
	if (!UsingGamepad())
	{
		bRunning = false;
	}
}

void AHuntCharacter::OnZoom(const FInputActionValue& V)
{
	const float D = V.Get<float>();
	if (D > 0.f)
	{
		ZoomIndex = FMath::Min(ZoomIndex + 1, ScopeZooms.Num() - 1);
	}
	else if (D < 0.f)
	{
		ZoomIndex = FMath::Max(ZoomIndex - 1, 0);
	}
}

void AHuntCharacter::OnInteract()
{
	if (AHuntDeer* Deer = FindTaggableDeer())
	{
		Deer->Tags.Add(TEXT("Tagged"));
		ShowMessage(FString::Printf(TEXT("Deer tagged: %.0f kg, %s shot"), Deer->WeightKg, *Deer->GetLastHitZone().ToLower()));
	}
}

AHuntDeer* AHuntCharacter::FindTaggableDeer() const
{
	if (const UHuntWorldSubsystem* Sub = GetWorld()->GetSubsystem<UHuntWorldSubsystem>())
	{
		for (const TWeakObjectPtr<AHuntDeer>& W : Sub->GetDeer())
		{
			AHuntDeer* D = W.Get();
			if (D && D->IsDead() && !D->ActorHasTag(TEXT("Tagged")) && FVector::Dist2D(D->GetActorLocation(), GetActorLocation()) < 300.f)
			{
				return D;
			}
		}
	}
	return nullptr;
}

// --- Per-frame -----------------------------------------------------------------------------

float AHuntCharacter::GetZoom() const
{
	if (bBinoculars)
	{
		return BinocularZoom;
	}
	return bScope && ScopeZooms.Num() ? ScopeZooms[FMath::Clamp(ZoomIndex, 0, ScopeZooms.Num() - 1)] : 1.f;
}

float AHuntCharacter::ViewFOV() const
{
	if (!bBinoculars && !bScope)
	{
		return IronSightFOV;
	}
	const float Half = FMath::DegreesToRadians(ThirdPersonFOV * 0.5f);
	return 2.f * FMath::RadiansToDegrees(FMath::Atan(FMath::Tan(Half) / GetZoom()));
}

float AHuntCharacter::GetVisibilityFactor() const
{
	float F = bIsCrouched ? 0.45f : 1.f;
	const float Speed = GetVelocity().Size2D();
	F *= 1.f + FMath::Min(Speed / 200.f, 1.5f);
	return F;
}

void AHuntCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	MessageAge += DeltaSeconds;

	if (bWaitingForGround)
	{
		GroundWait += DeltaSeconds;
		FVector Ground;
		const UHuntWorldSubsystem* Sub = GetWorld()->GetSubsystem<UHuntWorldSubsystem>();
		if (Sub && Sub->GroundAt(FVector2D(GetActorLocation()), Ground))
		{
			SetActorLocation(Ground + FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 5.f), false, nullptr, ETeleportType::TeleportPhysics);
			GetCharacterMovement()->SetMovementMode(MOVE_Walking);
			bWaitingForGround = false;
			LastLocation = GetActorLocation();
			UE_LOG(LogHunt, Log, TEXT("Hunter on the ground at %s after %.1f s"), *GetActorLocation().ToCompactString(), GroundWait);
		}
	}

	const bool bViewing = bAiming || bBinoculars;
	bRunning = (bRunning || bRunToggle) && !bViewing && !bIsCrouched;
	if (!UsingGamepad() && !bRunning)
	{
		bRunToggle = false;
	}
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = bViewing ? AimMoveSpeed : (bRunning || bRunToggle ? RunSpeed : WalkSpeed);
	Move->MaxWalkSpeedCrouched = bViewing ? AimMoveSpeed * 0.6f : CrouchSpeed;
	// Face the aim while aiming; face the direction of travel otherwise.
	bUseControllerRotationYaw = bViewing;
	Move->bOrientRotationToMovement = !bViewing;

	const float Speed = GetVelocity().Size2D();
	Exertion = FMath::Clamp(Exertion + DeltaSeconds * (Speed > WalkSpeed * 1.5f ? 0.12f : -0.08f), 0.f, 1.f);

	// Breath: holding drains it; running out forces a gasp and a few shaky seconds.
	if (bHoldingBreath)
	{
		Breath -= DeltaSeconds / BreathHoldSeconds;
		if (Breath <= 0.f)
		{
			Breath = 0.f;
			bHoldingBreath = false;
			BreathPenalty = 3.f;
		}
	}
	else
	{
		Breath = FMath::Min(1.f, Breath + DeltaSeconds / 4.f);
		BreathPenalty = FMath::Max(0.f, BreathPenalty - DeltaSeconds);
	}

	UpdateCamera(DeltaSeconds);
	UpdateSway(DeltaSeconds);
	UpdateFootsteps(DeltaSeconds);
}

void AHuntCharacter::UpdateCamera(float Dt)
{
	const bool bViewing = bAiming || bBinoculars;
	AimAlpha = FMath::FInterpConstantTo(AimAlpha, bViewing ? 1.f : 0.f, Dt, AimBlendSpeed * 0.5f);
	const float A = FMath::SmoothStep(0.f, 1.f, AimAlpha);

	Boom->TargetArmLength = FMath::Lerp(ThirdPersonArm, 0.f, A);
	Boom->SocketOffset = FMath::Lerp(ThirdPersonOffset, FVector(0, 0, 0), A);
	Boom->bDoCollisionTest = A < 0.95f;
	const float EyeZ = FMath::FInterpTo(Boom->GetRelativeLocation().Z, BaseEyeHeight, Dt, 10.f);
	Boom->SetRelativeLocation(FVector(0, 0, EyeZ));
	Camera->SetFieldOfView(FMath::Lerp(ThirdPersonFOV, ViewFOV(), A));

	// First person: hide the body (it still casts its shadow) and show the held rifle for iron sights.
	const bool bFirstPerson = A > 0.85f;
	if (bFirstPerson != bBodyHidden)
	{
		bBodyHidden = bFirstPerson;
		GetMesh()->SetOwnerNoSee(bFirstPerson);
		RifleThirdPerson->SetOwnerNoSee(bFirstPerson);
	}
	RifleFirstPerson->SetVisibility(bFirstPerson && !bScope && !bBinoculars);
}

void AHuntCharacter::UpdateSway(float Dt)
{
	SwayTime += Dt;
	float Amp = SwayDegrees * (bIsCrouched ? 0.5f : 1.f);
	Amp *= 1.f + GetVelocity().Size2D() / 150.f;
	Amp *= 1.f + Exertion * 1.5f;
	Amp *= bHoldingBreath ? 0.12f : (BreathPenalty > 0.f ? 2.5f : 1.f);
	if (bBinoculars)
	{
		Amp *= 0.5f;
	}
	if (bTestNoSway)
	{
		Amp = 0.f;
	}
	const FRotator Target(
		Amp * (FMath::PerlinNoise1D(SwayTime * 0.45f) + 0.3f * FMath::Sin(SwayTime * 1.2f)),
		Amp * 1.3f * FMath::PerlinNoise1D(SwayTime * 0.33f + 40.f),
		0.f);
	Sway = FMath::RInterpTo(Sway, Target, Dt, 4.f);
	Recoil = bTestNoSway ? FRotator::ZeroRotator : FMath::RInterpTo(Recoil, FRotator::ZeroRotator, Dt, 5.f);
	Camera->SetRelativeRotation(Sway * AimAlpha + Recoil);
}

void AHuntCharacter::UpdateFootsteps(float Dt)
{
	const FVector Now = GetActorLocation();
	if (GetCharacterMovement()->IsMovingOnGround())
	{
		StepDistance += FVector::Dist2D(Now, LastLocation);
	}
	LastLocation = Now;
	if (StepDistance < 75.f)
	{
		return;
	}
	StepDistance = 0.f;
	// How far a footstep carries: crouched 5 m, walking 20 m, running 60 m.
	const float Speed = GetVelocity().Size2D();
	float Radius = bIsCrouched ? 500.f : (Speed > WalkSpeed * 1.5f ? 6000.f : 2000.f);
	if (bAiming)
	{
		Radius *= 0.5f;
	}
	if (UHuntWorldSubsystem* Sub = GetWorld()->GetSubsystem<UHuntWorldSubsystem>())
	{
		Sub->ReportNoise(Now, Radius, this, false);
	}
}

// --- Test hooks ----------------------------------------------------------------------------

void AHuntCharacter::TestSetAiming(bool bAim, bool bUseScope, int32 ZoomStep)
{
	bAiming = bAim;
	bScope = bUseScope;
	ZoomIndex = FMath::Clamp(ZoomStep, 0, ScopeZooms.Num() - 1);
}

void AHuntCharacter::TestSetCrouch(bool bCrouch)
{
	if (bCrouch) { Crouch(); } else { UnCrouch(); }
}

void AHuntCharacter::TestTeleport(FVector2D XY, float Yaw, float Z)
{
	SetActorLocation(FVector(XY.X, XY.Y, Z + 150.f), false, nullptr, ETeleportType::TeleportPhysics);
	GetCharacterMovement()->DisableMovement();
	bWaitingForGround = true;
	GroundWait = 0.f;
	if (Controller)
	{
		Controller->SetControlRotation(FRotator(0, Yaw, 0));
	}
}

void AHuntCharacter::TestSetView(FRotator ControlRotation)
{
	if (Controller)
	{
		Controller->SetControlRotation(ControlRotation);
	}
}

int32 AHuntCharacter::TestFireAt(FVector Target)
{
	if (!Controller)
	{
		return 0;
	}
	// The eye is where the camera will be when fully aimed (arm length 0 at the boom origin).
	const FVector Eye = Boom->GetComponentLocation();
	const FRotator Aim = (Target - Eye).Rotation();
	Controller->SetControlRotation(Aim);
	Rifle->Refill();
	const int32 Id = Rifle->Fire(Eye, Aim, bScope);
	UE_LOG(LogHunt, Log, TEXT("Test shot %d from %s at %s (%.1f m)"), Id, *Eye.ToCompactString(), *Target.ToCompactString(), FVector::Dist(Eye, Target) / 100.f);
	if (AHuntPlayerController* PC = Cast<AHuntPlayerController>(GetController()))
	{
		PC->PlayShotRumble();
	}
	return Id;
}

void AHuntCharacter::TestScreenshot(const FString& Path)
{
	FScreenshotRequest::RequestScreenshot(Path, true, false);
}
