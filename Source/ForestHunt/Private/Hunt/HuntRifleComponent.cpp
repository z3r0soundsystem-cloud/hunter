#include "Hunt/HuntRifleComponent.h"

#include "Hunt/HuntWorldSubsystem.h"
#include "Engine/World.h"

UHuntRifleComponent::UHuntRifleComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UHuntRifleComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	BoltTimer = FMath::Max(0.f, BoltTimer - DeltaTime);
	if (ReloadTimer > 0.f)
	{
		ReloadTimer -= DeltaTime;
		if (ReloadTimer <= 0.f)
		{
			ReloadTimer = 0.f;
			Rounds += PendingReload;
			Reserve -= PendingReload;
			PendingReload = 0;
		}
	}
}

float UHuntRifleComponent::ZeroAngle(bool bScope) const
{
	// Small-angle solution: the bullet starts SightHeight below the line of sight and must rise
	// that much plus its gravity drop over the zero range.
	const float T = ZeroRange / MuzzleVelocity;
	const float Drop = 0.5f * UHuntWorldSubsystem::Gravity * T * T;
	return FMath::Atan((GetSightHeight(bScope) + Drop) / ZeroRange);
}

float UHuntRifleComponent::PredictOffsetAtRange(float Range, bool bScope) const
{
	const float A = ZeroAngle(bScope);
	const float Vx = MuzzleVelocity * FMath::Cos(A);
	const float T = Range / Vx;
	return -GetSightHeight(bScope) + Range * FMath::Tan(A) - 0.5f * UHuntWorldSubsystem::Gravity * T * T;
}

int32 UHuntRifleComponent::Fire(const FVector& Eye, const FRotator& AimRotation, bool bScope)
{
	UHuntWorldSubsystem* Sub = GetWorld()->GetSubsystem<UHuntWorldSubsystem>();
	if (!CanFire() || !Sub)
	{
		return 0;
	}
	const FRotationMatrix M(AimRotation);
	const FVector Fwd = M.GetUnitAxis(EAxis::X);
	const FVector Up = M.GetUnitAxis(EAxis::Z);
	const float H = GetSightHeight(bScope);
	const float A = ZeroAngle(bScope);
	const FVector Muzzle = Eye - Up * H + Fwd * 60.f;   // muzzle ~60 cm ahead of the eye
	const FVector Dir = (Fwd * FMath::Cos(A) + Up * FMath::Sin(A)).GetSafeNormal();

	--Rounds;
	BoltTimer = BoltTime;
	const int32 Id = Sub->FireBullet(GetOwner(), Eye, Muzzle, Dir * MuzzleVelocity, Eye + Fwd * ZeroRange);
	Sub->ReportNoise(Eye, ShotNoiseRadius, GetOwner(), true);
	return Id;
}

bool UHuntRifleComponent::StartReload()
{
	if (ReloadTimer > 0.f || Rounds >= MagazineSize || Reserve <= 0)
	{
		return false;
	}
	PendingReload = FMath::Min(MagazineSize - Rounds, Reserve);
	ReloadTimer = ReloadBaseTime + ReloadPerRound * PendingReload;
	return true;
}
