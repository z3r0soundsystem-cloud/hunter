#include "Hunt/HuntPerfRunner.h"

#include "Hunt/HuntCharacter.h"
#include "Hunt/HuntLog.h"
#include "Hunt/HuntWorldSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RHI.h"
#include "UnrealClient.h"

namespace HuntPerf
{
	// Same spots as Tools/unreal/perf_pie.py.
	static const FVector RunFrom(129500.f, 135500.f, 8286.f);
	static constexpr float RunYaw = 200.f;
	static constexpr float RunSpeed = 550.f;      // cm/s of wall-clock time
	static constexpr float RunSeconds = 25.f;
	static constexpr float GroundTimeout = 90.f;

	static float Percentile(TArray<float> V, float P)
	{
		if (V.Num() == 0)
		{
			return 0.f;
		}
		V.Sort();
		return V[FMath::Clamp(int32(V.Num() * P), 0, V.Num() - 1)];
	}

	static float Mean(const TArray<float>& V)
	{
		float S = 0.f;
		for (float X : V)
		{
			S += X;
		}
		return V.Num() ? S / V.Num() : 0.f;
	}
}

bool UHuntPerfRunner::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("HuntPerf")))
	{
		return false;
	}
	const UWorld* W = Cast<UWorld>(Outer);
	return W && (W->WorldType == EWorldType::Game || W->WorldType == EWorldType::PIE);
}

void UHuntPerfRunner::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	const TCHAR* CL = FCommandLine::Get();
	Tag = TEXT("standalone");
	FParse::Value(CL, TEXT("HuntPerfTag="), Tag, false);
	FParse::Value(CL, TEXT("HuntPerfWait="), StreamWait);
	FParse::Value(CL, TEXT("HuntPerfFrames="), Frames);
	bQuit = !FParse::Param(CL, TEXT("HuntPerfNoQuit"));
	// Off by default: on Metal in fullscreen, neither HighResShot nor a back-buffer screenshot comes
	// out (nothing written / garbled). Screenshots are taken in PIE with perf_pie.py instead.
	bShots = FParse::Param(CL, TEXT("HuntPerfShots"));

	FString SpotList = TEXT("forest,meadow,river,run");
	FParse::Value(CL, TEXT("HuntPerfSpots="), SpotList, false);   // false: keep the commas
	TArray<FString> Names;
	SpotList.ParseIntoArray(Names, TEXT(","));
	for (const FString& N : Names)
	{
		if (N == TEXT("forest")) Spots.Add({ N, FVector(72400.f, 32000.f, 13796.f), 35.f });
		else if (N == TEXT("meadow")) Spots.Add({ N, FVector(130800.f, 133800.f, 8246.f), 200.f });
		else if (N == TEXT("river")) Spots.Add({ N, FVector(-69135.f, 59011.f, 7070.f), 82.f });
		else if (N == TEXT("run")) Spots.Add({ N, HuntPerf::RunFrom, HuntPerf::RunYaw });
	}

	FString Cvars;
	if (FParse::Value(CL, TEXT("HuntPerfCvars="), Cvars, false))
	{
		Cvars.TrimQuotesInline();
		TArray<FString> Pairs;
		Cvars.ParseIntoArray(Pairs, TEXT(";"));
		for (const FString& P : Pairs)
		{
			FString K, V;
			if (P.Split(TEXT("="), &K, &V))
			{
				Cmd(K.TrimStartAndEnd() + TEXT(" ") + V.TrimStartAndEnd());
			}
		}
	}
	bActive = Spots.Num() > 0;
	Phase = EPhase::Start;
	PhaseStart = FPlatformTime::Seconds();
	UE_LOG(LogHunt, Display, TEXT("HUNTPERF: start tag=%s spots=%s wait=%.0f frames=%d cvars=%s"), *Tag, *SpotList, StreamWait, Frames, *Cvars);
}

void UHuntPerfRunner::Cmd(const FString& Command)
{
	if (GEngine)
	{
		GEngine->Exec(GetWorld(), *Command);
	}
}

FString UHuntPerfRunner::Summary(const FString& Label)
{
	FIntPoint Size(0, 0);
	if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport)
	{
		Size = GEngine->GameViewport->Viewport->GetSizeXY();
	}
	float ScreenPct = 0.f;
	if (IConsoleVariable* SP = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage")))
	{
		ScreenPct = SP->GetFloat();
	}
	const FString J = FString::Printf(
		TEXT("{\"spot\": \"%s\", \"frames\": %d, \"wall_mean_ms\": %.1f, \"wall_p50_ms\": %.1f, \"wall_p95_ms\": %.1f, ")
		TEXT("\"game_p50_ms\": %.1f, \"gpu_mean_ms\": %.1f, \"gpu_p50_ms\": %.1f, \"gpu_p95_ms\": %.1f, ")
		TEXT("\"viewport\": [%d, %d], \"screen_pct\": %.0f}"),
		*Label, Wall.Num(), HuntPerf::Mean(Wall), HuntPerf::Percentile(Wall, 0.5f), HuntPerf::Percentile(Wall, 0.95f),
		HuntPerf::Percentile(Game, 0.5f), HuntPerf::Mean(Gpu), HuntPerf::Percentile(Gpu, 0.5f), HuntPerf::Percentile(Gpu, 0.95f),
		Size.X, Size.Y, ScreenPct);
	UE_LOG(LogHunt, Display, TEXT("HUNTPERF: %s: %s"), *Label, *J);
	return J;
}

void UHuntPerfRunner::Finish()
{
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("Perf");
	const FString Path = Dir / (Tag + TEXT(".json"));
	FString Cvars;
	FParse::Value(FCommandLine::Get(), TEXT("HuntPerfCvars="), Cvars, false);
	const FString Out = FString::Printf(TEXT("{\"tag\": \"%s\", \"mode\": \"standalone\", \"cvars\": \"%s\", \"spots\": [\n  %s\n]}\n"),
		*Tag, *Cvars.Replace(TEXT("\""), TEXT("")), *FString::Join(Results, TEXT(",\n  ")));
	FFileHelper::SaveStringToFile(Out, *Path);
	UE_LOG(LogHunt, Display, TEXT("HUNTPERF: report -> %s"), *Path);
	bActive = false;
	Phase = EPhase::Done;
	if (bQuit)
	{
		Cmd(TEXT("quit"));
	}
}

void UHuntPerfRunner::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	const double Now = FPlatformTime::Seconds();
	const double InPhase = Now - PhaseStart;
	auto Go = [&](EPhase P) { Phase = P; PhaseStart = Now; };
	AHuntCharacter* Hunter = Cast<AHuntCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
	const bool bRun = Spots.IsValidIndex(SpotIndex) && Spots[SpotIndex].Name == TEXT("run");

	switch (Phase)
	{
	case EPhase::Start:
		if (Hunter && InPhase > 2.0)
		{
			Cmd(TEXT("hunt.HideHUD 1"));
			Cmd(TEXT("r.VSync 0"));
			Cmd(TEXT("t.MaxFPS 0"));
			Cmd(TEXT("r.GPUStatsEnabled 1"));
			Cmd(TEXT("r.GPUCsvStatsEnabled 1"));
			Go(EPhase::Teleport);
		}
		break;

	case EPhase::Teleport:
		if (!Spots.IsValidIndex(SpotIndex))
		{
			Finish();
			break;
		}
		if (Hunter)
		{
			const FSpot& S = Spots[SpotIndex];
			Hunter->bTestNoSway = true;
			Hunter->TestTeleport(FVector2D(S.Location), S.Yaw, S.Location.Z);
			Go(EPhase::Ground);
		}
		break;

	case EPhase::Ground:
		if (Hunter && (!Hunter->IsWaitingForGround() || InPhase > HuntPerf::GroundTimeout))
		{
			Hunter->TestSetView(FRotator(-4.f, Spots[SpotIndex].Yaw, 0.f));
			RunStart = Hunter->GetActorLocation();
			Go(EPhase::Stream);
		}
		break;

	case EPhase::Stream:
		if (InPhase > StreamWait)
		{
			Wall.Reset();
			Game.Reset();
			Gpu.Reset();
			Cmd(TEXT("csvprofile start"));
			Go(EPhase::Measure);
		}
		break;

	case EPhase::Measure:
	{
		Wall.Add(FApp::GetDeltaTime() * 1000.f);
		Game.Add(FPlatformTime::ToMilliseconds(GGameThreadTime));
		Gpu.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)));
		bool bDone = Wall.Num() >= Frames;
		if (bRun)
		{
			if (Hunter)
			{
				const FVector Dir = FRotator(0.f, HuntPerf::RunYaw, 0.f).Vector();
				const FVector P = RunStart + Dir * (HuntPerf::RunSpeed * InPhase);
				bool bFound = false;
				const FVector G = UHuntWorldSubsystem::GetHuntSubsystem(World)->FindGround(P, bFound);
				if (bFound)
				{
					Hunter->SetActorLocation(G + FVector(0, 0, 92.f), false, nullptr, ETeleportType::TeleportPhysics);
				}
			}
			bDone = InPhase > HuntPerf::RunSeconds;
		}
		if (bDone)
		{
			Cmd(TEXT("csvprofile stop"));
			Results.Add(Summary(Spots[SpotIndex].Name));
			Go(bRun || !bShots ? EPhase::Next : EPhase::Shot);
		}
		break;
	}

	case EPhase::Shot:
		// Relative to the binary: HighResShot's filename= stops at a space, and the project path may have one.
		ShotPath = FPaths::ProjectSavedDir() / TEXT("Perf") / Tag / (Spots[SpotIndex].Name + TEXT(".png"));
		IFileManager::Get().Delete(*ShotPath);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(ShotPath), true);
		// HighResShot reads the scene colour; a plain screenshot of the Metal back buffer comes out garbled.
		Cmd(FString::Printf(TEXT("HighResShot 1 filename=\"%s\""), *ShotPath));
		Go(EPhase::ShotWait);
		break;

	case EPhase::ShotWait:
		if (IFileManager::Get().FileExists(*ShotPath) || InPhase > 30.0)
		{
			Go(EPhase::Next);
		}
		break;

	case EPhase::Next:
		if (InPhase > 1.0)
		{
			++SpotIndex;
			Go(EPhase::Teleport);
		}
		break;

	case EPhase::Done:
		break;
	}
}
