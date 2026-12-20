// Copyright (c) 2026 Isrion Team. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "IsrionFaceDataTypes.h"
#include "IsrionFaceSettings.generated.h"

class UMaterialInterface;

/**
 * Глобальные настройки плагина Isrion Face (Project Settings -> Plugins -> Isrion Face).
 * Здесь задаются:
 *  - Глобальная библиотека пресетов/реакций глаз (Sleep, Tired, Normal, Talking, Nervous, Focusing, Darkness, EyeIrritation, и любые свои).
 *  - Параметры числовой шкалы активности моргания (0 = глаза закрыты, 1 = редко, 5 = норма, 8..10 = часто/быстро).
 *  - Глобальная таблица букв (русский + английский + пунктуация) для текстового липсинка.
 *  - Мастер-материалы плагина (/IsrionFace/Materials/...).
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Isrion Face"))
class ISRIONFACE_API UIsrionFaceSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UIsrionFaceSettings();

	// UDeveloperSettings interface
	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }
	virtual FName GetSectionName() const override { return TEXT("IsrionFace"); }

	/** Быстрый доступ к глобальным настройкам из C++ и Blueprint. */
	UFUNCTION(BlueprintPure, Category = "Isrion Face|Settings")
	static const UIsrionFaceSettings* Get();

	/** Пресет глаз по умолчанию, если у персонажа не выбран другой. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Eyes|Presets")
	FName DefaultEyePresetName = TEXT("Normal");

	/** Глобальный список пресетов/реакций глаз. Можно свободно добавлять свои сущности и реакции! */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Eyes|Presets", meta = (TitleProperty = "PresetName"))
	TArray<FIsrionEyeStatePreset> EyeStatePresets;

	/** Порог числовой шкалы (<= этого значения глаза полностью закрываются, как во сне). По умолчанию 0.05. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Eyes|Activity Scale (0..10)", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ActivityClosedThreshold = 0.05f;

	/** Интервал моргания (сек) при уровне активности = 1 (очень редко). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Eyes|Activity Scale (0..10)", meta = (ClampMin = "1.0", ClampMax = "30.0"))
	float ActivityLevel1IntervalSec = 10.0f;

	/** Интервал моргания (сек) при уровне активности = 5 (норма). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Eyes|Activity Scale (0..10)", meta = (ClampMin = "0.5", ClampMax = "15.0"))
	float ActivityLevel5IntervalSec = 4.0f;

	/** Интервал моргания (сек) при уровне активности = 10 (максимально часто). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Eyes|Activity Scale (0..10)", meta = (ClampMin = "0.1", ClampMax = "3.0"))
	float ActivityLevel10IntervalSec = 0.35f;

	/** Глобальный список правил букв для текстового липсинка (русские, английские, паузы). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "LipSync|Text Letters", meta = (TitleProperty = "RuleName"))
	TArray<FIsrionLipSyncLetterRule> LipSyncLetterRules;

	/** Базовая скорость чтения текста по умолчанию (символов в секунду), если в SpeakText не задана длительность. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "LipSync|Text Letters", meta = (ClampMin = "3.0", ClampMax = "40.0"))
	float DefaultCharsPerSecond = 14.0f;

	/** Мастер-материал ресниц (внутри плагина /IsrionFace/Materials/M_IsrionFace_Eyelashes). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Materials|Defaults")
	TSoftObjectPtr<UMaterialInterface> DefaultEyelashesMaterial;

	/** Мастер-материал зубов и дёсен (/IsrionFace/Materials/M_IsrionFace_Teeth). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Materials|Defaults")
	TSoftObjectPtr<UMaterialInterface> DefaultTeethMaterial;

	/** Мастер-материал полости рта (/IsrionFace/Materials/M_IsrionFace_MouthInterior). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Materials|Defaults")
	TSoftObjectPtr<UMaterialInterface> DefaultMouthInteriorMaterial;

	/** Мастер-материал внутренней кромки губ (/IsrionFace/Materials/M_IsrionFace_InnerLip). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Materials|Defaults")
	TSoftObjectPtr<UMaterialInterface> DefaultInnerLipMaterial;

	/** Мастер-материал языка (/IsrionFace/Materials/M_IsrionFace_Tongue). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Materials|Defaults")
	TSoftObjectPtr<UMaterialInterface> DefaultTongueMaterial;

	/** Git-репозиторий плагина и агентских скиллов (используется кнопкой «Обновить скилл» в панели Isrion Face). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Skills|Repository")
	FString SkillRepositoryUrl = TEXT("https://github.com/Mmitekk/IsrionFace.git");

	/** Ветка репозитория, из которой подтягивается актуальный скилл. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Skills|Repository")
	FString SkillRepositoryBranch = TEXT("main");

	/** Относительный путь к папке скилла внутри репозитория и внутри плагина. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Skills|Repository")
	FString SkillRelativePathInRepo = TEXT("Skills/isrion-face-rig");

	/** Опциональный путь к локальному клону репозитория (например D:/GitHub/IsrionFace). Если задан и содержит .git — сначала делает git pull. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Skills|Repository")
	FString LocalSkillRepoPath = TEXT("D:/GitHub/IsrionFace");

	/** Также зеркалировать обновлённый скилл в %USERPROFILE%/.agents/skills/isrion-face-rig для внешних агентов. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Skills|Repository")
	bool bSyncToGlobalAgentSkills = true;

	/** Найти пресет глаз по имени. Возвращает true если найден. */
	UFUNCTION(BlueprintPure, Category = "Isrion Face|Settings")
	bool FindEyeStatePreset(FName PresetName, FIsrionEyeStatePreset& OutPreset) const;

	/** Получить список всех доступных имён пресетов глаз. */
	UFUNCTION(BlueprintPure, Category = "Isrion Face|Settings")
	TArray<FName> GetAllEyePresetNames() const;

	/** Вычислить параметры моргания по универсальной числовой шкале 0..10 (0 = закрыты, 1 = редко, 5 = норма, 10 = очень часто/быстро). */
	UFUNCTION(BlueprintPure, Category = "Isrion Face|Settings")
	FIsrionEyeStatePreset EvaluateActivityLevel(float ActivityLevel0To10) const;

	/** Найти веса визем и множитель длительности для одного символа текста по глобальной таблице букв. */
	bool EvaluateLetter(TCHAR Char, FIsrionLipSyncVisemeWeights& OutWeights, float& OutDurationScale) const;

private:
	void InitDefaultEyePresets();
	void InitDefaultLipSyncRules();
};
