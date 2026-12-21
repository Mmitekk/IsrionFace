// Copyright (c) 2026 Isrion Team. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "IsrionFaceDataTypes.h"
#include "IsrionFaceAssetFactory.generated.h"

class USkeletalMesh;
class UMaterialInterface;
class UMaterialInstanceConstant;
class UIsrionFaceProfileAsset;

/**
 * Снимок настроек одного персонажа для JSON-бэкапа (Saved/IsrionFace/<Mesh>_<CRC32>.face.json).
 */
USTRUCT()
struct ISRIONFACEEDITOR_API FIsrionFaceCharacterBackupData
{
	GENERATED_BODY()

	UPROPERTY()
	int32 SchemaVersion = 1;

	UPROPERTY()
	FString SavedAtUtc;

	UPROPERTY()
	FString TargetMeshPath;

	UPROPERTY()
	FString ProfilePath;

	UPROPERTY()
	FName DefaultEyePresetName = TEXT("Normal");

	UPROPERTY()
	float DefaultEyeActivityLevel = -1.0f;

	UPROPERTY()
	float CharacterBlinkFrequencyMultiplier = 1.0f;

	UPROPERTY()
	float CharacterBlinkSpeedMultiplier = 1.0f;

	UPROPERTY()
	float CharacterBaseEyelidOffset = 0.0f;

	UPROPERTY()
	FIsrionFaceMaterialSettings MaterialSettings;

	UPROPERTY()
	FIsrionFaceLipSyncSettings LipSyncSettings;

	UPROPERTY()
	FIsrionFaceMorphMapping MorphMapping;

	UPROPERTY()
	FIsrionFaceLODSettings LODSettings;
};

/**
 * Снимок глобальных настроек Project Settings -> Plugins -> Isrion Face для JSON-бэкапа.
 */
USTRUCT()
struct ISRIONFACEEDITOR_API FIsrionFaceGlobalSettingsBackupData
{
	GENERATED_BODY()

	UPROPERTY()
	int32 SchemaVersion = 1;

	UPROPERTY()
	FString SavedAtUtc;

	UPROPERTY()
	FName DefaultEyePresetName = TEXT("Normal");

	UPROPERTY()
	TArray<FIsrionEyeStatePreset> EyeStatePresets;

	UPROPERTY()
	float ActivityClosedThreshold = 0.05f;

	UPROPERTY()
	float ActivityLevel1IntervalSec = 10.0f;

	UPROPERTY()
	float ActivityLevel5IntervalSec = 4.0f;

	UPROPERTY()
	float ActivityLevel10IntervalSec = 0.35f;

	UPROPERTY()
	TArray<FIsrionLipSyncLetterRule> LipSyncLetterRules;

	UPROPERTY()
	float DefaultCharsPerSecond = 14.0f;

	UPROPERTY()
	FString SkillRepositoryUrl;

	UPROPERTY()
	FString SkillRepositoryBranch;

	UPROPERTY()
	FString SkillRelativePathInRepo;

	UPROPERTY()
	FString LocalSkillRepoPath;

	UPROPERTY()
	bool bSyncToGlobalAgentSkills = true;
};

/**
 * Резервная копия исходных слотов материалов SkeletalMesh до применения материалов IsrionFace.
 * Позволяет в 1 клик вернуть оригинальные материалы меша (защита от случайной перезаписи).
 */
USTRUCT()
struct ISRIONFACEEDITOR_API FIsrionFaceOriginalMaterialsBackup
{
	GENERATED_BODY()

	UPROPERTY()
	FString SavedAtUtc;

	UPROPERTY()
	FString TargetMeshPath;

	UPROPERTY()
	TArray<FString> SlotNames;

	UPROPERTY()
	TArray<FString> MaterialPaths;
};

/**
 * Диагностика готовности SkeletalMesh к работе с Isrion Face.
 */
struct ISRIONFACEEDITOR_API FIsrionFaceMeshDiagnostic
{
	int32 FoundStandardMorphs = 0;
	int32 TotalStandardMorphs = 9;
	int32 FoundFaceMaterialSlots = 0;
	int32 FoundIsrionNamedSlots = 0;
	int32 TotalFaceMaterialSlots = 5;
	TArray<FName> MissingMorphs;
	TArray<FString> FoundSlotSummary;

	/** true, если меш уже подготовлен скиллом isrion-face-rig (есть морфы лица и слоты материалов лица). */
	bool IsReadyForMaterials() const { return FoundStandardMorphs >= 6 && FoundFaceMaterialSlots >= 3; }

	/** true, если меш НЕ подготовлен скиллом (0 морфов и нет слотов M_IsrionFace_*), но есть чужой слот типа Eyelashes с другой UV. */
	bool HasLegacyUvMismatchRisk() const { return FoundStandardMorphs == 0 && FoundIsrionNamedSlots == 0; }
};

/**
 * Фабрика ассетов плагина Isrion Face:
 *  - Создаёт/пересобирает встроенные текстуры и 5 мастер-материалов в /IsrionFace/
 *  - Создаёт/обновляет персональные MaterialInstanceConstant (MI_*) и назначает их на слоты SKM
 *  - Создаёт/обновляет профиль лица персонажа (DA_*_FaceProfile)
 */
UCLASS()
class ISRIONFACEEDITOR_API UIsrionFaceAssetFactory : public UObject
{
	GENERATED_BODY()

public:
	/** Убедиться, что текстуры и 5 мастер-материалов плагина в /IsrionFace/ созданы и сохранены. */
	static bool EnsurePluginMasterAssets(bool bForceRebuild = false, FString* OutReport = nullptr);

	/** Создать или обновить персональные MI_* материалы для SKM и назначить их в подходящие слоты. */
	static bool ApplyFaceMaterialsToMesh(
		USkeletalMesh* Mesh,
		const FIsrionFaceMaterialSettings& MatSettings,
		UIsrionFaceProfileAsset* OptionalProfile = nullptr,
		bool bSaveAssets = true,
		FString* OutReport = nullptr);

	/** Создать или обновить DataAsset-профиль лица (DA_<CleanName>_FaceProfile) рядом с SKM. */
	static UIsrionFaceProfileAsset* CreateOrUpdateFaceProfile(
		USkeletalMesh* Mesh,
		UIsrionFaceProfileAsset* ExistingProfile,
		const FName& DefaultEyePreset,
		float DefaultEyeActivityLevel,
		float CharBlinkFreqMul,
		float CharBlinkSpeedMul,
		float CharBaseCloseOffset,
		const FIsrionFaceLipSyncSettings& LipSyncSettings,
		const FIsrionFaceMaterialSettings& MaterialSettings,
		bool bSaveAsset = true,
		FString* OutReport = nullptr);

	/** Попытаться автоматически найти DA_*_FaceProfile для данного SkeletalMesh. */
	static UIsrionFaceProfileAsset* AutoFindFaceProfileForMesh(USkeletalMesh* Mesh);

	/** Проверить наличие 9 стандартных морфов и 5 слотов материалов лица на SkeletalMesh. */
	static FIsrionFaceMeshDiagnostic DiagnoseMesh(USkeletalMesh* Mesh, const FIsrionFaceMorphMapping& MorphMap = FIsrionFaceMorphMapping());

	/** Полный путь к папке скилла внутри плагина (Plugins/IsrionFace/Skills/isrion-face-rig). */
	static FString GetPluginSkillDirectory();

	/** Короткий статус установленного скилла (наличие SKILL.md, кол-во скриптов, дата изменения). */
	static FString GetSkillStatusSummary();

	/**
	 * Обновить скилл из GitHub/локального репо (см. Project Settings -> Plugins -> Isrion Face -> Skills),
	 * скопировать в Plugins/IsrionFace/Skills/... (и при включении в ~/.agents/skills/...)
	 * и горячо перезагрузить @agent_skill в UE 5.9 AI Assistant / MCP.
	 */
	static bool UpdateSkillFromRepository(FString* OutReport = nullptr);

	/** Сохранить пакет ассета на диск. */
	static bool SaveAssetPackage(UObject* Asset, FString* OutError = nullptr);

	// =========================================================================
	// БЭКАП И ВОССТАНОВЛЕНИЕ (JSON, по единому стандарту с IsrionCloth / IsrionAutoRig)
	// =========================================================================

	/** Папка бэкапов плагина: <Project>/Saved/IsrionFace */
	static FString GetBackupRootDirectory();

	/** Путь к файлу актуального JSON-бэкапа конкретного персонажа (<MeshName>_<CRC32>.face.json). */
	static FString GetCharacterBackupFilePath(USkeletalMesh* Mesh);

	/** Путь к файлу актуального JSON-бэкапа глобальных настроек (GlobalSettings.isrionface.json). */
	static FString GetGlobalSettingsBackupFilePath();

	/** Есть ли сохранённый JSON-бэкап для указанного персонажа. */
	static bool HasCharacterBackup(USkeletalMesh* Mesh);

	/** Есть ли сохранённый JSON-бэкап глобальных настроек. */
	static bool HasGlobalSettingsBackup();

	/** Сохранить JSON-бэкап персонажа (+ копию с таймстемпом в Saved/IsrionFace/Backups/). */
	static bool SaveCharacterBackup(USkeletalMesh* Mesh, const FIsrionFaceCharacterBackupData& Data, FString* OutMessage = nullptr);

	/** Загрузить JSON-бэкап персонажа из Saved/IsrionFace/<MeshName>_<CRC32>.face.json. */
	static bool LoadCharacterBackup(USkeletalMesh* Mesh, FIsrionFaceCharacterBackupData& OutData, FString* OutMessage = nullptr);

	/** Сохранить JSON-бэкап глобальных настроек Project Settings (+ копию с таймстемпом в Backups/). */
	static bool SaveGlobalSettingsBackup(FString* OutMessage = nullptr);

	/** Восстановить глобальные настройки Project Settings из Saved/IsrionFace/GlobalSettings.isrionface.json. */
	static bool RestoreGlobalSettingsBackup(FString* OutMessage = nullptr);

	/** Сохранить исходные слоты материалов SKM перед первым применением материалов IsrionFace. */
	static bool BackupOriginalMeshMaterials(USkeletalMesh* Mesh, bool bOnlyIfMissing = true, FString* OutMessage = nullptr);

	/** Есть ли сохранённая резервная копия исходных материалов этого SkeletalMesh. */
	static bool HasOriginalMeshMaterialsBackup(USkeletalMesh* Mesh);

	/** Вернуть исходные слоты материалов SkeletalMesh из резервной копии. */
	static bool RestoreOriginalMeshMaterials(USkeletalMesh* Mesh, bool bSaveAsset = true, FString* OutMessage = nullptr);

	/** Сформировать готовый промпт для UE 5.9 AI Assistant / агента для подготовки выбранного персонажа скиллом isrion-face-rig. */
	static FString BuildAiPromptForMesh(USkeletalMesh* Mesh);
};
