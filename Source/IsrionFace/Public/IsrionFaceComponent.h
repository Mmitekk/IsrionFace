// Copyright (c) 2026 Isrion Team. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "IsrionFaceDataTypes.h"
#include "IsrionFaceComponent.generated.h"

class USkeletalMeshComponent;
class UAudioComponent;
class UIsrionFaceProfileAsset;

/**
 * Рантайм-компонент анимации лица (моргание, состояния глаз, текстовый и аудио-липсинк, эмоции).
 * Вешается на AI_Character или любого актора с SkeletalMeshComponent (рядом с UIsrionHairComponent).
 */
UCLASS(ClassGroup = (Isrion), meta = (BlueprintSpawnableComponent, DisplayName = "Isrion Face Component"))
class ISRIONFACE_API UIsrionFaceComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UIsrionFaceComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Обновить симуляцию глаз, липсинка и мимики на один шаг DeltaTime (удобно для превью и автотестов). */
	UFUNCTION(BlueprintCallable, Category = "Isrion Face|State")
	void StepSimulation(float DeltaTime);

	// =========================================================================
	// НАСТРОЙКИ НА ПЕРСОНАЖЕ
	// =========================================================================

	/** Профиль лица конкретного персонажа (DA_<Имя>_FaceProfile). Если не указан — используются локальные поля ниже и Project Settings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Isrion Face|Profile")
	TObjectPtr<UIsrionFaceProfileAsset> FaceProfile;

	/** Имя целевого SkeletalMeshComponent на владельце (например "AutoRigBodyMesh" или "Mesh"). Пусто = автопоиск первого меша с морфами. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Isrion Face|Setup")
	FName TargetMeshComponentName = NAME_None;

	/** Пресет глаз по умолчанию, если FaceProfile не назначен. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Isrion Face|Eyes")
	FName FallbackEyePresetName = TEXT("Normal");

	/** Индивидуальный множитель частоты моргания (если FaceProfile не задан). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Isrion Face|Eyes", meta = (ClampMin = "0.1", ClampMax = "4.0"))
	float FallbackFrequencyMultiplier = 1.0f;

	/** Индивидуальный множитель скорости моргания (если FaceProfile не задан). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Isrion Face|Eyes", meta = (ClampMin = "0.2", ClampMax = "4.0"))
	float FallbackSpeedMultiplier = 1.0f;

	/** Настройки липсинка (если FaceProfile не задан). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Isrion Face|LipSync")
	FIsrionFaceLipSyncSettings FallbackLipSyncSettings;

	/** Маппинг имён морфов (если FaceProfile не задан). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Isrion Face|Morphs")
	FIsrionFaceMorphMapping FallbackMorphMapping;

	/** Настройки LOD по дистанции (если FaceProfile не задан). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Isrion Face|Performance")
	FIsrionFaceLODSettings FallbackLODSettings;

	// =========================================================================
	// BLUEPRINT-НОДЫ УПРАВЛЕНИЯ ГЛАЗАМИ
	// =========================================================================

	/**
	 * Переключить состояние глаз на любой пресет из Project Settings -> Isrion Face
	 * (например: Normal, Sleep, Tired, Talking, Nervous, Focusing, Darkness, EyeIrritation, Unconscious или любой свой).
	 */
	UFUNCTION(BlueprintCallable, Category = "Isrion Face|Eyes")
	bool SetEyeStatePreset(FName PresetName, float BlendTime = 0.25f);

	/**
	 * Универсальная числовая нода активности моргания (0..10):
	 *   0      = глаза полностью закрыты, не моргает (сон);
	 *   1..2   = очень редкое медленное моргание (усталость/разглядывает);
	 *   4..5   = обычное спокойное моргание;
	 *   6..7   = активное (разговор / лёгкое волнение);
	 *   8..10  = очень частое быстрое моргание (сильное волнение / попало в глаз).
	 */
	UFUNCTION(BlueprintCallable, Category = "Isrion Face|Eyes")
	void SetEyeActivityLevel(float ActivityLevel0To10, float BlendTime = 0.25f);

	/** Снять переопределение числовой шкалы и вернуться к текущему именованному пресету. */
	UFUNCTION(BlueprintCallable, Category = "Isrion Face|Eyes")
	void ClearEyeActivityLevel(float BlendTime = 0.25f);

	/** Принудительно закрыть или открыть глаза (сон, обморок, зажмурился). Перекрывает моргание, пока bClosed = true. */
	UFUNCTION(BlueprintCallable, Category = "Isrion Face|Eyes")
	void SetEyesClosed(bool bClosed, float BlendTime = 0.25f);

	/** Тонкое ручное переопределение частоты, скорости и базового прикрытия век (удобно привязывать к Fatigue/Stress в StateTree). */
	UFUNCTION(BlueprintCallable, Category = "Isrion Face|Eyes")
	void SetEyeBlinkOverride(float FrequencyMultiplier = 1.0f, float SpeedMultiplier = 1.0f, float BaseEyelidClose = 0.0f, float BlendTime = 0.25f);

	/** Вернуть глаза к пресету по умолчанию из FaceProfile (или FallbackEyePresetName) и сбросить ручные оверрайды. */
	UFUNCTION(BlueprintCallable, Category = "Isrion Face|Eyes")
	void ResetEyeStateToDefault(float BlendTime = 0.30f);

	/** Запустить однократное (или двойное) моргание прямо сейчас. */
	UFUNCTION(BlueprintCallable, Category = "Isrion Face|Eyes")
	void TriggerBlink(bool bDoubleBlink = false);

	// =========================================================================
	// BLUEPRINT-НОДЫ УПРАВЛЕНИЯ ГУБАМИ, ЛИПСИНКОМ И МИМИКОЙ
	// =========================================================================

	/**
	 * Запустить текстовый липсинк по глобальной таблице букв из Project Settings -> Isrion Face.
	 * Если DurationSeconds > 0, скорость автоматически подгоняется под длительность аудиофразы.
	 */
	UFUNCTION(BlueprintCallable, Category = "Isrion Face|LipSync")
	void SpeakText(const FString& Text, float DurationSeconds = 0.0f, float CharsPerSecond = 0.0f);

	/** Плавно остановить речь/липсинк и вернуть губы в покой. */
	UFUNCTION(BlueprintCallable, Category = "Isrion Face|LipSync")
	void StopSpeaking();

	/** Подписаться на AudioComponent (огибающая громкости будет автоматически двигать губы). Передайте nullptr чтобы отвязать. */
	UFUNCTION(BlueprintCallable, Category = "Isrion Face|LipSync")
	void BindAudioComponent(UAudioComponent* AudioComponent);

	/** Ручная подача нормализованной громкости голоса (0..1) для кастомного аудио/TTS-движка. */
	UFUNCTION(BlueprintCallable, Category = "Isrion Face|LipSync")
	void SetAudioLipSyncLevel(float NormalizedAmplitude0To1);

	/** Плавно задать вес любого морфа мимики (например mouthSmile). */
	UFUNCTION(BlueprintCallable, Category = "Isrion Face|Expression")
	void SetExpressionMorph(FName MorphName, float TargetWeight, float BlendTime = 0.20f);

	/** Плавно сбросить все активные эмоции/мимики в 0. */
	UFUNCTION(BlueprintCallable, Category = "Isrion Face|Expression")
	void ClearAllExpressions(float BlendTime = 0.25f);

	// =========================================================================
	// ПРОФИЛЬ, МЕШ И ДИАГНОСТИКА
	// =========================================================================

	/** Применить новый DataAsset-профиль лица на лету (включая пресет по умолчанию и настройки липсинка). */
	UFUNCTION(BlueprintCallable, Category = "Isrion Face|Profile")
	void ApplyFaceProfile(UIsrionFaceProfileAsset* NewProfile, bool bApplyMaterialsToMesh = false);

	/** Явно указать целевой SkeletalMeshComponent. */
	UFUNCTION(BlueprintCallable, Category = "Isrion Face|Setup")
	void SetTargetMeshComponent(USkeletalMeshComponent* InMeshComponent);

	UFUNCTION(BlueprintPure, Category = "Isrion Face|State")
	FName GetCurrentEyePresetName() const { return CurrentEyePreset.PresetName; }

	UFUNCTION(BlueprintPure, Category = "Isrion Face|State")
	bool IsSpeaking() const { return bTextSpeaking || AudioEnvelopeLevel > 0.02f; }

	UFUNCTION(BlueprintPure, Category = "Isrion Face|State")
	float GetCurrentBlinkWeight() const { return CurrentFinalBlinkWeight; }

	UFUNCTION(BlueprintPure, Category = "Isrion Face|State")
	USkeletalMeshComponent* GetTargetMeshComponent() const { return TargetMeshComp.Get(); }

private:
	enum class EBlinkPhase : uint8
	{
		Waiting,
		Closing,
		Holding,
		Opening
	};

	struct FTextPhonemeStep
	{
		FIsrionLipSyncVisemeWeights Weights;
		float DurationSec = 0.07f;
	};

	struct FExpressionTrack
	{
		float Current = 0.0f;
		float Target = 0.0f;
		float BlendSpeed = 5.0f;
	};

	TWeakObjectPtr<USkeletalMeshComponent> TargetMeshComp;
	TWeakObjectPtr<UAudioComponent> BoundAudioComp;

	// Активный пресет и плавный бленд базового закрытия век
	FIsrionEyeStatePreset CurrentEyePreset;
	bool bUsingActivityLevel = false;
	float ActiveActivityLevel = 5.0f;
	bool bForcedClosed = false;
	float RuntimeFreqOverride = 1.0f;
	float RuntimeSpeedOverride = 1.0f;
	float RuntimeBaseCloseOverride = 0.0f;
	bool bHasManualOverride = false;

	// Состояние машины моргания
	EBlinkPhase BlinkPhase = EBlinkPhase::Waiting;
	float PhaseTimer = 0.0f;
	float NextBlinkWaitSec = 2.0f;
	int32 PendingExtraBlinks = 0;
	float CurrentBaseClose = 0.0f;
	float BaseCloseBlendSpeed = 4.0f;
	float CurrentBlinkPulse = 0.0f;
	float CurrentFinalBlinkWeight = 0.0f;

	// Текстовый липсинк
	bool bTextSpeaking = false;
	TArray<FTextPhonemeStep> TextSteps;
	int32 CurrentTextStepIdx = 0;
	float CurrentTextStepTimer = 0.0f;

	// Аудио-липсинк
	float AudioEnvelopeLevel = 0.0f;
	float AudioPhaseTime = 0.0f;

	// Сглаженные текущие веса 6 морфов губ
	FIsrionLipSyncVisemeWeights CurrentVisemes;

	// Дополнительные эмоции
	TMap<FName, FExpressionTrack> ExpressionTracks;

	// LOD-таймер
	float LODAccumTime = 0.0f;

	void ResolveTargetMeshComponent();
	const FIsrionFaceMorphMapping& GetActiveMorphMapping() const;
	const FIsrionFaceLipSyncSettings& GetActiveLipSyncSettings() const;
	const FIsrionFaceLODSettings& GetActiveLODSettings() const;
	float GetEffectiveFrequencyMultiplier() const;
	float GetEffectiveSpeedMultiplier() const;
	float GetCharacterBaseCloseOffset() const;

	void ScheduleNextBlink();
	void TickEyes(float DeltaTime);
	void TickLipSync(float DeltaTime);
	void TickExpressions(float DeltaTime);
	void PushMorphWeightsToMesh();

	UFUNCTION()
	void HandleAudioSingleEnvelopeValue(const USoundWave* PlayingSoundWave, const float EnvelopeValue);
};
