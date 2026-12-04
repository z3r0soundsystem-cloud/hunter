#include "Hunt/HuntEffects.h"

#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace HuntFx
{
	UMaterialInterface* Load(const TCHAR* Path)
	{
		return LoadObject<UMaterialInterface>(nullptr, Path, nullptr, LOAD_Quiet | LOAD_NoWarn);
	}
	UMaterialInterface* BulletHole() { static TWeakObjectPtr<UMaterialInterface> M; if (!M.IsValid()) M = Load(TEXT("/Game/ForestHunt/Materials/M_Decal_BulletHole.M_Decal_BulletHole")); return M.Get(); }
	UMaterialInterface* Blood() { static TWeakObjectPtr<UMaterialInterface> M; if (!M.IsValid()) M = Load(TEXT("/Game/ForestHunt/Materials/M_Decal_Blood.M_Decal_Blood")); return M.Get(); }
	UMaterialInterface* Dust() { static TWeakObjectPtr<UMaterialInterface> M; if (!M.IsValid()) M = Load(TEXT("/Game/ForestHunt/Materials/M_ImpactDust.M_ImpactDust")); return M.Get(); }

	void Decal(UWorld* World, UMaterialInterface* Mat, const FVector& Loc, const FVector& Normal, float Size, float Life)
	{
		if (!World || !Mat)
		{
			return;
		}
		// Decals project along their X axis: point it into the surface.
		FRotator Rot = (-Normal).Rotation();
		Rot.Roll = FMath::FRandRange(-180.f, 180.f);
		if (UDecalComponent* D = UGameplayStatics::SpawnDecalAtLocation(World, Mat, FVector(Size * 0.5f, Size, Size), Loc, Rot, Life))
		{
			D->SetFadeScreenSize(0.0005f);
		}
	}
}

AHuntImpactPuff::AHuntImpactPuff()
{
	PrimaryActorTick.bCanEverTick = true;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (Sphere.Succeeded())
	{
		Mesh->SetStaticMesh(Sphere.Object);
	}
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->CastShadow = false;
	Mesh->SetWorldScale3D(FVector(0.05f));
	InitialLifeSpan = 0.8f;
}

void AHuntImpactPuff::BeginPlay()
{
	Super::BeginPlay();
	if (UMaterialInterface* M = HuntFx::Dust())
	{
		Mid = UMaterialInstanceDynamic::Create(M, this);
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mesh->SetMaterial(0, Mid);
	}
}

void AHuntImpactPuff::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	const float T = FMath::Clamp(Age / 0.8f, 0.f, 1.f);
	SetActorScale3D(FVector(FMath::Lerp(0.08f, 0.6f, FMath::Sqrt(T))));
	AddActorWorldOffset(FVector(0, 0, 30.f * DeltaSeconds));
	if (Mid)
	{
		Mid->SetScalarParameterValue(TEXT("Opacity"), 0.6f * (1.f - T));
	}
}

void UHuntEffects::SpawnImpact(UObject* WorldContext, FVector Location, FVector Normal, bool bWood)
{
	UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull);
	if (!World)
	{
		return;
	}
	HuntFx::Decal(World, HuntFx::BulletHole(), Location, Normal, bWood ? 4.f : 7.f, 60.f);
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AHuntImpactPuff* Puff = World->SpawnActor<AHuntImpactPuff>(Location + Normal * 5.f, FRotator::ZeroRotator, P))
	{
		Puff->Color = bWood ? FLinearColor(0.45f, 0.33f, 0.2f) : FLinearColor(0.32f, 0.28f, 0.2f);
	}
}

void UHuntEffects::SpawnBloodDrop(UObject* WorldContext, FVector Location, float Size)
{
	UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull);
	if (!World)
	{
		return;
	}
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(HuntBlood), false);
	if (World->LineTraceSingleByChannel(Hit, Location + FVector(0, 0, 50), Location - FVector(0, 0, 300), ECC_WorldStatic, Params))
	{
		HuntFx::Decal(World, HuntFx::Blood(), Hit.ImpactPoint, Hit.ImpactNormal, Size, 600.f);
	}
}

void UHuntEffects::SpawnBloodSplat(UObject* WorldContext, FVector Location, FVector Normal, float Size)
{
	UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull);
	HuntFx::Decal(World, HuntFx::Blood(), Location, Normal, Size, 600.f);
}
