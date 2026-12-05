#include "Hunt/HuntDeerAnimInstance.h"

#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "AnimationRuntime.h"

bool UHuntDeerAnimInstance::LoadClips()
{
	auto Load = [](const TCHAR* Name)
	{
		return LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/ForestHunt/Models/Deer/A_RedDeer_%s.A_RedDeer_%s"), Name, Name));
	};
	IdleAnim = Load(TEXT("Idle"));
	GrazeAnim = Load(TEXT("Graze"));
	WalkAnim = Load(TEXT("Walk"));
	RunAnim = Load(TEXT("Run"));
	DeathAnim = Load(TEXT("Death"));
	return IdleAnim && GrazeAnim && WalkAnim && RunAnim && DeathAnim;
}

void FHuntDeerAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	const UHuntDeerAnimInstance* A = CastChecked<UHuntDeerAnimInstance>(InAnimInstance);
	Idle = A->IdleAnim;
	Graze = A->GrazeAnim;
	Walk = A->WalkAnim;
	Run = A->RunAnim;
	Death = A->DeathAnim;
	In = A->Inputs;
}

void FHuntDeerAnimProxy::Update(float Dt)
{
	if (!Idle || !Graze || !Walk || !Run || !Death)
	{
		return;
	}
	const float Speed = In.Speed;
	// Idle -> walk over 10..90 cm/s, walk -> gallop over 300..800 cm/s.
	const float TargetWalk = FMath::GetMappedRangeValueClamped(FVector2f(10.f, 90.f), FVector2f(0.f, 1.f), Speed);
	const float TargetRun = FMath::GetMappedRangeValueClamped(FVector2f(300.f, 800.f), FVector2f(0.f, 1.f), Speed);
	WalkWeight = FMath::FInterpTo(WalkWeight, TargetWalk, Dt, 8.f);
	RunWeight = FMath::FInterpTo(RunWeight, TargetRun, Dt, 6.f);

	// Shared gait phase: cycles per second blended between the two gaits, each at a play rate
	// that matches the ground speed (so the hooves don't skate much).
	const float WalkRate = FMath::Clamp(Speed / UHuntDeerAnimInstance::WalkClipSpeed, 0.6f, 2.0f);
	const float RunRate = FMath::Clamp(Speed / UHuntDeerAnimInstance::RunClipSpeed, 0.6f, 1.6f);
	const float Hz = FMath::Lerp(WalkRate / Walk->GetPlayLength(), RunRate / Run->GetPlayLength(), RunWeight);
	GaitPhase = FMath::Fmod(GaitPhase + Dt * Hz, 1.f);

	IdleTime = FMath::Fmod(IdleTime + Dt, Idle->GetPlayLength());
	GrazeTime = FMath::Fmod(GrazeTime + Dt, Graze->GetPlayLength());
	const bool bGraze = In.bHeadDown && Speed < 60.f;
	GrazeAlpha = FMath::FInterpConstantTo(GrazeAlpha, bGraze ? 1.f : 0.f, Dt, 1.0f);

	if (In.bDead)
	{
		DeathAlpha = FMath::FInterpConstantTo(DeathAlpha, 1.f, Dt, 5.f);
		DeathTime = FMath::Min(DeathTime + Dt, Death->GetPlayLength());
	}
}

void FHuntDeerAnimProxy::Sample(const UAnimSequence* Seq, float Time, FPoseContext& Out) const
{
	FAnimationPoseData Data(Out);
	Seq->GetAnimationPose(Data, FAnimExtractContext(double(Time), false));
}

bool FHuntDeerAnimProxy::Evaluate(FPoseContext& Output)
{
	if (!Idle || !Graze || !Walk || !Run || !Death)
	{
		Output.ResetToRefPose();
		return true;
	}
	auto Blend = [](FPoseContext& A, FPoseContext& B, float WeightOfB, FPoseContext& Out)
	{
		FAnimationPoseData DA(A), DB(B), DO(Out);
		FAnimationRuntime::BlendTwoPosesTogether(DA, DB, 1.f - WeightOfB, DO);
	};
	auto SmoothW = [](float W) { return W * W * (3.f - 2.f * W); };

	// Locomotion: walk/gallop at the shared phase, then idle under it.
	FPoseContext Loco(this), Tmp(this), Tmp2(this);
	Sample(Walk, GaitPhase * Walk->GetPlayLength(), Loco);
	if (RunWeight > 0.001f)
	{
		Sample(Run, GaitPhase * Run->GetPlayLength(), Tmp);
		Blend(Loco, Tmp, SmoothW(RunWeight), Tmp2);
		Loco.Pose.CopyBonesFrom(Tmp2.Pose);
	}
	FPoseContext Base(this);
	Sample(Idle, IdleTime, Base);
	if (WalkWeight > 0.001f)
	{
		Blend(Base, Loco, SmoothW(WalkWeight), Tmp2);
		Base.Pose.CopyBonesFrom(Tmp2.Pose);
	}
	if (GrazeAlpha > 0.001f)
	{
		Sample(Graze, GrazeTime, Tmp);
		Blend(Base, Tmp, SmoothW(GrazeAlpha), Tmp2);
		Base.Pose.CopyBonesFrom(Tmp2.Pose);
	}
	if (DeathAlpha > 0.001f)
	{
		Sample(Death, DeathTime, Tmp);
		Blend(Base, Tmp, SmoothW(DeathAlpha), Tmp2);
		Base.Pose.CopyBonesFrom(Tmp2.Pose);
	}
	Output.Pose.CopyBonesFrom(Base.Pose);
	Output.Curve.CopyFrom(Base.Curve);
	return true;
}
