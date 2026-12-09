#include "Hunt/HuntWorldSubsystem.h"

#include "Hunt/HuntDeer.h"
#include "Hunt/HuntLog.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Hunt/HuntEffects.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "CollisionQueryParams.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/IConsoleManager.h"
#include "UObject/UObjectIterator.h"

static TAutoConsoleVariable<float> CVarHuntTreeCull(
	TEXT("hunt.TreeCullDistance"), 0.f,
	TEXT("Metres past which trees (instanced meshes saved with no cull distance) are not drawn. 0: never.\n")
	TEXT("Set per scalability level in DefaultScalability.ini (sg.ViewDistanceQuality)."),
	ECVF_Scalability);

namespace HuntWorld
{
	// The landscape is origin-centred and 4032 m square (Terrain/terrain.json).
	constexpr float HalfSizeCm = 201600.f;
	constexpr float BulletMaxAge = 3.f;     // s
	constexpr float BulletSubStep = 1.f / 240.f;
}

bool UHuntWorldSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UHuntWorldSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	MapBounds = FBox2D(FVector2D(-HuntWorld::HalfSizeCm), FVector2D(HuntWorld::HalfSizeCm));
	LoadMasks();
	WindYaw = FMath::FRandRange(0.f, 360.f);
	WindDir = FRotator(0, WindYaw, 0).Vector();
}

void UHuntWorldSubsystem::LoadMasks()
{
	// Written by Tools/terrain/make_gameplay_masks.py: "FHM1", int32 size, size*size meadow bytes, size*size forest bytes.
	// Row 0 is the -Y edge of the map, column 0 the -X edge (same as the heightmap import).
	const FString Path = FPaths::ProjectContentDir() / TEXT("ForestHunt/Data/HuntMasks.bin");
	TArray<uint8> Data;
	if (!FFileHelper::LoadFileToArray(Data, *Path) || Data.Num() < 8 || FMemory::Memcmp(Data.GetData(), "FHM1", 4) != 0)
	{
		UE_LOG(LogHunt, Warning, TEXT("Hunt masks not found at %s; deer spawn anywhere and sight ignores foliage."), *Path);
		return;
	}
	int32 Size = 0;
	FMemory::Memcpy(&Size, Data.GetData() + 4, 4);
	const int32 N = Size * Size;
	if (Size <= 0 || Data.Num() < 8 + 2 * N)
	{
		UE_LOG(LogHunt, Warning, TEXT("Hunt masks file is truncated"));
		return;
	}
	Meadow.SetNumUninitialized(N);
	Forest.SetNumUninitialized(N);
	FMemory::Memcpy(Meadow.GetData(), Data.GetData() + 8, N);
	FMemory::Memcpy(Forest.GetData(), Data.GetData() + 8 + N, N);
	MaskSize = Size;
	UE_LOG(LogHunt, Log, TEXT("Hunt masks loaded (%d x %d)"), Size, Size);
}

float UHuntWorldSubsystem::Sample(const TArray<uint8>& Mask, const FVector& L) const
{
	if (MaskSize <= 0)
	{
		return 0.f;
	}
	const FVector2D Size = MapBounds.GetSize();
	const float U = (L.X - MapBounds.Min.X) / Size.X * (MaskSize - 1);
	const float V = (L.Y - MapBounds.Min.Y) / Size.Y * (MaskSize - 1);
	if (U < 0 || V < 0 || U > MaskSize - 1 || V > MaskSize - 1)
	{
		return 0.f;
	}
	const int32 X0 = FMath::FloorToInt(U), Y0 = FMath::FloorToInt(V);
	const int32 X1 = FMath::Min(X0 + 1, MaskSize - 1), Y1 = FMath::Min(Y0 + 1, MaskSize - 1);
	const float FX = U - X0, FY = V - Y0;
	auto At = [&](int32 X, int32 Y) { return Mask[Y * MaskSize + X] / 255.f; };
	return FMath::Lerp(FMath::Lerp(At(X0, Y0), At(X1, Y0), FX), FMath::Lerp(At(X0, Y1), At(X1, Y1), FX), FY);
}

bool UHuntWorldSubsystem::GroundAt(const FVector2D& XY, FVector& OutGround) const
{
	// Landscape only: step through trees, rocks and anything else on top of it.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(HuntGround), false);
	FVector Top(XY.X, XY.Y, 100000.f);
	const FVector Bottom(XY.X, XY.Y, -100000.f);
	for (int32 i = 0; i < 12; ++i)
	{
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByChannel(Hit, Top, Bottom, ECC_WorldStatic, Params))
		{
			return false;
		}
		AActor* A = Hit.GetActor();
		if (A && A->GetClass()->GetName().Contains(TEXT("Landscape")))
		{
			OutGround = Hit.ImpactPoint;
			return true;
		}
		if (A)
		{
			Params.AddIgnoredActor(A);
		}
		else
		{
			Params.AddIgnoredComponent(Hit.GetComponent());
		}
	}
	return false;
}

void UHuntWorldSubsystem::SetWind(float YawDegrees, float SpeedMS, bool bLock)
{
	WindYaw = YawDegrees;
	WindDir = FRotator(0, YawDegrees, 0).Vector();
	WindSpeed = SpeedMS;
	bWindLocked = bLock;
}

void UHuntWorldSubsystem::ReportNoise(const FVector& Location, float Radius, AActor* Instigator, bool bGunshot)
{
	// Queued, not delivered at once: sound needs time to reach each deer, and a supersonic bullet
	// arrives before its own report does.
	FPendingNoise& N = Noises.AddDefaulted_GetRef();
	N.Location = Location;
	N.Radius = Radius;
	N.Instigator = Instigator;
	N.bGunshot = bGunshot;
}

void UHuntWorldSubsystem::DeliverNoises(float DeltaTime)
{
	constexpr float SpeedOfSound = 34300.f; // cm/s
	for (int32 n = Noises.Num() - 1; n >= 0; --n)
	{
		FPendingNoise& N = Noises[n];
		N.Age += DeltaTime;
		const float Front = FMath::Min(N.Age * SpeedOfSound, N.Radius);
		for (int32 i = Deer_.Num() - 1; i >= 0; --i)
		{
			AHuntDeer* D = Deer_[i].Get();
			if (!D)
			{
				Deer_.RemoveAtSwap(i);
				continue;
			}
			const float Dist = FVector::Dist(D->GetActorLocation(), N.Location);
			if (Dist <= Front && !N.Heard.Contains(D))
			{
				N.Heard.Add(D);
				D->HearNoise(N.Location, Dist / N.Radius, N.Instigator.Get(), N.bGunshot);
			}
		}
		if (Front >= N.Radius)
		{
			Noises.RemoveAtSwap(n);
		}
	}
}

void UHuntWorldSubsystem::ApplyTreeCull(float DeltaTime)
{
	// Streaming adds tree components all the time, so look for new ones once a second.
	TreeCullTimer -= DeltaTime;
	const float Metres = CVarHuntTreeCull.GetValueOnGameThread();
	if (TreeCullTimer > 0.f && Metres == AppliedTreeCull)
	{
		return;
	}
	TreeCullTimer = 1.f;
	const bool bChanged = Metres != AppliedTreeCull;
	AppliedTreeCull = Metres;
	static const FName Tag(TEXT("HuntTreeCull"));
	const int32 End = FMath::RoundToInt(Metres * 100.f);
	UWorld* World = GetWorld();
	for (TObjectIterator<UInstancedStaticMeshComponent> It; It; ++It)
	{
		UInstancedStaticMeshComponent* C = *It;
		if (C->GetWorld() != World || !C->IsRegistered())
		{
			continue;
		}
		const bool bOurs = C->ComponentTags.Contains(Tag);
		if (!bOurs && C->InstanceEndCullDistance != 0)
		{
			continue;   // ground cover, rocks, saplings: they keep their own cull distances
		}
		if (!bOurs)
		{
			C->ComponentTags.Add(Tag);
		}
		else if (!bChanged)
		{
			continue;
		}
		C->SetCullDistances(FMath::RoundToInt(End * 0.85f), End);
	}
}

void UHuntWorldSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	ApplyTreeCull(DeltaTime);

	// Wind: slowly wandering direction and gusts, unless a test locked it.
	WindTime += DeltaTime;
	if (!bWindLocked)
	{
		WindYaw += FMath::PerlinNoise1D(WindTime * 0.01f) * 8.f * DeltaTime;
		WindDir = FRotator(0, WindYaw, 0).Vector();
		WindSpeed = 3.f + 2.f * FMath::PerlinNoise1D(WindTime * 0.05f + 17.f);
	}

	// Bullets: exact constant-gravity steps, a line trace per sub-step.
	for (int32 i = Bullets.Num() - 1; i >= 0; --i)
	{
		bool bDone = false;
		float Remaining = DeltaTime;
		while (Remaining > KINDA_SMALL_NUMBER && !bDone)
		{
			const float Dt = FMath::Min(Remaining, HuntWorld::BulletSubStep);
			StepBullet(Bullets[i], Dt, bDone);
			Remaining -= Dt;
		}
		if (bDone)
		{
			Bullets.RemoveAtSwap(i);
		}
	}

	// Sounds after bullets, so a bullet resolves before any deer can react to the shot.
	DeliverNoises(DeltaTime);
}

int32 UHuntWorldSubsystem::FireBullet(AActor* Shooter, const FVector& Eye, const FVector& Muzzle, const FVector& Velocity, const FVector& AimPoint)
{
	FHuntBullet B;
	B.Position = B.Start = Muzzle;
	B.Velocity = Velocity;
	B.Shooter = Shooter;
	B.ShotId = NextShotId++;
	Bullets.Add(B);

	FHuntShotReport R;
	R.ShotId = B.ShotId;
	R.Eye = Eye;
	R.Muzzle = Muzzle;
	R.AimPoint = AimPoint;
	R.Zone = TEXT("None");
	Reports.Add(R);
	if (Reports.Num() > 32)
	{
		Reports.RemoveAt(0);
	}
	return B.ShotId;
}

void UHuntWorldSubsystem::StepBullet(FHuntBullet& B, float Dt, bool& bDone)
{
	const FVector G(0, 0, -Gravity);
	const FVector Next = B.Position + B.Velocity * Dt + 0.5f * G * Dt * Dt;

	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(HuntBullet), true);
	if (AActor* Shooter = B.Shooter.Get())
	{
		Params.AddIgnoredActor(Shooter);
	}
	Params.bReturnPhysicalMaterial = false;
	if (GetWorld()->LineTraceSingleByChannel(Hit, B.Position, Next, ECC_Visibility, Params))
	{
		const float Frac = FVector::Dist(B.Position, Hit.ImpactPoint) / FMath::Max(1.f, FVector::Dist(B.Position, Next));
		B.Age += Dt * Frac;
		ResolveImpact(B, Hit, (Next - B.Position).GetSafeNormal());
		bDone = true;
		return;
	}
	// Debug: report close passes by deer that weren't hits.
	for (const TWeakObjectPtr<AHuntDeer>& W : Deer_)
	{
		if (const AHuntDeer* D = W.Get())
		{
			const FVector C = D->GetHeartLocation();
			const FVector P = FMath::ClosestPointOnSegment(C, B.Position, Next);
			if (FVector::Dist(P, C) < 150.f)
			{
				UE_LOG(LogHunt, Verbose, TEXT("Shot %d passed %.0f cm from %s heart (heart %s, bullet %s -> %s) without a hit"),
					B.ShotId, FVector::Dist(P, C), *D->GetName(), *C.ToCompactString(), *B.Position.ToCompactString(), *Next.ToCompactString());
			}
		}
	}
	B.Position = Next;
	B.Velocity += G * Dt;
	B.Age += Dt;
	if (B.Age > HuntWorld::BulletMaxAge || B.Position.Z < -100000.f)
	{
		if (FHuntShotReport* R = FindReport(B.ShotId))
		{
			R->bResolved = true;
			R->FlightTime = B.Age;
			R->ImpactPoint = B.Position;
		}
		bDone = true;
	}
}

void UHuntWorldSubsystem::ResolveImpact(FHuntBullet& B, const FHitResult& Hit, const FVector& Dir)
{
	FHuntShotReport* R = FindReport(B.ShotId);
	FString Zone = TEXT("Terrain");
	AActor* HitActor = Hit.GetActor();

	if (AHuntDeer* Deer = Cast<AHuntDeer>(HitActor))
	{
		Zone = Deer->TakeBulletHit(Hit.ImpactPoint, Dir, B.Shooter.Get());
	}
	else
	{
		const bool bTree = Hit.Component.IsValid() && Hit.Component->IsA<UInstancedStaticMeshComponent>();
		Zone = bTree ? TEXT("Tree") : TEXT("Terrain");
		UHuntEffects::SpawnImpact(GetWorld(), Hit.ImpactPoint, Hit.ImpactNormal, bTree);
	}

	if (R)
	{
		R->bResolved = true;
		R->bHit = true;
		R->ImpactPoint = Hit.ImpactPoint;
		R->FlightTime = B.Age;
		R->Distance = FVector::Dist(B.Start, Hit.ImpactPoint);
		R->HitActor = HitActor ? HitActor->GetName() : FString();
		R->Zone = Zone;
		UE_LOG(LogHunt, Log, TEXT("Shot %d: %s at %.1f m, %.3f s (%s)"), R->ShotId, *Zone, R->Distance / 100.f, R->FlightTime, *R->HitActor);
	}
}

FHuntShotReport* UHuntWorldSubsystem::FindReport(int32 ShotId)
{
	return Reports.FindByPredicate([ShotId](const FHuntShotReport& R) { return R.ShotId == ShotId; });
}

FHuntShotReport UHuntWorldSubsystem::GetShotReport(int32 ShotId) const
{
	const FHuntShotReport* R = Reports.FindByPredicate([ShotId](const FHuntShotReport& X) { return X.ShotId == ShotId; });
	return R ? *R : FHuntShotReport();
}

FHuntShotReport UHuntWorldSubsystem::GetLastShotReport() const
{
	return Reports.Num() ? Reports.Last() : FHuntShotReport();
}

void UHuntWorldSubsystem::RegisterDeer(AHuntDeer* Deer)
{
	Deer_.AddUnique(Deer);
}

void UHuntWorldSubsystem::UnregisterDeer(AHuntDeer* Deer)
{
	Deer_.Remove(Deer);
}

UHuntWorldSubsystem* UHuntWorldSubsystem::GetHuntSubsystem(UObject* WorldContext)
{
	UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull);
	return World ? World->GetSubsystem<UHuntWorldSubsystem>() : nullptr;
}
