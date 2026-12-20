// Copyright (c) 2026 Isrion Team. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "IsrionFaceDataTypes.generated.h"

/**
 * Пресет состояния/реакции глаз (сон, усталость, норма, разговор, волнение, попало в глаз и т.д.).
 * Редактируется глобально в Project Settings -> Plugins -> Isrion Face.
 */
USTRUCT(BlueprintType)
struct ISRIONFACE_API FIsrionEyeStatePreset
{
	GENERATED_BODY()

	/** Уникальное имя пресета (используется в Blueprint-ноде SetEyeStatePreset), например Sleep, Tired, Normal, Nervous. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eye State")
	FName PresetName = TEXT("Normal");

	/** Понятное описание состояния для дизайнера. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eye State")
	FText Description;

	/** Включено ли автоматическое моргание в этом состоянии. Если false + bEyesLockedClosed=true -> глаза закрыты (сон). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eye State")
	bool bBlinkingEnabled = true;

	/** Если true, глаза принудительно полностью закрываются (1.0) и не открываются (сон, обморок, смерть). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eye State")
	bool bEyesLockedClosed = false;

	/** Базовый уровень прикрытия век в покое (0.0 = широко открыты, 0.25 = усталость/прищур, 1.0 = закрыты). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eye State", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BaseEyelidClose = 0.0f;

	/** Максимальный вес морфа при полном смыкании века в момент моргания. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eye State", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MaxBlinkWeight = 1.0f;

	/** Минимальная пауза между морганиями (секунды). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eye State|Timing", meta = (ClampMin = "0.08", ClampMax = "30.0"))
	float IntervalMinSec = 3.0f;

	/** Максимальная пауза между морганиями (секунды). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eye State|Timing", meta = (ClampMin = "0.10", ClampMax = "60.0"))
	float IntervalMaxSec = 5.8f;

	/** Длительность фазы закрытия век (секунды). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eye State|Timing", meta = (ClampMin = "0.02", ClampMax = "2.0"))
	float CloseDurationSec = 0.065f;

	/** Длительность удержания век закрытыми (секунды). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eye State|Timing", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float HoldClosedSec = 0.025f;

	/** Длительность фазы открытия век (секунды). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eye State|Timing", meta = (ClampMin = "0.03", ClampMax = "2.5"))
	float OpenDurationSec = 0.125f;

	/** Вероятность двойного моргания (0.0..1.0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eye State|Timing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DoubleBlinkChance = 0.12f;

	/** Общий множитель скорости моргания (>1 быстрее, <1 медленнее/вяло). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eye State|Timing", meta = (ClampMin = "0.1", ClampMax = "5.0"))
	float SpeedMultiplier = 1.0f;
};

/**
 * Веса 6 базовых морфов губ для одной буквы/фонемы.
 */
USTRUCT(BlueprintType)
struct ISRIONFACE_API FIsrionLipSyncVisemeWeights
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visemes", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float JawOpen = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visemes", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float VisemeO = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visemes", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float VisemeE = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visemes", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float VisemePP = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visemes", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float VisemeFF = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visemes", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MouthSmile = 0.0f;
};

/**
 * Правило реакции липсинка на набор букв/символов из текста.
 * Редактируется глобально в Project Settings -> Plugins -> Isrion Face.
 */
USTRUCT(BlueprintType)
struct ISRIONFACE_API FIsrionLipSyncLetterRule
{
	GENERATED_BODY()

	/** Название группы букв (например "Гласные А/Я", "Округлые О/У", "Губные П/Б/М"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LipSync")
	FName RuleName = TEXT("Vowels_A");

	/** Список символов/букв (без разделителей, регистр не важен), например "АЯAa". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LipSync")
	FString Letters;

	/** Целевые веса морфов губ при произнесении этих букв. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LipSync")
	FIsrionLipSyncVisemeWeights Weights;

	/** Множитель длительности шага на этом символе (например 1.3 для гласных, 2.5 для запятой/точки). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LipSync", meta = (ClampMin = "0.2", ClampMax = "5.0"))
	float DurationScale = 1.0f;
};

/**
 * Имена Morph Targets на SkeletalMesh (по умолчанию совпадают со скиллом isrion-face-rig).
 */
USTRUCT(BlueprintType)
struct ISRIONFACE_API FIsrionFaceMorphMapping
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Morph Names")
	FName EyeBlinkBoth = TEXT("eyeBlinkBoth");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Morph Names")
	FName EyeBlinkLeft = TEXT("eyeBlinkLeft");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Morph Names")
	FName EyeBlinkRight = TEXT("eyeBlinkRight");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Morph Names")
	FName JawOpen = TEXT("jawOpen");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Morph Names")
	FName VisemeO = TEXT("viseme_O");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Morph Names")
	FName VisemeE = TEXT("viseme_E");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Morph Names")
	FName VisemePP = TEXT("viseme_PP");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Morph Names")
	FName VisemeFF = TEXT("viseme_FF");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Morph Names")
	FName MouthSmile = TEXT("mouthSmile");
};

/**
 * Параметры материалов лица для конкретного персонажа (создаются и обновляются через панель Isrion Face).
 */
USTRUCT(BlueprintType)
struct ISRIONFACE_API FIsrionFaceMaterialSettings
{
	GENERATED_BODY()

	/** Оттенок ресниц (по умолчанию тёплый тёмно-коричневый). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Materials|Eyelashes")
	FLinearColor LashTint = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);

	/** Порог альфа-маски ресниц (меньше = гуще, больше = тоньше волоски). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Materials|Eyelashes", meta = (ClampMin = "0.05", ClampMax = "0.85"))
	float LashAlphaClip = 0.22f;

	/** Шероховатость ресниц. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Materials|Eyelashes", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float LashRoughness = 0.65f;

	/** Оттенок зубов и дёсен (белый = оригинальная текстура эмали). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Materials|Teeth")
	FLinearColor TeethTint = FLinearColor(1.0f, 0.98f, 0.95f, 1.0f);

	/** Мягкая подсветка эмали в тени рта, чтобы зубы не выглядели серыми (0.0..0.25). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Materials|Teeth", meta = (ClampMin = "0.0", ClampMax = "0.30"))
	float TeethAmbientFill = 0.08f;

	/** Шероховатость эмали зубов. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Materials|Teeth", meta = (ClampMin = "0.05", ClampMax = "0.8"))
	float TeethRoughness = 0.22f;

	/** Цвет глубины полости рта (MouthBag). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Materials|Mouth")
	FLinearColor MouthInteriorColor = FLinearColor(0.015f, 0.003f, 0.004f, 1.0f);

	/** Цвет внутренней кромки губ. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Materials|Mouth")
	FLinearColor InnerLipColor = FLinearColor(0.14f, 0.040f, 0.045f, 1.0f);

	/** Цвет языка. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Materials|Mouth")
	FLinearColor TongueColor = FLinearColor(0.22f, 0.052f, 0.058f, 1.0f);
};

/**
 * Персональные настройки липсинка и доступных мимик персонажа.
 */
USTRUCT(BlueprintType)
struct ISRIONFACE_API FIsrionFaceLipSyncSettings
{
	GENERATED_BODY()

	/** Разрешить текстовый липсинк (SpeakText). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LipSync")
	bool bEnableTextLipSync = true;

	/** Разрешить аудио-липсинк по амплитуде AudioComponent. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LipSync")
	bool bEnableAudioLipSync = true;

	/** Скорость артикуляции (множитель скорости шевеления губ для конкретного персонажа). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LipSync", meta = (ClampMin = "0.25", ClampMax = "3.0"))
	float SpeedMultiplier = 1.0f;

	/** Общая амплитуда открытия рта и визем (0.0..1.5). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LipSync", meta = (ClampMin = "0.0", ClampMax = "1.5"))
	float Amplitude = 0.90f;

	/** Скорость сглаживания переходов между фонемами (единиц/сек). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LipSync", meta = (ClampMin = "2.0", ClampMax = "40.0"))
	float SmoothingSpeed = 16.0f;

	/** Усиление аудио-сигнала для AudioComponent липсинка. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LipSync", meta = (ClampMin = "0.2", ClampMax = "8.0"))
	float AudioEnvelopeGain = 2.6f;

	/** Список разрешённых дополнительных морфов мимики на этом персонаже (пустой = разрешены все). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LipSync")
	TArray<FName> AllowedExpressions;
};

/**
 * Оптимизация CPU: отключение обновления лица на дальней дистанции от камеры.
 */
USTRUCT(BlueprintType)
struct ISRIONFACE_API FIsrionFaceLODSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Performance")
	bool bEnableDistanceLOD = true;

	/** Дистанция (см), дальше которой анимация глаз и губ ставится на паузу (по умолчанию 18 м). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Performance", meta = (ClampMin = "200.0", ClampMax = "10000.0"))
	float MaxActiveDistanceCm = 1800.0f;

	/** Дистанция (см), на которой снижается частота обновления до 15 Гц. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Performance", meta = (ClampMin = "100.0", ClampMax = "6000.0"))
	float HalfRateDistanceCm = 900.0f;
};
