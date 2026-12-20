// Copyright (c) 2026 Isrion Team. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "IsrionFaceDataTypes.h"
#include "IsrionFaceProfileAsset.generated.h"

class UMaterialInterface;
class USkeletalMesh;

/**
 * Профиль лица конкретного персонажа (DA_<Имя>_FaceProfile).
 * Хранит:
 *  - Пресет глаз по умолчанию и индивидуальные множители скорости/частоты моргания.
 *  - Индивидуальные настройки губ, скорости артикуляции и доступных мимик.
 *  - Параметры и инстансы материалов лица (ресницы, зубы, полость рта, язык).
 *  - Настройки дистанционного LOD.
 */
UCLASS(BlueprintType)
class ISRIONFACE_API UIsrionFaceProfileAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Имя пресета глаз по умолчанию из Project Settings -> Isrion Face (например Normal, Tired, Nervous). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eyes")
	FName DefaultEyePresetName = TEXT("Normal");

	/** Если >= 0, использует числовую шкалу активности (0..10) вместо DefaultEyePresetName. -1 = использовать пресет по имени. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eyes", meta = (ClampMin = "-1.0", ClampMax = "10.0"))
	float DefaultEyeActivityLevel = -1.0f;

	/** Индивидуальный множитель частоты моргания для этого персонажа (>1 чаще, <1 реже). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eyes", meta = (ClampMin = "0.1", ClampMax = "4.0"))
	float CharacterBlinkFrequencyMultiplier = 1.0f;

	/** Индивидуальный множитель скорости моргания для этого персонажа (>1 быстрее, <1 плавнее). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eyes", meta = (ClampMin = "0.2", ClampMax = "4.0"))
	float CharacterBlinkSpeedMultiplier = 1.0f;

	/** Персональный базовый прищур/прикрытие век (добавляется к пресету). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eyes", meta = (ClampMin = "0.0", ClampMax = "0.6"))
	float CharacterBaseEyelidOffset = 0.0f;

	/** Настройки липсинка и доступных мимик персонажа. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LipSync")
	FIsrionFaceLipSyncSettings LipSyncSettings;

	/** Имена Morph Targets на меше персонажа. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Morphs")
	FIsrionFaceMorphMapping MorphMapping;

	/** Параметры материалов лица (ресницы, зубы, полость рта, внутренняя губа, язык). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Materials")
	FIsrionFaceMaterialSettings MaterialSettings;

	/** Назначенные персональные инстансы материалов (создаются автоматически через панель Isrion Face). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Materials|Assigned")
	TSoftObjectPtr<UMaterialInterface> EyelashesMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Materials|Assigned")
	TSoftObjectPtr<UMaterialInterface> TeethMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Materials|Assigned")
	TSoftObjectPtr<UMaterialInterface> MouthInteriorMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Materials|Assigned")
	TSoftObjectPtr<UMaterialInterface> InnerLipMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Materials|Assigned")
	TSoftObjectPtr<UMaterialInterface> TongueMaterial;

	/** Ссылка на целевой SkeletalMesh (для удобства редактирования в панели Isrion Face). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reference")
	TSoftObjectPtr<USkeletalMesh> TargetSkeletalMesh;

	/** Настройки отключения обновления лица по дистанции от камеры. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Performance")
	FIsrionFaceLODSettings LODSettings;
};
