#include "Hunt/HuntPlayerController.h"

#include "Hunt/HuntLog.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "InputKeyEventArgs.h"

void AHuntPlayerController::BeginPlay()
{
	Super::BeginPlay();
	DeviceHandle = IPlatformInputDeviceMapper::Get().GetOnInputDeviceConnectionChange().AddUObject(this, &AHuntPlayerController::OnDeviceChange);
	TArray<FInputDeviceId> Devices;
	IPlatformInputDeviceMapper::Get().GetAllConnectedInputDevices(Devices);
	UE_LOG(LogHunt, Log, TEXT("Input devices connected at start: %d"), Devices.Num());
}

void AHuntPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	IPlatformInputDeviceMapper::Get().GetOnInputDeviceConnectionChange().Remove(DeviceHandle);
	Super::EndPlay(Reason);
}

void AHuntPlayerController::OnDeviceChange(EInputDeviceConnectionState State, FPlatformUserId User, FInputDeviceId Device)
{
	UE_LOG(LogHunt, Log, TEXT("Input device %d %s"), Device.GetId(), State == EInputDeviceConnectionState::Connected ? TEXT("connected") : TEXT("disconnected"));
}

bool AHuntPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	// Small stick drift shouldn't flip the prompts; a real press or push does.
	const bool bPad = Params.Key.IsGamepadKey();
	const bool bMeaningful = Params.Key.IsAxis1D() || Params.Key.IsAxis2D() ? FMath::Abs(Params.AmountDepressed) > 0.4f : Params.Event == IE_Pressed;
	if (bMeaningful)
	{
		if (bPad && !bSeenGamepad)
		{
			bSeenGamepad = true;
			UE_LOG(LogHunt, Log, TEXT("Gamepad input received (%s)"), *Params.Key.ToString());
		}
		bGamepad = bPad;
	}
	return Super::InputKey(Params);
}

void AHuntPlayerController::PlayShotRumble()
{
	// A short hard kick on all motors, then a softer tail on the large ones.
	PlayDynamicForceFeedback(1.f, 0.12f, true, true, true, true);
	PlayDynamicForceFeedback(0.35f, 0.35f, true, false, true, false);
}
