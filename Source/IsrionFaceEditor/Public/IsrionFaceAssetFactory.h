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
 * Диагностика готовности SkeletalMesh к работе с Isrion Face.
 */
struct ISRIONFACEEDITOR_API FIsrionFaceMeshDiagnostic
{
	int32 FoundStandardMorphs = 0;
	int32 TotalStandardMorphs = 9;
	int32 FoundFaceMaterialSlots = 0;
	int32 TotalFaceMaterialSlots = 5;
	TArray<FName> MissingMorphs;
	TArray<FString> FoundSlotSummary;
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
};
