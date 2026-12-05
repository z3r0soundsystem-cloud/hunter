#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "HuntPlayerController.generated.h"

/** Tracks whether the last input came from a gamepad (for the HUD prompts) and plays rumble. */
UCLASS()
class FORESTHUNT_API AHuntPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;

	UFUNCTION(BlueprintPure, Category = "Hunt") bool IsUsingGamepad() const { return bGamepad; }
	UFUNCTION(BlueprintPure, Category = "Hunt") bool HasSeenGamepad() const { return bSeenGamepad; }
	void PlayShotRumble();

private:
	void OnDeviceChange(EInputDeviceConnectionState State, FPlatformUserId User, FInputDeviceId Device);

	bool bGamepad = false;
	bool bSeenGamepad = false;
	FDelegateHandle DeviceHandle;
};
