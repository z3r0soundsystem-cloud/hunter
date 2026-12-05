#include "Hunt/HuntHUD.h"

#include "Hunt/HuntCharacter.h"
#include "Hunt/HuntDeer.h"
#include "Hunt/HuntDeerController.h"
#include "Hunt/HuntPlayerController.h"
#include "Hunt/HuntRifleComponent.h"
#include "Hunt/HuntWorldSubsystem.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarHuntDebug(TEXT("hunt.Debug"), 0, TEXT("1: show the nearest deer's state, awareness and last stimulus"));
static TAutoConsoleVariable<int32> CVarHuntHideHud(TEXT("hunt.HideHUD"), 0, TEXT("1: hide prompts, ammo and wind (scope masks stay)"));

namespace HuntHudColor
{
	const FLinearColor White(0.95f, 0.95f, 0.92f, 0.9f);
	const FLinearColor Dim(0.95f, 0.95f, 0.92f, 0.55f);
	const FLinearColor Black(0, 0, 0, 1);
	const FLinearColor Cross(0.45f, 0.62f, 1.f, 1.f);     // PlayStation face-button colours
	const FLinearColor Circle(1.f, 0.38f, 0.38f, 1.f);
	const FLinearColor Square(1.f, 0.5f, 0.85f, 1.f);
	const FLinearColor Triangle(0.3f, 0.9f, 0.7f, 1.f);
}

float AHuntHUD::Ui() const
{
	return Canvas ? Canvas->ClipY / 1080.f : 1.f;
}

void AHuntHUD::Text(const FString& S, float X, float Y, const FLinearColor& Color, float Scale, bool bCentre)
{
	UFont* Font = GEngine->GetMediumFont();
	float W = 0, H = 0;
	Canvas->TextSize(Font, S, W, H, Scale * Ui(), Scale * Ui());
	FCanvasTextItem T(FVector2D(bCentre ? X - W * 0.5f : X, Y - H * 0.5f), FText::FromString(S), Font, Color);
	T.Scale = FVector2D(Scale * Ui());
	T.EnableShadow(FLinearColor(0, 0, 0, 0.6f));
	Canvas->DrawItem(T);
}

void AHuntHUD::CircleLine(const FVector2D& C, float R, const FLinearColor& Color, float Thickness, int32 Segments)
{
	for (int32 i = 0; i < Segments; ++i)
	{
		const float A0 = 2 * PI * i / Segments, A1 = 2 * PI * (i + 1) / Segments;
		FCanvasLineItem L(C + R * FVector2D(FMath::Cos(A0), FMath::Sin(A0)), C + R * FVector2D(FMath::Cos(A1), FMath::Sin(A1)));
		L.SetColor(Color);
		L.LineThickness = Thickness;
		Canvas->DrawItem(L);
	}
}

void AHuntHUD::FillRingOutside(const FVector2D& C, float R, const FLinearColor& Color)
{
	// Triangles between the circle and a ring far outside the screen.
	const float Far = FMath::Max(Canvas->ClipX, Canvas->ClipY) * 2.f;
	const int32 N = 96;
	TArray<FCanvasUVTri> Tris;
	Tris.Reserve(N * 2);
	for (int32 i = 0; i < N; ++i)
	{
		const float A0 = 2 * PI * i / N, A1 = 2 * PI * (i + 1) / N;
		const FVector2D D0(FMath::Cos(A0), FMath::Sin(A0)), D1(FMath::Cos(A1), FMath::Sin(A1));
		FCanvasUVTri T1, T2;
		T1.V0_Pos = C + D0 * R; T1.V1_Pos = C + D1 * R; T1.V2_Pos = C + D0 * Far;
		T2.V0_Pos = C + D1 * R; T2.V1_Pos = C + D1 * Far; T2.V2_Pos = C + D0 * Far;
		T1.V0_Color = T1.V1_Color = T1.V2_Color = Color;
		T2.V0_Color = T2.V1_Color = T2.V2_Color = Color;
		Tris.Add(T1);
		Tris.Add(T2);
	}
	FCanvasTriangleItem Item(Tris, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void AHuntHUD::DrawHUD()
{
	Super::DrawHUD();
	const AHuntCharacter* H = Cast<AHuntCharacter>(GetOwningPawn());
	if (!H || !Canvas)
	{
		return;
	}
	const AHuntPlayerController* PC = Cast<AHuntPlayerController>(PlayerOwner);
	const bool bPad = PC && PC->IsUsingGamepad();
	const float A = H->GetAimAlpha();

	if (A > 0.9f)
	{
		if (H->IsUsingBinoculars()) { DrawBinoculars(); }
		else if (H->IsScoped()) { DrawScope(H); }
		else { DrawIronSight(); }
	}
	else if (A < 0.1f)
	{
		DrawHipDot();
	}

	if (CVarHuntHideHud.GetValueOnGameThread() == 0)
	{
		DrawAmmo(H);
		DrawBreath(H);
		DrawWind(H);
		DrawPrompts(H, bPad);
	}
	DrawMessage(H);
	if (CVarHuntDebug.GetValueOnGameThread() != 0)
	{
		DrawDebug(H);
	}
}

void AHuntHUD::DrawScope(const AHuntCharacter* H)
{
	const FVector2D C(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f);
	const float R = Canvas->ClipY * 0.46f;
	FillRingOutside(C, R, HuntHudColor::Black);
	CircleLine(C, R, FLinearColor(0.02f, 0.02f, 0.02f, 1), 6.f * Ui(), 96);
	// Duplex reticle: thick posts outside, fine crosshair in the middle.
	const FLinearColor Ink(0.01f, 0.01f, 0.01f, 1.f);
	const float Inner = R * 0.22f;
	auto Line = [&](FVector2D P0, FVector2D P1, float T) { FCanvasLineItem L(P0, P1); L.SetColor(Ink); L.LineThickness = T; Canvas->DrawItem(L); };
	Line(C - FVector2D(R, 0), C - FVector2D(Inner, 0), 5.f * Ui());
	Line(C + FVector2D(Inner, 0), C + FVector2D(R, 0), 5.f * Ui());
	Line(C + FVector2D(0, Inner), C + FVector2D(0, R), 5.f * Ui());
	Line(C - FVector2D(0, R), C - FVector2D(0, Inner), 5.f * Ui());
	Line(C - FVector2D(Inner, 0), C + FVector2D(Inner, 0), 1.2f * Ui());
	Line(C - FVector2D(0, Inner), C + FVector2D(0, Inner), 1.2f * Ui());
	Text(FString::Printf(TEXT("%.0fx"), H->GetZoom()), C.X + R * 0.72f, C.Y + R * 0.72f, HuntHudColor::Dim, 1.f, true);
}

void AHuntHUD::DrawBinoculars()
{
	const float R = Canvas->ClipY * 0.42f;
	const FVector2D C(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f);
	const FVector2D L = C - FVector2D(R * 0.62f, 0), Rt = C + FVector2D(R * 0.62f, 0);
	// Black everywhere outside both circles: draw a grid of quads and drop the ones inside.
	const float Step = 8.f;
	TArray<FCanvasUVTri> Tris;
	for (float Y = 0; Y < Canvas->ClipY; Y += Step)
	{
		for (float X = 0; X < Canvas->ClipX; X += Step)
		{
			const FVector2D P(X + Step * 0.5f, Y + Step * 0.5f);
			if (FVector2D::Distance(P, L) < R || FVector2D::Distance(P, Rt) < R)
			{
				continue;
			}
			FCanvasUVTri T1, T2;
			T1.V0_Pos = FVector2D(X, Y); T1.V1_Pos = FVector2D(X + Step, Y); T1.V2_Pos = FVector2D(X, Y + Step);
			T2.V0_Pos = FVector2D(X + Step, Y); T2.V1_Pos = FVector2D(X + Step, Y + Step); T2.V2_Pos = FVector2D(X, Y + Step);
			T1.V0_Color = T1.V1_Color = T1.V2_Color = HuntHudColor::Black;
			T2.V0_Color = T2.V1_Color = T2.V2_Color = HuntHudColor::Black;
			Tris.Add(T1);
			Tris.Add(T2);
		}
	}
	FCanvasTriangleItem Item(Tris, GWhiteTexture);
	Canvas->DrawItem(Item);
	Text(TEXT("8x"), C.X, C.Y + R * 0.9f, HuntHudColor::Dim, 1.f, true);
}

void AHuntHUD::DrawIronSight()
{
	// Front post: the bullet lands on its tip at 100 m.
	const FVector2D C(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f);
	const float W = 4.f * Ui(), Hh = 40.f * Ui();
	FCanvasTileItem Post(FVector2D(C.X - W * 0.5f, C.Y), FVector2D(W, Hh), FLinearColor(0.02f, 0.02f, 0.02f, 1));
	Canvas->DrawItem(Post);
}

void AHuntHUD::DrawHipDot()
{
	const FVector2D C(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f);
	FCanvasTileItem Dot(C - FVector2D(2, 2) * Ui(), FVector2D(4, 4) * Ui(), HuntHudColor::Dim);
	Canvas->DrawItem(Dot);
}

void AHuntHUD::DrawAmmo(const AHuntCharacter* H)
{
	const UHuntRifleComponent* R = H->GetRifle();
	const float U = Ui();
	const float X0 = Canvas->ClipX - 60 * U, Y = Canvas->ClipY - 60 * U;
	for (int32 i = 0; i < R->MagazineSize; ++i)
	{
		const bool bLoaded = i < R->GetRounds();
		FCanvasTileItem Round(FVector2D(X0 - i * 16 * U, Y - 16 * U), FVector2D(8 * U, 28 * U), bLoaded ? HuntHudColor::White : FLinearColor(1, 1, 1, 0.18f));
		Round.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Round);
	}
	FString Status = FString::Printf(TEXT("+%d"), R->GetReserve());
	if (R->IsReloading()) { Status = TEXT("reloading"); }
	else if (R->IsCyclingBolt()) { Status = TEXT("bolt"); }
	Text(Status, X0 - R->MagazineSize * 16 * U - 10 * U, Y - 2 * U, HuntHudColor::Dim, 0.9f);
}

void AHuntHUD::DrawBreath(const AHuntCharacter* H)
{
	if (H->GetAimAlpha() < 0.5f || H->GetBreath() >= 0.999f && !H->IsHoldingBreath())
	{
		return;
	}
	const float U = Ui();
	const FVector2D P(Canvas->ClipX * 0.5f - 80 * U, Canvas->ClipY * 0.5f + Canvas->ClipY * 0.36f);
	FCanvasTileItem Back(P, FVector2D(160 * U, 4 * U), FLinearColor(1, 1, 1, 0.15f));
	Back.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Back);
	FCanvasTileItem Fill(P, FVector2D(160 * U * H->GetBreath(), 4 * U), H->IsHoldingBreath() ? FLinearColor(0.7f, 0.9f, 1.f, 0.8f) : HuntHudColor::Dim);
	Fill.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Fill);
}

void AHuntHUD::DrawWind(const AHuntCharacter* H)
{
	const UHuntWorldSubsystem* Sub = GetWorld()->GetSubsystem<UHuntWorldSubsystem>();
	if (!Sub)
	{
		return;
	}
	const float U = Ui();
	const FVector2D C(60 * U, 60 * U);
	// Arrow in view space: up = the way the camera faces.
	const float ViewYaw = PlayerOwner ? PlayerOwner->GetControlRotation().Yaw : 0.f;
	const float Rel = FMath::DegreesToRadians(Sub->GetWindDirection().Rotation().Yaw - ViewYaw);
	const FVector2D Dir(FMath::Sin(Rel), -FMath::Cos(Rel));
	const FVector2D Side(-Dir.Y, Dir.X);
	CircleLine(C, 26 * U, FLinearColor(1, 1, 1, 0.25f), 1.f);
	const FVector2D Tip = C + Dir * 20 * U, Tail = C - Dir * 20 * U;
	auto Line = [&](FVector2D P0, FVector2D P1) { FCanvasLineItem L(P0, P1); L.SetColor(HuntHudColor::White); L.LineThickness = 2.f * U; Canvas->DrawItem(L); };
	Line(Tail, Tip);
	Line(Tip, Tip - Dir * 8 * U + Side * 6 * U);
	Line(Tip, Tip - Dir * 8 * U - Side * 6 * U);
	Text(FString::Printf(TEXT("wind %.0f m/s"), Sub->GetWindSpeed()), C.X, C.Y + 42 * U, HuntHudColor::Dim, 0.8f, true);
}

void AHuntHUD::DrawGlyph(EHuntGlyph Glyph, const FVector2D& C, float R, const FString& KeyText)
{
	const float U = Ui();
	auto Line = [&](FVector2D P0, FVector2D P1, const FLinearColor& Col) { FCanvasLineItem L(P0, P1); L.SetColor(Col); L.LineThickness = 2.f * U; Canvas->DrawItem(L); };
	switch (Glyph)
	{
	case EHuntGlyph::Cross:
		CircleLine(C, R, FLinearColor(1, 1, 1, 0.5f), 1.5f * U, 24);
		Line(C + FVector2D(-R, -R) * 0.45f, C + FVector2D(R, R) * 0.45f, HuntHudColor::Cross);
		Line(C + FVector2D(-R, R) * 0.45f, C + FVector2D(R, -R) * 0.45f, HuntHudColor::Cross);
		break;
	case EHuntGlyph::Circle:
		CircleLine(C, R, FLinearColor(1, 1, 1, 0.5f), 1.5f * U, 24);
		CircleLine(C, R * 0.5f, HuntHudColor::Circle, 2.f * U, 20);
		break;
	case EHuntGlyph::Square:
	{
		CircleLine(C, R, FLinearColor(1, 1, 1, 0.5f), 1.5f * U, 24);
		const float S = R * 0.45f;
		Line(C + FVector2D(-S, -S), C + FVector2D(S, -S), HuntHudColor::Square);
		Line(C + FVector2D(S, -S), C + FVector2D(S, S), HuntHudColor::Square);
		Line(C + FVector2D(S, S), C + FVector2D(-S, S), HuntHudColor::Square);
		Line(C + FVector2D(-S, S), C + FVector2D(-S, -S), HuntHudColor::Square);
		break;
	}
	case EHuntGlyph::Triangle:
	{
		CircleLine(C, R, FLinearColor(1, 1, 1, 0.5f), 1.5f * U, 24);
		const FVector2D T0 = C + FVector2D(0, -R * 0.5f), T1 = C + FVector2D(R * 0.5f, R * 0.35f), T2 = C + FVector2D(-R * 0.5f, R * 0.35f);
		Line(T0, T1, HuntHudColor::Triangle);
		Line(T1, T2, HuntHudColor::Triangle);
		Line(T2, T0, HuntHudColor::Triangle);
		break;
	}
	default:
	{
		// Shoulder buttons, sticks, D-pad and keyboard keys: a rounded box with the name.
		UFont* Font = GEngine->GetMediumFont();
		float W = 0, Hh = 0;
		Canvas->TextSize(Font, KeyText, W, Hh, 0.8f * U, 0.8f * U);
		const float BoxW = FMath::Max(W + 10 * U, R * 2.f);
		const FVector2D P0(C.X - BoxW * 0.5f, C.Y - R), P1(C.X + BoxW * 0.5f, C.Y + R);
		const FLinearColor Edge(1, 1, 1, 0.5f);
		Line(P0, FVector2D(P1.X, P0.Y), Edge);
		Line(FVector2D(P1.X, P0.Y), P1, Edge);
		Line(P1, FVector2D(P0.X, P1.Y), Edge);
		Line(FVector2D(P0.X, P1.Y), P0, Edge);
		Text(KeyText, C.X, C.Y, HuntHudColor::White, 0.8f, true);
		break;
	}
	}
}

float AHuntHUD::DrawPrompt(float X, float Y, EHuntGlyph Glyph, const FString& KeyText, const FString& Label)
{
	const float U = Ui();
	const float R = 11.f * U;
	UFont* Font = GEngine->GetMediumFont();
	float KW = 0, KH = 0;
	Canvas->TextSize(Font, KeyText, KW, KH, 0.8f * U, 0.8f * U);
	const bool bBox = Glyph != EHuntGlyph::Cross && Glyph != EHuntGlyph::Circle && Glyph != EHuntGlyph::Square && Glyph != EHuntGlyph::Triangle;
	const float GlyphW = bBox ? FMath::Max(KW + 10 * U, R * 2.f) : R * 2.f;
	DrawGlyph(Glyph, FVector2D(X + GlyphW * 0.5f, Y), R, KeyText);
	float LW = 0, LH = 0;
	Canvas->TextSize(Font, Label, LW, LH, 0.85f * U, 0.85f * U);
	Text(Label, X + GlyphW + 6 * U, Y, HuntHudColor::White, 0.85f);
	return GlyphW + 6 * U + LW + 22 * U;
}

void AHuntHUD::DrawPrompts(const AHuntCharacter* H, bool bPad)
{
	struct FP { EHuntGlyph G; const TCHAR* Pad; const TCHAR* Key; const TCHAR* Label; };
	TArray<FP> P;
	const bool bView = H->IsAiming() || H->IsUsingBinoculars();
	if (H->FindTaggableDeer())
	{
		P.Add({ EHuntGlyph::Square, TEXT(""), TEXT("E"), TEXT("Tag deer") });
	}
	if (H->IsAiming())
	{
		P.Add({ EHuntGlyph::R2, TEXT("R2"), TEXT("LMB"), TEXT("Fire") });
		P.Add({ EHuntGlyph::L3, TEXT("L3"), TEXT("Shift"), TEXT("Hold breath") });
		P.Add({ EHuntGlyph::DPadUp, TEXT("Up"), TEXT("T"), H->IsScoped() ? TEXT("Iron sights") : TEXT("Scope") });
		if (H->IsScoped())
		{
			P.Add({ EHuntGlyph::DPadLR, TEXT("Left/Right"), TEXT("Wheel"), TEXT("Zoom") });
		}
	}
	else if (H->IsUsingBinoculars())
	{
		P.Add({ EHuntGlyph::L3, TEXT("L3"), TEXT("Shift"), TEXT("Hold breath") });
	}
	else
	{
		P.Add({ EHuntGlyph::L2, TEXT("L2"), TEXT("RMB"), TEXT("Aim") });
		P.Add({ EHuntGlyph::Triangle, TEXT(""), TEXT("B"), TEXT("Binoculars") });
		P.Add({ EHuntGlyph::Circle, TEXT(""), TEXT("C"), H->IsCrouched() ? TEXT("Stand") : TEXT("Crouch") });
		P.Add({ EHuntGlyph::L3, TEXT("L3"), TEXT("Shift"), TEXT("Run") });
	}
	if (H->GetRifle()->GetRounds() < H->GetRifle()->MagazineSize && H->GetRifle()->GetReserve() > 0)
	{
		P.Add({ EHuntGlyph::R1, TEXT("R1"), TEXT("R"), TEXT("Reload") });
	}

	const float U = Ui();
	float X = 40 * U;
	const float Y = Canvas->ClipY - 46 * U;
	for (const FP& Item : P)
	{
		const EHuntGlyph G = bPad ? Item.G : EHuntGlyph::Key;
		X += DrawPrompt(X, Y, G, bPad ? Item.Pad : Item.Key, Item.Label);
	}
}

void AHuntHUD::DrawMessage(const AHuntCharacter* H)
{
	float Age = 0.f;
	const FString& M = H->GetMessage(Age);
	if (M.IsEmpty() || Age > 4.f)
	{
		return;
	}
	const float Alpha = FMath::Clamp(4.f - Age, 0.f, 1.f);
	Text(M, Canvas->ClipX * 0.5f, Canvas->ClipY * 0.8f, FLinearColor(1, 1, 1, Alpha), 1.1f, true);
}

void AHuntHUD::DrawDebug(const AHuntCharacter* H)
{
	const UHuntWorldSubsystem* Sub = GetWorld()->GetSubsystem<UHuntWorldSubsystem>();
	if (!Sub)
	{
		return;
	}
	const AHuntDeer* Best = nullptr;
	float BestD = FLT_MAX;
	for (const TWeakObjectPtr<AHuntDeer>& W : Sub->GetDeer())
	{
		if (const AHuntDeer* D = W.Get())
		{
			const float Dist = FVector::Dist(D->GetActorLocation(), H->GetActorLocation());
			if (Dist < BestD) { BestD = Dist; Best = D; }
		}
	}
	FString S = FString::Printf(TEXT("deer: %d"), Sub->GetDeer().Num());
	if (Best)
	{
		const AHuntDeerController* C = Cast<AHuntDeerController>(Best->GetController());
		S += FString::Printf(TEXT("   nearest %.0f m  %s  awareness %.2f  (%s)"), BestD / 100.f, *Best->GetDeerStateName(), Best->GetAwareness(), C ? *C->LastStimulus : TEXT("-"));
	}
	S += FString::Printf(TEXT("   meadow %.2f forest %.2f"), Sub->SampleMeadow(H->GetActorLocation()), Sub->SampleForest(H->GetActorLocation()));
	Text(S, 140 * Ui(), 40 * Ui(), FLinearColor(1, 0.9f, 0.5f, 1), 0.8f);
}
