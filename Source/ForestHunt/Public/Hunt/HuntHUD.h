#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "HuntHUD.generated.h"

class AHuntCharacter;

enum class EHuntGlyph : uint8 { Cross, Circle, Square, Triangle, L2, R2, R1, L3, DPadUp, DPadLR, Key };

/**
 * Minimal HUD drawn on the canvas (no widget assets): scope and binocular masks, iron-sight post,
 * ammo, breath, wind, a message line, and button prompts with PlayStation glyphs when the last
 * input came from a gamepad (keyboard names otherwise). `hunt.Debug 1` shows the nearest deer's state.
 */
UCLASS()
class FORESTHUNT_API AHuntHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void DrawScope(const AHuntCharacter* H);
	void DrawBinoculars();
	void DrawIronSight();
	void DrawHipDot();
	void DrawAmmo(const AHuntCharacter* H);
	void DrawBreath(const AHuntCharacter* H);
	void DrawWind(const AHuntCharacter* H);
	void DrawPrompts(const AHuntCharacter* H, bool bPad);
	void DrawMessage(const AHuntCharacter* H);
	void DrawDebug(const AHuntCharacter* H);

	/** Draws one prompt (glyph or key name, then the label) and returns its width. */
	float DrawPrompt(float X, float Y, EHuntGlyph Glyph, const FString& KeyText, const FString& Label);
	void DrawGlyph(EHuntGlyph Glyph, const FVector2D& C, float R, const FString& KeyText);
	void FillRingOutside(const FVector2D& C, float R, const FLinearColor& Color);
	void CircleLine(const FVector2D& C, float R, const FLinearColor& Color, float Thickness, int32 Segments = 48);
	void Text(const FString& S, float X, float Y, const FLinearColor& Color, float Scale = 1.f, bool bCentre = false);
	float Ui() const;
};
