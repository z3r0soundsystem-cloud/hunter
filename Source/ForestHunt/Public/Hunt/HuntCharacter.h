#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "InputActionValue.h"
#include "HuntCharacter.generated.h"

class UCameraComponent;
class USpringArmComponent;
class UStaticMeshComponent;
class UHuntRifleComponent;
class UInputAction;
class UInputMappingContext;
class AHuntDeer;

/**
 * The hunter. Third person (spring arm) while walking, running and crouching; holding aim blends
 * the camera into the eye for first person through the scope (3-9x) or iron sights.
 * Holding breath while aiming steadies the sway for a few seconds.
 *
 * Input (Enhanced Input, built in code so it needs no assets), keyboard/mouse and DualShock 4:
 *   Move WASD / left stick, look mouse / right stick, aim RMB / L2, fire LMB / R2, reload R / R1,
 *   crouch C / Circle, jump Space / Cross, interact E / Square, binoculars B / Triangle,
 *   run (hold) or hold breath while aiming Shift / L3, scope or iron sights T / D-pad up,
 *   zoom mouse wheel / D-pad left-right.
 */
UCLASS()
class FORESTHUNT_API AHuntCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AHuntCharacter();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	// --- State the HUD and the deer read ----------------------------------
	UFUNCTION(BlueprintPure, Category = "Hunt") bool IsAiming() const { return bAiming; }
	UFUNCTION(BlueprintPure, Category = "Hunt") float GetAimAlpha() const { return AimAlpha; }
	UFUNCTION(BlueprintPure, Category = "Hunt") bool IsScoped() const { return bScope; }
	UFUNCTION(BlueprintPure, Category = "Hunt") float GetZoom() const;
	UFUNCTION(BlueprintPure, Category = "Hunt") bool IsUsingBinoculars() const { return bBinoculars; }
	UFUNCTION(BlueprintPure, Category = "Hunt") bool IsHoldingBreath() const { return bHoldingBreath; }
	UFUNCTION(BlueprintPure, Category = "Hunt") float GetBreath() const { return Breath; }
	UFUNCTION(BlueprintPure, Category = "Hunt") bool IsRunning() const { return bRunning; }
	UFUNCTION(BlueprintPure, Category = "Hunt") UHuntRifleComponent* GetRifle() const { return Rifle; }
	UFUNCTION(BlueprintPure, Category = "Hunt") UCameraComponent* GetCamera() const { return Camera; }
	/** How easy the hunter is to see: 1 standing still, less crouched, more when moving. */
	UFUNCTION(BlueprintPure, Category = "Hunt") float GetVisibilityFactor() const;
	/** A dead deer within reach (for the Interact prompt), or null. */
	AHuntDeer* FindTaggableDeer() const;
	const FString& GetMessage(float& OutAge) const { OutAge = MessageAge; return Message; }
	void ShowMessage(const FString& Text) { Message = Text; MessageAge = 0.f; }

	// --- Calls for scripted tests (Python) --------------------------------
	UFUNCTION(BlueprintCallable, Category = "Hunt|Test") void TestSetAiming(bool bAim, bool bUseScope = true, int32 ZoomStep = 1);
	/** Points the line of sight exactly at Target (no sway), then fires. Returns the shot id. */
	UFUNCTION(BlueprintCallable, Category = "Hunt|Test") int32 TestFireAt(FVector Target);
	UFUNCTION(BlueprintCallable, Category = "Hunt|Test") void TestSetCrouch(bool bCrouch);
	UFUNCTION(BlueprintCallable, Category = "Hunt|Test") void TestSetView(FRotator ControlRotation);
	/**
	 * Moves the hunter to XY at height Z (cm, roughly the ground; streaming centres on it), then waits
	 * there until the landscape has streamed in and stands on it.
	 */
	UFUNCTION(BlueprintCallable, Category = "Hunt|Test") void TestTeleport(FVector2D XY, float Yaw, float Z = 40000.f);
	/** Screenshot of the game view with the HUD (scope mask, prompts) to Path (.png). */
	UFUNCTION(BlueprintCallable, Category = "Hunt|Test") void TestScreenshot(const FString& Path);
	UFUNCTION(BlueprintPure, Category = "Hunt|Test") bool IsWaitingForGround() const { return bWaitingForGround; }
	/** Disables sway and recoil so a test aims exactly. */
	UPROPERTY(BlueprintReadWrite, Category = "Hunt|Test") bool bTestNoSway = false;

	// --- Tuning ------------------------------------------------------------
	UPROPERTY(EditAnywhere, Category = "Hunt|Camera") float ThirdPersonArm = 260.f;
	UPROPERTY(EditAnywhere, Category = "Hunt|Camera") FVector ThirdPersonOffset = FVector(0, 55, 15);
	UPROPERTY(EditAnywhere, Category = "Hunt|Camera") float ThirdPersonFOV = 80.f;
	UPROPERTY(EditAnywhere, Category = "Hunt|Camera") float IronSightFOV = 55.f;
	UPROPERTY(EditAnywhere, Category = "Hunt|Camera") float AimBlendSpeed = 7.f;
	UPROPERTY(EditAnywhere, Category = "Hunt|Camera") TArray<float> ScopeZooms = { 3.f, 6.f, 9.f };
	UPROPERTY(EditAnywhere, Category = "Hunt|Camera") float BinocularZoom = 8.f;
	UPROPERTY(EditAnywhere, Category = "Hunt|Input") float MouseDegreesPerCount = 0.08f;
	UPROPERTY(EditAnywhere, Category = "Hunt|Input") FVector2D StickDegreesPerSecond = FVector2D(170.f, 120.f);
	UPROPERTY(EditAnywhere, Category = "Hunt|Move") float WalkSpeed = 180.f;
	UPROPERTY(EditAnywhere, Category = "Hunt|Move") float RunSpeed = 550.f;
	UPROPERTY(EditAnywhere, Category = "Hunt|Move") float CrouchSpeed = 110.f;
	UPROPERTY(EditAnywhere, Category = "Hunt|Move") float AimMoveSpeed = 90.f;
	UPROPERTY(EditAnywhere, Category = "Hunt|Aim") float SwayDegrees = 0.45f;
	UPROPERTY(EditAnywhere, Category = "Hunt|Aim") float BreathHoldSeconds = 6.f;

private:
	void BuildInput();

	void OnMove(const FInputActionValue& V);
	void OnLookMouse(const FInputActionValue& V);
	void OnLookStick(const FInputActionValue& V);
	void OnAimStart() { bAiming = true; bRunning = false; }
	void OnAimStop() { bAiming = false; bHoldingBreath = false; }
	void OnFire();
	void OnReload();
	void OnCrouch();
	void OnJump();
	void OnInteract();
	void OnBinocularsStart();
	void OnBinocularsStop() { bBinoculars = false; }
	void OnBreathStart();
	void OnBreathStop();
	void OnScopeToggle() { bScope = !bScope; }
	void OnZoom(const FInputActionValue& V);

	void AddLook(float YawDeg, float PitchDeg);
	void UpdateCamera(float Dt);
	void UpdateSway(float Dt);
	void UpdateFootsteps(float Dt);
	bool UsingGamepad() const;
	float ViewFOV() const;

	UPROPERTY(VisibleAnywhere) TObjectPtr<USpringArmComponent> Boom;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Camera;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> RifleThirdPerson;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> RifleFirstPerson;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UHuntRifleComponent> Rifle;

	UPROPERTY() TObjectPtr<UInputMappingContext> Mapping;
	UPROPERTY() TObjectPtr<UInputAction> IA_Move;
	UPROPERTY() TObjectPtr<UInputAction> IA_LookMouse;
	UPROPERTY() TObjectPtr<UInputAction> IA_LookStick;
	UPROPERTY() TObjectPtr<UInputAction> IA_Aim;
	UPROPERTY() TObjectPtr<UInputAction> IA_Fire;
	UPROPERTY() TObjectPtr<UInputAction> IA_Reload;
	UPROPERTY() TObjectPtr<UInputAction> IA_Crouch;
	UPROPERTY() TObjectPtr<UInputAction> IA_Jump;
	UPROPERTY() TObjectPtr<UInputAction> IA_Interact;
	UPROPERTY() TObjectPtr<UInputAction> IA_Binoculars;
	UPROPERTY() TObjectPtr<UInputAction> IA_Breath;
	UPROPERTY() TObjectPtr<UInputAction> IA_Scope;
	UPROPERTY() TObjectPtr<UInputAction> IA_Zoom;

	bool bAiming = false;
	float AimAlpha = 0.f;
	bool bScope = true;
	int32 ZoomIndex = 0;
	bool bBinoculars = false;
	bool bHoldingBreath = false;
	float Breath = 1.f;           // 1 = full lungs
	float BreathPenalty = 0.f;    // seconds of shaky aim after running out of breath
	bool bRunning = false;
	bool bRunToggle = false;      // gamepad: L3 click toggles running
	float Exertion = 0.f;         // rises while running, makes the aim shaky
	float SwayTime = 0.f;
	FRotator Sway = FRotator::ZeroRotator;
	FRotator Recoil = FRotator::ZeroRotator;
	float StepDistance = 0.f;
	FVector LastLocation = FVector::ZeroVector;
	FString Message;
	float MessageAge = 100.f;
	bool bBodyHidden = false;
	bool bWaitingForGround = true;
	float GroundWait = 0.f;
};
