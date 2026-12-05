#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "HuntDeerAnimInstance.generated.h"

class UAnimSequence;
class UHuntDeerAnimInstance;

/** Inputs the deer sets every frame (game thread). */
struct FHuntDeerAnimInputs
{
	float Speed = 0.f;        // ground speed, cm/s
	bool bHeadDown = false;   // grazing
	bool bDead = false;
};

/** Worker-thread side: advances clip times and blends the poses. */
struct FHuntDeerAnimProxy : public FAnimInstanceProxy
{
	FHuntDeerAnimProxy() = default;
	explicit FHuntDeerAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

protected:
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual void Update(float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	void Sample(const UAnimSequence* Seq, float Time, FPoseContext& Out) const;

	const UAnimSequence* Idle = nullptr;
	const UAnimSequence* Graze = nullptr;
	const UAnimSequence* Walk = nullptr;
	const UAnimSequence* Run = nullptr;
	const UAnimSequence* Death = nullptr;
	FHuntDeerAnimInputs In;

	float IdleTime = 0.f;
	float GrazeTime = 0.f;
	float GaitPhase = 0.f;    // shared 0..1 phase so walk and gallop stay in step while blending
	float DeathTime = 0.f;
	float GrazeAlpha = 0.f;
	float DeathAlpha = 0.f;
	float WalkWeight = 0.f;   // idle -> walk
	float RunWeight = 0.f;    // walk -> run
};

/**
 * Deer animation in plain C++ (no Anim Blueprint graph): idle, walk and gallop blended by ground
 * speed with play rates matched to the speed, a crossfade into grazing, and a death clip.
 * Clip ground speeds come from Tools/blender/rerig_tripo_deer.py.
 */
UCLASS(Transient)
class FORESTHUNT_API UHuntDeerAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> IdleAnim;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> GrazeAnim;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> WalkAnim;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> RunAnim;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> DeathAnim;

	FHuntDeerAnimInputs Inputs;

	/** Loads the five clips from /Game/ForestHunt/Models/Deer. False if any is missing. */
	bool LoadClips();

	static constexpr float WalkClipSpeed = 98.f;    // cm/s covered by one walk loop
	static constexpr float RunClipSpeed = 867.f;    // cm/s covered by one gallop loop

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FHuntDeerAnimProxy(this); }
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override { delete InProxy; }
};
