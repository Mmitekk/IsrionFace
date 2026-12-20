// Copyright (c) 2026 Isrion Team. All Rights Reserved.

#include "IsrionFaceSettings.h"
#include "Materials/MaterialInterface.h"

UIsrionFaceSettings::UIsrionFaceSettings()
{
	DefaultEyelashesMaterial    = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/IsrionFace/Materials/M_IsrionFace_Eyelashes.M_IsrionFace_Eyelashes")));
	DefaultTeethMaterial        = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/IsrionFace/Materials/M_IsrionFace_Teeth.M_IsrionFace_Teeth")));
	DefaultMouthInteriorMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/IsrionFace/Materials/M_IsrionFace_MouthInterior.M_IsrionFace_MouthInterior")));
	DefaultInnerLipMaterial     = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/IsrionFace/Materials/M_IsrionFace_InnerLip.M_IsrionFace_InnerLip")));
	DefaultTongueMaterial       = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/IsrionFace/Materials/M_IsrionFace_Tongue.M_IsrionFace_Tongue")));

	InitDefaultEyePresets();
	InitDefaultLipSyncRules();
}

const UIsrionFaceSettings* UIsrionFaceSettings::Get()
{
	return GetDefault<UIsrionFaceSettings>();
}

void UIsrionFaceSettings::InitDefaultEyePresets()
{
	if (EyeStatePresets.Num() > 0)
	{
		return;
	}

	auto AddPreset = [this](
		FName Name, const TCHAR* Desc,
		bool bBlink, bool bLockedClosed, float BaseClose,
		float MinInt, float MaxInt, float CloseDur, float HoldDur, float OpenDur,
		float DoubleChance, float SpeedMul)
	{
		FIsrionEyeStatePreset P;
		P.PresetName = Name;
		P.Description = FText::FromString(Desc);
		P.bBlinkingEnabled = bBlink;
		P.bEyesLockedClosed = bLockedClosed;
		P.BaseEyelidClose = BaseClose;
		P.MaxBlinkWeight = 1.0f;
		P.IntervalMinSec = MinInt;
		P.IntervalMaxSec = MaxInt;
		P.CloseDurationSec = CloseDur;
		P.HoldClosedSec = HoldDur;
		P.OpenDurationSec = OpenDur;
		P.DoubleBlinkChance = DoubleChance;
		P.SpeedMultiplier = SpeedMul;
		EyeStatePresets.Add(P);
	};

	AddPreset(TEXT("Normal"),        TEXT("Обычное спокойное состояние"),                                     true,  false, 0.00f, 3.0f,  5.8f, 0.065f, 0.025f, 0.125f, 0.12f, 1.0f);
	AddPreset(TEXT("Sleep"),         TEXT("Сон — глаза полностью закрыты и не моргают"),                      false, true,  1.00f, 5.0f,  8.0f, 0.350f, 0.000f, 0.450f, 0.00f, 0.4f);
	AddPreset(TEXT("Tired"),         TEXT("Усталость — тяжёлые полуприкрытые веки, редкое медленное моргание"), true,  false, 0.28f, 5.5f,  9.5f, 0.140f, 0.120f, 0.260f, 0.05f, 0.55f);
	AddPreset(TEXT("Talking"),       TEXT("Разговор — живое слегка учащённое моргание"),                      true,  false, 0.00f, 2.1f,  4.0f, 0.060f, 0.020f, 0.110f, 0.20f, 1.15f);
	AddPreset(TEXT("Nervous"),       TEXT("Волнение / тревога — частое быстрое моргание"),                    true,  false, 0.00f, 0.75f, 1.9f, 0.045f, 0.015f, 0.085f, 0.38f, 1.50f);
	AddPreset(TEXT("Focusing"),      TEXT("Всматривается / разглядывает — редкое моргание и лёгкий прищур"),   true,  false, 0.14f, 6.0f, 10.5f, 0.070f, 0.025f, 0.120f, 0.05f, 0.95f);
	AddPreset(TEXT("Darkness"),      TEXT("В темноте — широко открытые глаза, редкое осторожное моргание"),    true,  false, 0.00f, 5.5f,  9.2f, 0.075f, 0.020f, 0.140f, 0.06f, 0.90f);
	AddPreset(TEXT("EyeIrritation"), TEXT("Что-то попало в глаз — частые резкие серии морганий и прищур"),    true,  false, 0.22f, 0.22f, 0.65f, 0.040f, 0.040f, 0.070f, 0.70f, 2.00f);
	AddPreset(TEXT("Unconscious"),   TEXT("Без сознания / смерть — глаза полностью закрыты"),                  false, true,  1.00f, 5.0f,  8.0f, 0.250f, 0.000f, 0.350f, 0.00f, 0.5f);
}

void UIsrionFaceSettings::InitDefaultLipSyncRules()
{
	if (LipSyncLetterRules.Num() > 0)
	{
		return;
	}

	auto AddRule = [this](FName Name, const TCHAR* Letters, float Jaw, float O, float E, float PP, float FF, float Smile, float DurScale)
	{
		FIsrionLipSyncLetterRule R;
		R.RuleName = Name;
		R.Letters = Letters;
		R.Weights.JawOpen = Jaw;
		R.Weights.VisemeO = O;
		R.Weights.VisemeE = E;
		R.Weights.VisemePP = PP;
		R.Weights.VisemeFF = FF;
		R.Weights.MouthSmile = Smile;
		R.DurationScale = DurScale;
		LipSyncLetterRules.Add(R);
	};

	// Русский + Английский алфавит + знаки паузы
	AddRule(TEXT("OpenVowels_A"),   TEXT("АЯаяAa"),                           0.92f, 0.00f, 0.10f, 0.00f, 0.00f, 0.00f, 1.35f);
	AddRule(TEXT("RoundVowels_OU"), TEXT("ОЁУЮоёуюOoUuWw"),                   0.28f, 0.92f, 0.00f, 0.00f, 0.00f, 0.00f, 1.35f);
	AddRule(TEXT("WideVowels_EI"),  TEXT("ЕЭИЫЙеэиыйEeIiYy"),                 0.22f, 0.00f, 0.90f, 0.00f, 0.00f, 0.10f, 1.25f);
	AddRule(TEXT("Bilabial_PBM"),   TEXT("ПБМпбмPpBbMm"),                     0.00f, 0.00f, 0.00f, 0.95f, 0.00f, 0.00f, 0.85f);
	AddRule(TEXT("Labiodental_FV"), TEXT("ФВфвFfVv"),                         0.08f, 0.00f, 0.00f, 0.00f, 0.90f, 0.00f, 0.95f);
	AddRule(TEXT("DentalSibilant"), TEXT("СЗЦЧЩШЖТДНЛсзцчщшжтднлSsZzCcTtDdNnLl"), 0.30f, 0.00f, 0.36f, 0.00f, 0.00f, 0.00f, 0.85f);
	AddRule(TEXT("VelarLiquid_KR"), TEXT("КГХРкгхрKkGgHhRrQqXxJj"),           0.44f, 0.14f, 0.12f, 0.00f, 0.00f, 0.00f, 0.90f);
	AddRule(TEXT("PauseShort"),     TEXT(" ,;:-"),                            0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.85f);
	AddRule(TEXT("PauseLong"),      TEXT(".!?…"),                             0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 2.20f);
}

bool UIsrionFaceSettings::FindEyeStatePreset(FName PresetName, FIsrionEyeStatePreset& OutPreset) const
{
	for (const FIsrionEyeStatePreset& P : EyeStatePresets)
	{
		if (P.PresetName == PresetName)
		{
			OutPreset = P;
			return true;
		}
	}
	return false;
}

TArray<FName> UIsrionFaceSettings::GetAllEyePresetNames() const
{
	TArray<FName> Names;
	Names.Reserve(EyeStatePresets.Num());
	for (const FIsrionEyeStatePreset& P : EyeStatePresets)
	{
		Names.Add(P.PresetName);
	}
	return Names;
}

FIsrionEyeStatePreset UIsrionFaceSettings::EvaluateActivityLevel(float ActivityLevel0To10) const
{
	const float Level = FMath::Clamp(ActivityLevel0To10, 0.0f, 10.0f);
	FIsrionEyeStatePreset P;
	P.PresetName = TEXT("ActivityLevel");

	// 0 (или ниже порога) -> глаза полностью закрыты, не моргает (сон)
	if (Level <= ActivityClosedThreshold)
	{
		P.bBlinkingEnabled = false;
		P.bEyesLockedClosed = true;
		P.BaseEyelidClose = 1.0f;
		P.SpeedMultiplier = 0.5f;
		return P;
	}

	P.bBlinkingEnabled = true;
	P.bEyesLockedClosed = false;

	// Плавная интерполяция по двум участкам: [1..5] и [5..10]
	float CenterInterval = ActivityLevel5IntervalSec;
	if (Level <= 5.0f)
	{
		const float Alpha = FMath::Clamp((Level - 1.0f) / 4.0f, 0.0f, 1.0f);
		CenterInterval = FMath::Lerp(ActivityLevel1IntervalSec, ActivityLevel5IntervalSec, Alpha);
		// Лёгкая сонливость на уровне 0.1..1.5
		P.BaseEyelidClose = (Level < 1.5f) ? FMath::Lerp(0.32f, 0.0f, FMath::Clamp((Level - ActivityClosedThreshold) / 1.45f, 0.0f, 1.0f)) : 0.0f;
		P.SpeedMultiplier = FMath::Lerp(0.55f, 1.0f, Alpha);
		P.DoubleBlinkChance = FMath::Lerp(0.04f, 0.12f, Alpha);
	}
	else
	{
		const float Alpha = FMath::Clamp((Level - 5.0f) / 5.0f, 0.0f, 1.0f);
		CenterInterval = FMath::Lerp(ActivityLevel5IntervalSec, ActivityLevel10IntervalSec, FMath::Pow(Alpha, 0.75f));
		P.BaseEyelidClose = 0.0f;
		P.SpeedMultiplier = FMath::Lerp(1.0f, 2.2f, Alpha);
		P.DoubleBlinkChance = FMath::Lerp(0.12f, 0.65f, Alpha);
	}

	P.IntervalMinSec = FMath::Max(0.12f, CenterInterval * 0.70f);
	P.IntervalMaxSec = FMath::Max(P.IntervalMinSec + 0.05f, CenterInterval * 1.35f);
	P.CloseDurationSec = 0.065f;
	P.HoldClosedSec = 0.025f;
	P.OpenDurationSec = 0.125f;
	P.MaxBlinkWeight = 1.0f;
	return P;
}

bool UIsrionFaceSettings::EvaluateLetter(TCHAR Char, FIsrionLipSyncVisemeWeights& OutWeights, float& OutDurationScale) const
{
	const TCHAR Lower = FChar::ToLower(Char);
	for (const FIsrionLipSyncLetterRule& Rule : LipSyncLetterRules)
	{
		int32 FoundIdx = INDEX_NONE;
		if (Rule.Letters.FindChar(Char, FoundIdx) || Rule.Letters.FindChar(Lower, FoundIdx))
		{
			OutWeights = Rule.Weights;
			OutDurationScale = Rule.DurationScale;
			return true;
		}
	}

	// Незнакомый символ: если буква — лёгкое нейтральное приоткрытие, иначе короткая пауза
	OutWeights = FIsrionLipSyncVisemeWeights();
	if (FChar::IsAlpha(Char))
	{
		OutWeights.JawOpen = 0.25f;
		OutDurationScale = 0.85f;
	}
	else
	{
		OutDurationScale = 0.60f;
	}
	return false;
}
