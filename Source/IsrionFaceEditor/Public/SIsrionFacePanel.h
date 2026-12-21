// Copyright (c) 2026 Isrion Team. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Input/SComboBox.h"
#include "IsrionFaceDataTypes.h"
#include "IsrionFaceAssetFactory.h"

class USkeletalMesh;
class USkeletalMeshComponent;
class UIsrionFaceProfileAsset;

/**
 * Пошаговый мастер настройки лица персонажа Isrion Face (v1.2):
 *   Шаг 1 — Выбор SkeletalMesh и автоматическая проверка готовности (морфы + слоты)
 *   Шаг 2 — Подготовка лица через UE 5.9 AI Assistant / скилл isrion-face-rig (если меш не готов)
 *   Шаг 3 — Настройка и безопасное применение материалов лица (с защитой от чужой UV и откатом слотов)
 *   Шаг 4 — Поведение глаз, липсинк, превью морфов и сохранение профиля DA_*_FaceProfile
 *   Вкладка ⚙ Сервис — Глобальные настройки, JSON-бэкапы и обслуживание скилла/мастер-материалов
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
	// Индексы вкладок мастера (0..3 = Шаги 1..4, 4 = Сервис)
	int32 ActiveStepIndex = 0;

	// Целевой контекст
	TWeakObjectPtr<USkeletalMesh> TargetMesh;
	TWeakObjectPtr<USkeletalMeshComponent> PreviewMeshComp;
	TWeakObjectPtr<UIsrionFaceProfileAsset> ActiveProfile;

	// Диагностика текущего меша
	FIsrionFaceMeshDiagnostic LastDiag;
	bool bMaterialsAppliedInSession = false;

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

	// Построение экранов мастера
	TSharedRef<SWidget> BuildStepTabButton(int32 StepIdx, const FText& BaseLabel, TFunction<bool()> IsDoneFn);
	TSharedRef<SWidget> BuildStep1SelectMesh();
	TSharedRef<SWidget> BuildStep2PrepareRig();
	TSharedRef<SWidget> BuildStep3Materials();
	TSharedRef<SWidget> BuildStep4EyesAndProfile();
	TSharedRef<SWidget> BuildServiceTab();

	// Вспомогательные методы
	void GoToStep(int32 NewStepIndex);
	void LoadFromProfile(UIsrionFaceProfileAsset* Profile);
	void RefreshEyePresetOptions();
	void RefreshDiagnostics();
	FString GetTargetMeshPath() const;
	FString GetActiveProfilePath() const;
	FText GetSelectedPresetDescription() const;
	FText GetTopGuidanceBannerText() const;
	FSlateColor GetTopGuidanceBannerColor() const;

	// UI хелперы
	TSharedRef<SWidget> MakeColorRow(const FText& Label, const FText& Tooltip, FLinearColor* ColorPtr);
	TSharedRef<SWidget> MakeScalarRow(const FText& Label, const FText& Tooltip, float* ValPtr, float MinVal, float MaxVal);
	void SetPreviewMorphs(float Blink, float Jaw, float VisO, float VisE, float Smile);

	// Обработчики кнопок
	FReply OnOpenGlobalSettingsClicked();
	FReply OnCopyAiPromptClicked();
	FReply OnRecheckMeshClicked();
	FReply OnRefreshPresetsClicked();
	FReply OnApplyMaterialsClicked();
	FReply OnResetMaterialsDefaultsClicked();
	FReply OnRestoreOriginalMaterialsClicked();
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
