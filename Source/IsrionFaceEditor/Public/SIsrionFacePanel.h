// Copyright (c) 2026 Isrion Team. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Input/SComboBox.h"
#include "IsrionFaceDataTypes.h"

class USkeletalMesh;
class USkeletalMeshComponent;
class UIsrionFaceProfileAsset;

/**
 * Основная редакторская панель плагина Isrion Face.
 * Позволяет для конкретного персонажа:
 *  - настраивать и применять материалы лица (ресницы, зубы, полость рта, внутренняя губа, язык);
 *  - выбирать пресет глаз по умолчанию из глобальных Project Settings -> Plugins -> Isrion Face или числовую шкалу 0..10;
 *  - задавать индивидуальную частоту/скорость моргания и настройки липсинка;
 *  - сохранять всё в персональный DataAsset-профиль (DA_<Имя>_FaceProfile);
 *  - открывать глобальные настройки плагина (пресеты глаз, шкала 0..10, таблица букв липсинка).
 */
class ISRIONFACEEDITOR_API SIsrionFacePanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SIsrionFacePanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Задать текущий SkeletalMesh / PreviewComponent / Профиль при открытии из тулбара или Content Browser. */
	void SetTargetContext(USkeletalMesh* InMesh, USkeletalMeshComponent* InPreviewComp = nullptr, UIsrionFaceProfileAsset* InProfile = nullptr);

private:
	// Целевой контекст
	TWeakObjectPtr<USkeletalMesh> TargetMesh;
	TWeakObjectPtr<USkeletalMeshComponent> PreviewMeshComp;
	TWeakObjectPtr<UIsrionFaceProfileAsset> ActiveProfile;

	// Локальное рабочее состояние UI (синхронизируется с ActiveProfile)
	FIsrionFaceMaterialSettings MaterialSettings;
	FIsrionFaceLipSyncSettings LipSyncSettings;
	FName SelectedEyePreset = TEXT("Normal");
	float DefaultEyeActivityLevel = -1.0f;
	float CharBlinkFreqMul = 1.0f;
	float CharBlinkSpeedMul = 1.0f;
	float CharBaseCloseOffset = 0.0f;

	// Выпадающий список пресетов из Project Settings
	TArray<TSharedPtr<FName>> EyePresetOptions;
	TSharedPtr<FName> SelectedEyePresetItem;
	TSharedPtr<SComboBox<TSharedPtr<FName>>> EyePresetComboBox;

	// Статусные строки
	FString DiagnosticSummary;
	FString SkillStatusText;
	FString StatusMessage;

	// Вспомогательные методы
	void LoadFromProfile(UIsrionFaceProfileAsset* Profile);
	void RefreshEyePresetOptions();
	void RefreshDiagnostics();
	FString GetTargetMeshPath() const;
	FString GetActiveProfilePath() const;
	FText GetSelectedPresetDescription() const;

	// UI хелперы
	TSharedRef<SWidget> MakeColorRow(const FText& Label, const FText& Tooltip, FLinearColor* ColorPtr);
	TSharedRef<SWidget> MakeScalarRow(const FText& Label, const FText& Tooltip, float* ValPtr, float MinVal, float MaxVal);
	void SetPreviewMorphs(float Blink, float Jaw, float VisO, float VisE, float Smile);

	// Обработчики кнопок
	FReply OnOpenGlobalSettingsClicked();
	FReply OnRefreshPresetsClicked();
	FReply OnApplyMaterialsClicked();
	FReply OnResetMaterialsDefaultsClicked();
	FReply OnRebuildMasterAssetsClicked();
	FReply OnSaveProfileClicked();
	FReply OnUpdateSkillClicked();
	FReply OnOpenSkillFolderClicked();
	FReply OnSaveCharacterBackupClicked();
	FReply OnLoadCharacterBackupClicked();
	FReply OnSaveGlobalBackupClicked();
	FReply OnRestoreGlobalBackupClicked();
	FReply OnOpenBackupFolderClicked();
};
