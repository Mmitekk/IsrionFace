// Copyright (c) 2026 Isrion Team. All Rights Reserved.

#include "IsrionFaceComponent.h"
#include "IsrionFaceModule.h"
#include "IsrionFaceProfileAsset.h"
#include "IsrionFaceSettings.h"
#include "Components/AudioComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Materials/MaterialInterface.h"

UIsrionFaceComponent::UIsrionFaceComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UIsrionFaceComponent::BeginPlay()
{
	Super::BeginPlay();

	ResolveTargetMeshComponent();

	if (FaceProfile)
	{
		ApplyFaceProfile(FaceProfile, false);
	}
	else
	{
		ResetEyeStateToDefault(0.0f);
	}

	// Разнести стартовую фазу моргания между NPC, чтобы толпа не моргала синхронно
	ScheduleNextBlink();
	NextBlinkWaitSec = FMath::FRandRange(0.4f, FMath::Max(0.8f, NextBlinkWaitSec));
}

void UIsrionFaceComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	BindAudioComponent(nullptr);
	Super::EndPlay(EndPlayReason);
}

void UIsrionFaceComponent::ResolveTargetMeshComponent()
{
	if (TargetMeshComp.IsValid())
	{
		return;
	}

	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	TArray<USkeletalMeshComponent*> MeshComps;
	Owner->GetComponents<USkeletalMeshComponent>(MeshComps);

	// 1. Явное имя компонента (например AutoRigBodyMesh)
	if (!TargetMeshComponentName.IsNone())
	{
		for (USkeletalMeshComponent* Comp : MeshComps)
		{
			if (Comp && Comp->GetFName() == TargetMeshComponentName)
			{
				TargetMeshComp = Comp;
				return;
			}
		}
	}

	// 2. Автопоиск компонента, у которого есть морф eyeBlinkBoth или jawOpen
	const FIsrionFaceMorphMapping& Map = GetActiveMorphMapping();
	for (USkeletalMeshComponent* Comp : MeshComps)
	{
		if (Comp && Comp->GetSkeletalMeshAsset())
		{
			if (Comp->GetSkeletalMeshAsset()->FindMorphTarget(Map.EyeBlinkBoth) ||
				Comp->GetSkeletalMeshAsset()->FindMorphTarget(Map.JawOpen))
			{
				TargetMeshComp = Comp;
				return;
			}
		}
	}

	// 3. Фоллбек на первый SkeletalMeshComponent
	if (MeshComps.Num() > 0)
	{
		TargetMeshComp = MeshComps[0];
	}
}

void UIsrionFaceComponent::SetTargetMeshComponent(USkeletalMeshComponent* InMeshComponent)
{
	TargetMeshComp = InMeshComponent;
}

const FIsrionFaceMorphMapping& UIsrionFaceComponent::GetActiveMorphMapping() const
{
	return FaceProfile ? FaceProfile->MorphMapping : FallbackMorphMapping;
}

const FIsrionFaceLipSyncSettings& UIsrionFaceComponent::GetActiveLipSyncSettings() const
{
	return FaceProfile ? FaceProfile->LipSyncSettings : FallbackLipSyncSettings;
}

const FIsrionFaceLODSettings& UIsrionFaceComponent::GetActiveLODSettings() const
{
	return FaceProfile ? FaceProfile->LODSettings : FallbackLODSettings;
}

float UIsrionFaceComponent::GetEffectiveFrequencyMultiplier() const
{
	const float CharMul = FaceProfile ? FaceProfile->CharacterBlinkFrequencyMultiplier : FallbackFrequencyMultiplier;
	return FMath::Clamp(CharMul * (bHasManualOverride ? RuntimeFreqOverride : 1.0f), 0.05f, 10.0f);
}

float UIsrionFaceComponent::GetEffectiveSpeedMultiplier() const
{
	const float CharMul = FaceProfile ? FaceProfile->CharacterBlinkSpeedMultiplier : FallbackSpeedMultiplier;
	const float PresetMul = FMath::Max(0.1f, CurrentEyePreset.SpeedMultiplier);
	return FMath::Clamp(CharMul * PresetMul * (bHasManualOverride ? RuntimeSpeedOverride : 1.0f), 0.1f, 8.0f);
}

float UIsrionFaceComponent::GetCharacterBaseCloseOffset() const
{
	return FaceProfile ? FaceProfile->CharacterBaseEyelidOffset : 0.0f;
}

void UIsrionFaceComponent::ApplyFaceProfile(UIsrionFaceProfileAsset* NewProfile, bool bApplyMaterialsToMesh)
{
	FaceProfile = NewProfile;
	bHasManualOverride = false;
	bForcedClosed = false;

	if (FaceProfile)
	{
		if (FaceProfile->DefaultEyeActivityLevel >= 0.0f)
		{
			SetEyeActivityLevel(FaceProfile->DefaultEyeActivityLevel, 0.0f);
		}
		else
		{
			SetEyeStatePreset(FaceProfile->DefaultEyePresetName, 0.0f);
		}

		if (bApplyMaterialsToMesh)
		{
			ResolveTargetMeshComponent();
			if (USkeletalMeshComponent* Mesh = TargetMeshComp.Get())
			{
				auto ApplySlot = [Mesh](FName ExactSlotName, const TCHAR* SubstringKey, const TSoftObjectPtr<UMaterialInterface>& MatPtr)
				{
					if (MatPtr.IsNull())
					{
						return;
					}
					UMaterialInterface* Mat = MatPtr.LoadSynchronous();
					if (!Mat)
					{
						return;
					}
					int32 Idx = Mesh->GetMaterialIndex(ExactSlotName);
					if (Idx == INDEX_NONE && SubstringKey)
					{
						const TArray<FName> SlotNames = Mesh->GetMaterialSlotNames();
						for (int32 i = 0; i < SlotNames.Num(); ++i)
						{
							if (SlotNames[i].ToString().Contains(SubstringKey, ESearchCase::IgnoreCase))
							{
								Idx = i;
								break;
							}
						}
					}
					if (Idx != INDEX_NONE)
					{
						Mesh->SetMaterial(Idx, Mat);
					}
				};
				ApplySlot(TEXT("M_IsrionFace_Eyelashes"),     TEXT("Eyelash"),       FaceProfile->EyelashesMaterial);
				ApplySlot(TEXT("M_IsrionFace_Teeth"),         TEXT("Teeth"),         FaceProfile->TeethMaterial);
				ApplySlot(TEXT("M_IsrionFace_MouthInterior"), TEXT("MouthInterior"), FaceProfile->MouthInteriorMaterial);
				ApplySlot(TEXT("M_IsrionFace_InnerLip"),      TEXT("InnerLip"),      FaceProfile->InnerLipMaterial);
				ApplySlot(TEXT("M_IsrionFace_Tongue"),        TEXT("Tongue"),        FaceProfile->TongueMaterial);
			}
		}
	}
	else
	{
		ResetEyeStateToDefault(0.0f);
	}
}

bool UIsrionFaceComponent::SetEyeStatePreset(FName PresetName, float BlendTime)
{
	const UIsrionFaceSettings* Settings = UIsrionFaceSettings::Get();
	if (!Settings)
	{
		return false;
	}

	FIsrionEyeStatePreset Found;
	if (!Settings->FindEyeStatePreset(PresetName, Found))
	{
		UE_LOG(LogIsrionFace, Warning, TEXT("[IsrionFace] Eye preset '%s' not found in Project Settings -> Isrion Face."), *PresetName.ToString());
		return false;
	}

	bUsingActivityLevel = false;
	bHasManualOverride = false;
	CurrentEyePreset = Found;
	BaseCloseBlendSpeed = (BlendTime > 0.001f) ? (1.0f / BlendTime) : 1000.0f;

	if (!CurrentEyePreset.bBlinkingEnabled || CurrentEyePreset.bEyesLockedClosed)
	{
		BlinkPhase = EBlinkPhase::Waiting;
		CurrentBlinkPulse = 0.0f;
		PendingExtraBlinks = 0;
	}
	else
	{
		ScheduleNextBlink();
	}
	return true;
}

void UIsrionFaceComponent::SetEyeActivityLevel(float ActivityLevel0To10, float BlendTime)
{
	const UIsrionFaceSettings* Settings = UIsrionFaceSettings::Get();
	if (!Settings)
	{
		return;
	}

	bUsingActivityLevel = true;
	ActiveActivityLevel = FMath::Clamp(ActivityLevel0To10, 0.0f, 10.0f);
	CurrentEyePreset = Settings->EvaluateActivityLevel(ActiveActivityLevel);
	BaseCloseBlendSpeed = (BlendTime > 0.001f) ? (1.0f / BlendTime) : 1000.0f;

	if (!CurrentEyePreset.bBlinkingEnabled || CurrentEyePreset.bEyesLockedClosed)
	{
		BlinkPhase = EBlinkPhase::Waiting;
		CurrentBlinkPulse = 0.0f;
		PendingExtraBlinks = 0;
	}
	else
	{
		// Если новый интервал короче оставшегося ожидания — подрезать ожидание сразу
		const float Freq = GetEffectiveFrequencyMultiplier();
		const float MaxAllowed = CurrentEyePreset.IntervalMaxSec / Freq;
		if (NextBlinkWaitSec > MaxAllowed)
		{
			NextBlinkWaitSec = FMath::FRandRange(CurrentEyePreset.IntervalMinSec / Freq, MaxAllowed);
		}
	}
}

void UIsrionFaceComponent::ClearEyeActivityLevel(float BlendTime)
{
	bUsingActivityLevel = false;
	ResetEyeStateToDefault(BlendTime);
}

void UIsrionFaceComponent::SetEyesClosed(bool bClosed, float BlendTime)
{
	bForcedClosed = bClosed;
	BaseCloseBlendSpeed = (BlendTime > 0.001f) ? (1.0f / BlendTime) : 1000.0f;
	if (bClosed)
	{
		BlinkPhase = EBlinkPhase::Waiting;
		CurrentBlinkPulse = 0.0f;
		PendingExtraBlinks = 0;
	}
	else
	{
		ScheduleNextBlink();
	}
}

void UIsrionFaceComponent::SetEyeBlinkOverride(float FrequencyMultiplier, float SpeedMultiplier, float BaseEyelidClose, float BlendTime)
{
	bHasManualOverride = true;
	RuntimeFreqOverride = FMath::Clamp(FrequencyMultiplier, 0.05f, 10.0f);
	RuntimeSpeedOverride = FMath::Clamp(SpeedMultiplier, 0.1f, 8.0f);
	RuntimeBaseCloseOverride = FMath::Clamp(BaseEyelidClose, 0.0f, 1.0f);
	BaseCloseBlendSpeed = (BlendTime > 0.001f) ? (1.0f / BlendTime) : 1000.0f;
}

void UIsrionFaceComponent::ResetEyeStateToDefault(float BlendTime)
{
	bUsingActivityLevel = false;
	bHasManualOverride = false;
	bForcedClosed = false;

	const FName DefaultName = FaceProfile ? FaceProfile->DefaultEyePresetName : FallbackEyePresetName;
	if (FaceProfile && FaceProfile->DefaultEyeActivityLevel >= 0.0f)
	{
		SetEyeActivityLevel(FaceProfile->DefaultEyeActivityLevel, BlendTime);
		return;
	}

	if (!SetEyeStatePreset(DefaultName, BlendTime))
	{
		const UIsrionFaceSettings* Settings = UIsrionFaceSettings::Get();
		if (Settings)
		{
			SetEyeStatePreset(Settings->DefaultEyePresetName, BlendTime);
		}
	}
}

void UIsrionFaceComponent::TriggerBlink(bool bDoubleBlink)
{
	if (bForcedClosed || CurrentEyePreset.bEyesLockedClosed)
	{
		return;
	}
	BlinkPhase = EBlinkPhase::Closing;
	PhaseTimer = 0.0f;
	PendingExtraBlinks = bDoubleBlink ? 1 : 0;
}

void UIsrionFaceComponent::ScheduleNextBlink()
{
	const float Freq = GetEffectiveFrequencyMultiplier();
	const float MinI = FMath::Max(0.08f, CurrentEyePreset.IntervalMinSec / Freq);
	const float MaxI = FMath::Max(MinI + 0.05f, CurrentEyePreset.IntervalMaxSec / Freq);
	NextBlinkWaitSec = FMath::FRandRange(MinI, MaxI);
	PhaseTimer = 0.0f;
}

void UIsrionFaceComponent::SpeakText(const FString& Text, float DurationSeconds, float CharsPerSecond)
{
	const FIsrionFaceLipSyncSettings& LS = GetActiveLipSyncSettings();
	if (!LS.bEnableTextLipSync || Text.IsEmpty())
	{
		StopSpeaking();
		return;
	}

	const UIsrionFaceSettings* Settings = UIsrionFaceSettings::Get();
	if (!Settings)
	{
		return;
	}

	TextSteps.Reset();
	TextSteps.Reserve(Text.Len());

	float TotalUnits = 0.0f;
	for (int32 i = 0; i < Text.Len(); ++i)
	{
		FTextPhonemeStep Step;
		float DurScale = 1.0f;
		Settings->EvaluateLetter(Text[i], Step.Weights, DurScale);
		Step.DurationSec = FMath::Max(0.2f, DurScale);
		TotalUnits += Step.DurationSec;
		TextSteps.Add(Step);
	}

	if (TextSteps.Num() == 0 || TotalUnits <= KINDA_SMALL_NUMBER)
	{
		StopSpeaking();
		return;
	}

	const float BaseCps = (CharsPerSecond > 0.5f) ? CharsPerSecond : Settings->DefaultCharsPerSecond;
	const float EffectiveCps = FMath::Max(1.0f, BaseCps * LS.SpeedMultiplier);
	const float UnitDuration = (DurationSeconds > 0.05f)
		? (DurationSeconds / TotalUnits)
		: (1.0f / EffectiveCps);

	for (FTextPhonemeStep& Step : TextSteps)
	{
		Step.DurationSec = FMath::Max(0.025f, Step.DurationSec * UnitDuration);
	}

	bTextSpeaking = true;
	CurrentTextStepIdx = 0;
	CurrentTextStepTimer = 0.0f;
}

void UIsrionFaceComponent::StopSpeaking()
{
	bTextSpeaking = false;
	TextSteps.Reset();
	CurrentTextStepIdx = 0;
	CurrentTextStepTimer = 0.0f;
}

void UIsrionFaceComponent::BindAudioComponent(UAudioComponent* AudioComponent)
{
	if (UAudioComponent* Old = BoundAudioComp.Get())
	{
		Old->OnAudioSingleEnvelopeValue.RemoveDynamic(this, &UIsrionFaceComponent::HandleAudioSingleEnvelopeValue);
	}

	BoundAudioComp = AudioComponent;
	AudioEnvelopeLevel = 0.0f;

	if (AudioComponent)
	{
		AudioComponent->OnAudioSingleEnvelopeValue.AddUniqueDynamic(this, &UIsrionFaceComponent::HandleAudioSingleEnvelopeValue);
	}
}

void UIsrionFaceComponent::HandleAudioSingleEnvelopeValue(const USoundWave* PlayingSoundWave, const float EnvelopeValue)
{
	AudioEnvelopeLevel = FMath::Clamp(EnvelopeValue, 0.0f, 1.0f);
}

void UIsrionFaceComponent::SetAudioLipSyncLevel(float NormalizedAmplitude0To1)
{
	AudioEnvelopeLevel = FMath::Clamp(NormalizedAmplitude0To1, 0.0f, 1.0f);
}

void UIsrionFaceComponent::SetExpressionMorph(FName MorphName, float TargetWeight, float BlendTime)
{
	if (MorphName.IsNone())
	{
		return;
	}

	const FIsrionFaceLipSyncSettings& LS = GetActiveLipSyncSettings();
	if (LS.AllowedExpressions.Num() > 0 && !LS.AllowedExpressions.Contains(MorphName))
	{
		return;
	}

	FExpressionTrack& Track = ExpressionTracks.FindOrAdd(MorphName);
	Track.Target = FMath::Clamp(TargetWeight, 0.0f, 1.0f);
	Track.BlendSpeed = (BlendTime > 0.001f) ? (1.0f / BlendTime) : 1000.0f;
}

void UIsrionFaceComponent::ClearAllExpressions(float BlendTime)
{
	const float Speed = (BlendTime > 0.001f) ? (1.0f / BlendTime) : 1000.0f;
	for (auto& Pair : ExpressionTracks)
	{
		Pair.Value.Target = 0.0f;
		Pair.Value.BlendSpeed = Speed;
	}
}

void UIsrionFaceComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	StepSimulation(DeltaTime);
}

void UIsrionFaceComponent::StepSimulation(float DeltaTime)
{

	if (!TargetMeshComp.IsValid())
	{
		ResolveTargetMeshComponent();
		if (!TargetMeshComp.IsValid())
		{
			return;
		}
	}

	// Дистанционный LOD (экономия CPU для дальних NPC)
	const FIsrionFaceLODSettings& LOD = GetActiveLODSettings();
	if (LOD.bEnableDistanceLOD && GetOwner())
	{
		if (const UWorld* World = GetWorld())
		{
			if (const APlayerController* PC = World->GetFirstPlayerController())
			{
				if (const APlayerCameraManager* Cam = PC->PlayerCameraManager)
				{
					const float DistSq = FVector::DistSquared(Cam->GetCameraLocation(), GetOwner()->GetActorLocation());
					if (DistSq > FMath::Square(LOD.MaxActiveDistanceCm))
					{
						return;
					}
					if (DistSq > FMath::Square(LOD.HalfRateDistanceCm))
					{
						LODAccumTime += DeltaTime;
						if (LODAccumTime < 0.066f)
						{
							return;
						}
						DeltaTime = LODAccumTime;
						LODAccumTime = 0.0f;
					}
				}
			}
		}
	}

	TickEyes(DeltaTime);
	TickLipSync(DeltaTime);
	TickExpressions(DeltaTime);
	PushMorphWeightsToMesh();
}

void UIsrionFaceComponent::TickEyes(float DeltaTime)
{
	// 1. Целевое базовое прикрытие век
	const bool bLocked = bForcedClosed || CurrentEyePreset.bEyesLockedClosed;
	const float TargetBase = bLocked
		? 1.0f
		: FMath::Clamp(
			(bHasManualOverride ? RuntimeBaseCloseOverride : CurrentEyePreset.BaseEyelidClose) + GetCharacterBaseCloseOffset(),
			0.0f, 1.0f);

	CurrentBaseClose = FMath::FInterpConstantTo(CurrentBaseClose, TargetBase, DeltaTime, BaseCloseBlendSpeed);

	// 2. Автоматическая машина моргания
	if (bLocked || !CurrentEyePreset.bBlinkingEnabled)
	{
		CurrentBlinkPulse = FMath::FInterpTo(CurrentBlinkPulse, 0.0f, DeltaTime, 12.0f);
		CurrentFinalBlinkWeight = FMath::Clamp(FMath::Max(CurrentBaseClose, CurrentBlinkPulse), 0.0f, 1.0f);
		return;
	}

	const float Speed = GetEffectiveSpeedMultiplier();
	const float CloseDur = FMath::Max(0.015f, CurrentEyePreset.CloseDurationSec / Speed);
	const float HoldDur  = FMath::Max(0.0f,   CurrentEyePreset.HoldClosedSec / Speed);
	const float OpenDur  = FMath::Max(0.020f, CurrentEyePreset.OpenDurationSec / Speed);

	PhaseTimer += DeltaTime;

	switch (BlinkPhase)
	{
	case EBlinkPhase::Waiting:
		CurrentBlinkPulse = 0.0f;
		if (PhaseTimer >= NextBlinkWaitSec)
		{
			BlinkPhase = EBlinkPhase::Closing;
			PhaseTimer = 0.0f;
			if (FMath::FRand() < CurrentEyePreset.DoubleBlinkChance)
			{
				PendingExtraBlinks = 1;
			}
		}
		break;

	case EBlinkPhase::Closing:
	{
		const float Alpha = FMath::Clamp(PhaseTimer / CloseDur, 0.0f, 1.0f);
		// Ускоренное смыкание (smoothstep)
		CurrentBlinkPulse = FMath::SmoothStep(0.0f, 1.0f, Alpha) * CurrentEyePreset.MaxBlinkWeight;
		if (Alpha >= 1.0f)
		{
			BlinkPhase = (HoldDur > 0.001f) ? EBlinkPhase::Holding : EBlinkPhase::Opening;
			PhaseTimer = 0.0f;
		}
		break;
	}

	case EBlinkPhase::Holding:
		CurrentBlinkPulse = CurrentEyePreset.MaxBlinkWeight;
		if (PhaseTimer >= HoldDur)
		{
			BlinkPhase = EBlinkPhase::Opening;
			PhaseTimer = 0.0f;
		}
		break;

	case EBlinkPhase::Opening:
	{
		const float Alpha = FMath::Clamp(PhaseTimer / OpenDur, 0.0f, 1.0f);
		CurrentBlinkPulse = (1.0f - FMath::SmoothStep(0.0f, 1.0f, Alpha)) * CurrentEyePreset.MaxBlinkWeight;
		if (Alpha >= 1.0f)
		{
			CurrentBlinkPulse = 0.0f;
			if (PendingExtraBlinks > 0)
			{
				PendingExtraBlinks--;
				BlinkPhase = EBlinkPhase::Waiting;
				NextBlinkWaitSec = FMath::FRandRange(0.06f, 0.14f);
				PhaseTimer = 0.0f;
			}
			else
			{
				BlinkPhase = EBlinkPhase::Waiting;
				ScheduleNextBlink();
			}
		}
		break;
	}
	}

	CurrentFinalBlinkWeight = FMath::Clamp(FMath::Max(CurrentBaseClose, CurrentBlinkPulse), 0.0f, 1.0f);
}

void UIsrionFaceComponent::TickLipSync(float DeltaTime)
{
	const FIsrionFaceLipSyncSettings& LS = GetActiveLipSyncSettings();
	FIsrionLipSyncVisemeWeights Target;

	// Приоритет 1: Текстовый липсинк (SpeakText по глобальной таблице букв)
	if (bTextSpeaking && LS.bEnableTextLipSync && TextSteps.IsValidIndex(CurrentTextStepIdx))
	{
		CurrentTextStepTimer += DeltaTime;
		while (TextSteps.IsValidIndex(CurrentTextStepIdx) && CurrentTextStepTimer >= TextSteps[CurrentTextStepIdx].DurationSec)
		{
			CurrentTextStepTimer -= TextSteps[CurrentTextStepIdx].DurationSec;
			CurrentTextStepIdx++;
		}

		if (TextSteps.IsValidIndex(CurrentTextStepIdx))
		{
			Target = TextSteps[CurrentTextStepIdx].Weights;
		}
		else
		{
			StopSpeaking();
		}
	}
	// Приоритет 2: Аудио-липсинк по огибающей AudioComponent
	else if (LS.bEnableAudioLipSync && AudioEnvelopeLevel > 0.015f)
	{
		if (BoundAudioComp.IsValid() && !BoundAudioComp->IsPlaying())
		{
			AudioEnvelopeLevel = 0.0f;
		}
		else
		{
			AudioPhaseTime += DeltaTime * 9.0f * LS.SpeedMultiplier;
			const float Env = FMath::Clamp(AudioEnvelopeLevel * LS.AudioEnvelopeGain, 0.0f, 1.0f);
			// Плавное естественное чередование открытой челюсти, O и E на звуке
			const float WaveO = FMath::Max(0.0f, FMath::Sin(AudioPhaseTime * 1.13f));
			const float WaveE = FMath::Max(0.0f, FMath::Sin(AudioPhaseTime * 1.71f + 1.9f));
			Target.JawOpen  = Env * (0.55f + 0.35f * (1.0f - WaveO * 0.5f));
			Target.VisemeO  = Env * WaveO * 0.60f;
			Target.VisemeE  = Env * WaveE * 0.50f;
		}
	}

	// Применить амплитуду персонажа и плавно сгладить
	const float Amp = FMath::Clamp(LS.Amplitude, 0.0f, 1.5f);
	const float Smooth = FMath::Max(1.0f, LS.SmoothingSpeed);
	CurrentVisemes.JawOpen    = FMath::FInterpTo(CurrentVisemes.JawOpen,    FMath::Clamp(Target.JawOpen * Amp, 0.0f, 1.0f),    DeltaTime, Smooth);
	CurrentVisemes.VisemeO    = FMath::FInterpTo(CurrentVisemes.VisemeO,    FMath::Clamp(Target.VisemeO * Amp, 0.0f, 1.0f),    DeltaTime, Smooth);
	CurrentVisemes.VisemeE    = FMath::FInterpTo(CurrentVisemes.VisemeE,    FMath::Clamp(Target.VisemeE * Amp, 0.0f, 1.0f),    DeltaTime, Smooth);
	CurrentVisemes.VisemePP   = FMath::FInterpTo(CurrentVisemes.VisemePP,   FMath::Clamp(Target.VisemePP * Amp, 0.0f, 1.0f),   DeltaTime, Smooth);
	CurrentVisemes.VisemeFF   = FMath::FInterpTo(CurrentVisemes.VisemeFF,   FMath::Clamp(Target.VisemeFF * Amp, 0.0f, 1.0f),   DeltaTime, Smooth);
	CurrentVisemes.MouthSmile = FMath::FInterpTo(CurrentVisemes.MouthSmile, FMath::Clamp(Target.MouthSmile * Amp, 0.0f, 1.0f), DeltaTime, Smooth);
}

void UIsrionFaceComponent::TickExpressions(float DeltaTime)
{
	for (auto& Pair : ExpressionTracks)
	{
		FExpressionTrack& T = Pair.Value;
		T.Current = FMath::FInterpConstantTo(T.Current, T.Target, DeltaTime, T.BlendSpeed);
	}
}

void UIsrionFaceComponent::PushMorphWeightsToMesh()
{
	USkeletalMeshComponent* Mesh = TargetMeshComp.Get();
	if (!Mesh)
	{
		return;
	}

	const FIsrionFaceMorphMapping& M = GetActiveMorphMapping();

	// Глаза
	if (!M.EyeBlinkBoth.IsNone())
	{
		Mesh->SetMorphTarget(M.EyeBlinkBoth, CurrentFinalBlinkWeight, false);
	}

	// Губы (липсинк)
	if (!M.JawOpen.IsNone())  { Mesh->SetMorphTarget(M.JawOpen,  CurrentVisemes.JawOpen,  false); }
	if (!M.VisemeO.IsNone())  { Mesh->SetMorphTarget(M.VisemeO,  CurrentVisemes.VisemeO,  false); }
	if (!M.VisemeE.IsNone())  { Mesh->SetMorphTarget(M.VisemeE,  CurrentVisemes.VisemeE,  false); }
	if (!M.VisemePP.IsNone()) { Mesh->SetMorphTarget(M.VisemePP, CurrentVisemes.VisemePP, false); }
	if (!M.VisemeFF.IsNone()) { Mesh->SetMorphTarget(M.VisemeFF, CurrentVisemes.VisemeFF, false); }

	// Улыбка (берём максимум между липсинком и ручной эмоцией)
	float SmileVal = CurrentVisemes.MouthSmile;
	if (const FExpressionTrack* SmileTrack = ExpressionTracks.Find(M.MouthSmile))
	{
		SmileVal = FMath::Max(SmileVal, SmileTrack->Current);
	}
	if (!M.MouthSmile.IsNone())
	{
		Mesh->SetMorphTarget(M.MouthSmile, SmileVal, false);
	}

	// Все остальные кастомные эмоции
	for (const auto& Pair : ExpressionTracks)
	{
		if (Pair.Key != M.MouthSmile && !Pair.Key.IsNone())
		{
			Mesh->SetMorphTarget(Pair.Key, Pair.Value.Current, false);
		}
	}
}
