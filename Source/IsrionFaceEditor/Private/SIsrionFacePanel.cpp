// Copyright (c) 2026 Isrion Team. All Rights Reserved.

#include "SIsrionFacePanel.h"
#include "IsrionFaceEditorModule.h"
#include "IsrionFaceProfileAsset.h"
#include "IsrionFaceSettings.h"

#include "Engine/SkeletalMesh.h"
#include "Components/SkeletalMeshComponent.h"
#include "ISettingsModule.h"
#include "PropertyCustomizationHelpers.h"
#include "Widgets/Colors/SColorBlock.h"
#include "Widgets/Colors/SColorPicker.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Misc/MessageDialog.h"
#include "Styling/AppStyle.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformProcess.h"
#include "HAL/FileManager.h"

#define LOCTEXT_NAMESPACE "SIsrionFacePanel"

namespace
{
	void ShowFaceToast(const FString& Message, bool bSuccess = true)
	{
		FNotificationInfo Info(FText::FromString(Message));
		Info.ExpireDuration = 4.5f;
		Info.bUseLargeFont = false;
		if (TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
		{
			Item->SetCompletionState(bSuccess ? SNotificationItem::CS_Success : SNotificationItem::CS_Fail);
		}
	}
}

void SIsrionFacePanel::Construct(const FArguments& InArgs)
{
	RefreshEyePresetOptions();
	SkillStatusText = UIsrionFaceAssetFactory::GetSkillStatusSummary();
	DiagnosticSummary = TEXT("Персонаж не выбран.");
	StatusMessage = TEXT("Следуйте шагам 1 → 2 → 3 → 4 сверху. На каждом шаге показаны только нужные сейчас действия.");

	ChildSlot
	[
		SNew(SVerticalBox)

		// =====================================================================
		// ВЕРХНЯЯ ШАПКА: Заголовок + Пошаговая навигация + Умная подсказка
		// =====================================================================
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(10.0f, 10.0f, 10.0f, 4.0f)
		[
			SNew(SVerticalBox)

			// Заголовок + Project Settings
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 0.0f, 0.0f, 6.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("FacePanelTitle", "Isrion Face — Мастер настройки лица"))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SButton)
					.Text(LOCTEXT("BtnOpenSettingsTop", "Глобальные настройки"))
					.ToolTipText(LOCTEXT("TipOpenSettingsTop", "Открыть Project Settings -> Plugins -> Isrion Face (пресеты глаз, шкала 0..10, список букв липсинка)"))
					.OnClicked(this, &SIsrionFacePanel::OnOpenGlobalSettingsClicked)
				]
			]

			// Полоса шагов: 1. Персонаж -> 2. AI-риг -> 3. Материалы -> 4. Профиль | Сервис
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 2.0f, 0.0f, 6.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 2.0f, 0.0f)
				[
					BuildStepTabButton(0, LOCTEXT("TabStep1", "1. Выбор"), [this]() { return TargetMesh.IsValid(); })
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2.0f, 0.0f)
				[
					BuildStepTabButton(1, LOCTEXT("TabStep2", "2. AI-риг"), [this]() { return TargetMesh.IsValid() && LastDiag.IsReadyForMaterials(); })
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2.0f, 0.0f)
				[
					BuildStepTabButton(2, LOCTEXT("TabStep3", "3. Материалы"), [this]()
					{
						return bMaterialsAppliedInSession || (ActiveProfile.IsValid() && !ActiveProfile->EyelashesMaterial.IsNull());
					})
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2.0f, 0.0f)
				[
					BuildStepTabButton(3, LOCTEXT("TabStep4", "4. Профиль"), [this]() { return ActiveProfile.IsValid(); })
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4.0f, 0.0f, 0.0f, 0.0f)
				[
					BuildStepTabButton(4, LOCTEXT("TabService", "Сервис"), []() { return false; })
				]
			]

			// Умная строка-подсказка текущего состояния персонажа
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
				.Padding(FMargin(8.0f, 5.0f))
				[
					SNew(STextBlock)
					.AutoWrapText(true)
					.Text(this, &SIsrionFacePanel::GetTopGuidanceBannerText)
					.ColorAndOpacity(this, &SIsrionFacePanel::GetTopGuidanceBannerColor)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
				]
			]
		]

		// =====================================================================
		// СОДЕРЖИМОЕ АКТИВНОГО ШАГА
		// =====================================================================
		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			.Padding(10.0f, 4.0f, 10.0f, 8.0f)
			[
				SNew(SWidgetSwitcher)
				.WidgetIndex_Lambda([this]() { return ActiveStepIndex; })
				+ SWidgetSwitcher::Slot()[ BuildStep1SelectMesh() ]
				+ SWidgetSwitcher::Slot()[ BuildStep2PrepareRig() ]
				+ SWidgetSwitcher::Slot()[ BuildStep3Materials() ]
				+ SWidgetSwitcher::Slot()[ BuildStep4EyesAndProfile() ]
				+ SWidgetSwitcher::Slot()[ BuildServiceTab() ]
			]
		]

		// =====================================================================
		// НИЖНЯЯ СТРОКА СТАТУСА
		// =====================================================================
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(10.0f, 4.0f, 10.0f, 8.0f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
			.Padding(FMargin(8.0f, 5.0f))
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.Text_Lambda([this]() { return FText::FromString(StatusMessage); })
				.ColorAndOpacity(FSlateColor(FLinearColor(0.78f, 0.86f, 0.78f)))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8.5f))
			]
		]
	];
}

TSharedRef<SWidget> SIsrionFacePanel::BuildStepTabButton(int32 StepIdx, const FText& BaseLabel, TFunction<bool()> IsDoneFn)
{
	return SNew(SButton)
		.HAlign(HAlign_Center)
		.ContentPadding(FMargin(6.0f, 5.0f))
		.ButtonColorAndOpacity_Lambda([this, StepIdx, IsDoneFn]() -> FSlateColor
		{
			if (ActiveStepIndex == StepIdx)
			{
				return FSlateColor(FLinearColor(0.18f, 0.45f, 0.85f, 1.0f));
			}
			if (IsDoneFn && IsDoneFn())
			{
				return FSlateColor(FLinearColor(0.16f, 0.42f, 0.24f, 0.90f));
			}
			return FSlateColor(FLinearColor(0.24f, 0.24f, 0.26f, 0.85f));
		})
		.OnClicked_Lambda([this, StepIdx]()
		{
			GoToStep(StepIdx);
			return FReply::Handled();
		})
		[
			SNew(STextBlock)
			.Font_Lambda([this, StepIdx]()
			{
				return FCoreStyle::GetDefaultFontStyle(ActiveStepIndex == StepIdx ? "Bold" : "Regular", 8.5f);
			})
			.Text_Lambda([BaseLabel, IsDoneFn]()
			{
				if (IsDoneFn && IsDoneFn())
				{
					return FText::FromString(TEXT("✓ ") + BaseLabel.ToString());
				}
				return BaseLabel;
			})
		];
}

// ============================================================================
// ШАГ 1: ВЫБОР ПЕРСОНАЖА И ПРОВЕРКА ГОТОВНОСТИ
// ============================================================================
TSharedRef<SWidget> SIsrionFacePanel::BuildStep1SelectMesh()
{
	return SNew(SVerticalBox)

		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
			.Padding(10.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 4.0f)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("S1Title", "Шаг 1 из 4 — Выберите персонажа"))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 10.0f)
				[
					SNew(STextBlock)
					.AutoWrapText(true)
					.Text(LOCTEXT("S1Desc", "Укажите SkeletalMesh персонажа. Плагин автоматически проверит, подготовлена ли геометрия лица (9 морфов + слоты M_IsrionFace_*) и подскажет, какой шаг делать дальше."))
					.ColorAndOpacity(FSlateColor(FLinearColor(0.75f, 0.78f, 0.82f)))
				]

				// Выбор SkeletalMesh
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.36f).VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("LblSkm", "Персонаж (SkeletalMesh):"))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
					]
					+ SHorizontalBox::Slot().FillWidth(0.64f)
					[
						SNew(SObjectPropertyEntryBox)
						.AllowedClass(USkeletalMesh::StaticClass())
						.ObjectPath(this, &SIsrionFacePanel::GetTargetMeshPath)
						.OnObjectChanged_Lambda([this](const FAssetData& AD)
						{
							USkeletalMesh* NewMesh = Cast<USkeletalMesh>(AD.GetAsset());
							SetTargetContext(NewMesh, PreviewMeshComp.Get(), nullptr);
						})
					]
				]

				// Выбор/отображение существующего профиля (опционально)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.36f).VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("LblProfile", "Профиль (если уже есть):"))
						.ToolTipText(LOCTEXT("TipProfile", "Находится автоматически рядом с мешем. Если профиля ещё нет — он создастся на Шаге 4."))
					]
					+ SHorizontalBox::Slot().FillWidth(0.64f)
					[
						SNew(SObjectPropertyEntryBox)
						.AllowedClass(UIsrionFaceProfileAsset::StaticClass())
						.ObjectPath(this, &SIsrionFacePanel::GetActiveProfilePath)
						.OnObjectChanged_Lambda([this](const FAssetData& AD)
						{
							UIsrionFaceProfileAsset* NewProf = Cast<UIsrionFaceProfileAsset>(AD.GetAsset());
							ActiveProfile = NewProf;
							if (NewProf)
							{
								LoadFromProfile(NewProf);
							}
							RefreshDiagnostics();
						})
					]
				]
			]
		]

		// Карточка автоматической диагностики
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 6.0f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
			.Padding(10.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 4.0f)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("S1DiagHeader", "Результат проверки меша:"))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9.5f))
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.AutoWrapText(true)
					.Text_Lambda([this]() { return FText::FromString(DiagnosticSummary); })
					.ColorAndOpacity(FSlateColor(FLinearColor(0.82f, 0.88f, 0.96f)))
				]
			]
		]

		// Главная кнопка перехода к нужному следующему шагу
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 10.0f, 0.0f, 0.0f)
		[
			SNew(SButton)
			.HAlign(HAlign_Center)
			.ContentPadding(FMargin(14.0f, 8.0f))
			.IsEnabled_Lambda([this]() { return TargetMesh.IsValid(); })
			.ButtonColorAndOpacity_Lambda([this]() -> FSlateColor
			{
				if (!TargetMesh.IsValid()) { return FSlateColor(FLinearColor(0.3f, 0.3f, 0.3f)); }
				return LastDiag.IsReadyForMaterials()
					? FSlateColor(FLinearColor(0.16f, 0.55f, 0.28f))
					: FSlateColor(FLinearColor(0.20f, 0.48f, 0.85f));
			})
			.OnClicked_Lambda([this]()
			{
				// Умный переход: если меш уже подготовлен скиллом — сразу на Шаг 3 (Материалы), иначе на Шаг 2 (AI-риг)
				GoToStep(LastDiag.IsReadyForMaterials() ? 2 : 1);
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
				.Text_Lambda([this]()
				{
					if (!TargetMesh.IsValid())
					{
						return LOCTEXT("S1NextDisabled", "Сначала выберите SkeletalMesh выше");
					}
					if (LastDiag.IsReadyForMaterials())
					{
						return LOCTEXT("S1NextReady", "Меш уже готов (9/9) → Перейти к Шагу 3: Материалы");
					}
					return LOCTEXT("S1NextNeedRig", "Далее → Шаг 2: Подготовить лицо через AI-скилл");
				})
			]
		];
}

// ============================================================================
// ШАГ 2: ПОДГОТОВКА ГЕОМЕТРИИ И 9 МОРФОВ ЧЕРЕЗ AI ASSISTANT / СКИЛЛ
// ============================================================================
TSharedRef<SWidget> SIsrionFacePanel::BuildStep2PrepareRig()
{
	return SNew(SVerticalBox)

		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
			.Padding(10.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 4.0f)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("S2Title", "Шаг 2 из 4 — Подготовка лица и 9 морфов (скилл isrion-face-rig)"))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f)
				[
					SNew(STextBlock)
					.AutoWrapText(true)
					.Text(LOCTEXT("S2Instructions",
						"Почему нужен этот шаг: у обычной Tripo-модели нет 9 морфов (моргание/липсинк), полости рта с зубами и UV-развёртки ресниц под материалы плагина.\n\n"
						"Что сделать (3 простых действия):\n"
						"  1) Нажмите «Скопировать готовый промпт» ниже.\n"
						"  2) Вставьте промпт в UE 5.9 AI Assistant (или Antigravity) — скилл IsrionFaceRigSkill автоматически сохранит бэкап, прогонит Blender и реимпортирует меш.\n"
						"  3) Когда агент закончит — нажмите «Проверить меш заново» и переходите к Шагу 3."))
					.ColorAndOpacity(FSlateColor(FLinearColor(0.84f, 0.87f, 0.90f)))
				]

				// Предпросмотр готового промпта
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
					.Padding(8.0f)
					[
						SNew(STextBlock)
						.AutoWrapText(true)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8.5f))
						.ColorAndOpacity(FSlateColor(FLinearColor(0.75f, 0.90f, 0.80f)))
						.Text_Lambda([this]() { return FText::FromString(UIsrionFaceAssetFactory::BuildAiPromptForMesh(TargetMesh.Get())); })
					]
				]

				// Главные кнопки Шага 2
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 2.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.58f).Padding(0.0f, 0.0f, 4.0f, 0.0f)
					[
						SNew(SButton)
						.HAlign(HAlign_Center)
						.ContentPadding(FMargin(8.0f, 6.0f))
						.ButtonColorAndOpacity(FSlateColor(FLinearColor(0.20f, 0.48f, 0.85f)))
						.Text(LOCTEXT("BtnCopyPrompt", "1. Скопировать промпт для AI Assistant"))
						.ToolTipText(LOCTEXT("TipCopyPrompt", "Копирует в буфер обмена точную команду для запуска скилла IsrionFaceRigSkill на выбранном меше"))
						.OnClicked(this, &SIsrionFacePanel::OnCopyAiPromptClicked)
					]
					+ SHorizontalBox::Slot().FillWidth(0.42f).Padding(4.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SButton)
						.HAlign(HAlign_Center)
						.ContentPadding(FMargin(8.0f, 6.0f))
						.Text(LOCTEXT("BtnRecheckMesh", "2. Проверить меш заново"))
						.ToolTipText(LOCTEXT("TipRecheckMesh", "Перечитывает морфы и слоты меша после работы AI-скилла"))
						.OnClicked(this, &SIsrionFacePanel::OnRecheckMeshClicked)
					]
				]
			]
		]

		// Компактный статус встроенного скилла UE 5.9
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 6.0f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
			.Padding(8.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 4.0f)
				[
					SNew(STextBlock)
					.AutoWrapText(true)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8.5f))
					.Text_Lambda([this]() { return FText::FromString(TEXT("Скилл UE 5.9: ") + SkillStatusText); })
					.ColorAndOpacity(FSlateColor(FLinearColor(0.75f, 0.84f, 0.92f)))
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.6f).Padding(0.0f, 0.0f, 4.0f, 0.0f)
					[
						SNew(SButton)
						.HAlign(HAlign_Center)
						.Text(LOCTEXT("BtnUpdateSkillS2", "Обновить скилл из GitHub"))
						.OnClicked(this, &SIsrionFacePanel::OnUpdateSkillClicked)
					]
					+ SHorizontalBox::Slot().FillWidth(0.4f).Padding(4.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SButton)
						.HAlign(HAlign_Center)
						.Text(LOCTEXT("BtnOpenSkillS2", "Открыть папку скилла"))
						.OnClicked(this, &SIsrionFacePanel::OnOpenSkillFolderClicked)
					]
				]
			]
		]

		// Навигация Назад / Далее
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 0.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.38f).Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SButton)
				.HAlign(HAlign_Center)
				.ContentPadding(FMargin(8.0f, 6.0f))
				.Text(LOCTEXT("S2Back", "← Шаг 1: Выбор"))
				.OnClicked_Lambda([this]() { GoToStep(0); return FReply::Handled(); })
			]
			+ SHorizontalBox::Slot().FillWidth(0.62f).Padding(4.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SButton)
				.HAlign(HAlign_Center)
				.ContentPadding(FMargin(8.0f, 6.0f))
				.ButtonColorAndOpacity_Lambda([this]() -> FSlateColor
				{
					return LastDiag.IsReadyForMaterials()
						? FSlateColor(FLinearColor(0.16f, 0.55f, 0.28f))
						: FSlateColor(FLinearColor(0.32f, 0.32f, 0.35f));
				})
				.OnClicked_Lambda([this]() { GoToStep(2); return FReply::Handled(); })
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
					.Text_Lambda([this]()
					{
						return LastDiag.IsReadyForMaterials()
							? LOCTEXT("S2NextReady", "Готово (9/9) → Шаг 3: Материалы")
							: LOCTEXT("S2NextSkip", "Перейти к Шагу 3: Материалы →");
					})
				]
			]
		];
}

// ============================================================================
// ШАГ 3: НАСТРОЙКА И БЕЗОПАСНОЕ ПРИМЕНЕНИЕ МАТЕРИАЛОВ ЛИЦА
// ============================================================================
TSharedRef<SWidget> SIsrionFacePanel::BuildStep3Materials()
{
	return SNew(SVerticalBox)

		// Предупреждение о несовпадении UV, если меш ещё не обработан скиллом!
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f)
		[
			SNew(SBorder)
			.Visibility_Lambda([this]()
			{
				return (TargetMesh.IsValid() && !LastDiag.IsReadyForMaterials()) ? EVisibility::Visible : EVisibility::Collapsed;
			})
			.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
			.BorderBackgroundColor(FLinearColor(0.55f, 0.14f, 0.10f, 1.0f))
			.Padding(10.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 6.0f)
				[
					SNew(STextBlock)
					.AutoWrapText(true)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
					.ColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.80f, 0.72f)))
					.Text(LOCTEXT("S3UvWarn",
						"⚠ ВНИМАНИЕ: Этот меш ещё НЕ подготовлен скиллом isrion-face-rig (нет морфов и/или слотов M_IsrionFace_*).\n"
						"Применение материала ресниц плагина к чужой UV-развёртке может скрыть или развернуть ресницы! Сначала выполните Шаг 2."))
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SButton)
					.HAlign(HAlign_Center)
					.Text(LOCTEXT("S3GoStep2Btn", "Перейти к Шагу 2 (подготовить меш через AI)"))
					.OnClicked_Lambda([this]() { GoToStep(1); return FReply::Handled(); })
				]
			]
		]

		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
			.Padding(10.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 4.0f)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("S3Title", "Шаг 3 из 4 — Материалы лица (ресницы, зубы, полость рта)"))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f)
				[
					SNew(STextBlock)
					.AutoWrapText(true)
					.Text(LOCTEXT("S3Desc", "Подстройте цвета и нажмите «Применить материалы». Плагин автоматически сохранит резервную копию исходных слотов меша, создаст персональные MI_* в FaceMaterials/ и назначит их на меш."))
					.ColorAndOpacity(FSlateColor(FLinearColor(0.75f, 0.78f, 0.82f)))
				]

				+ SVerticalBox::Slot().AutoHeight()[ MakeColorRow(LOCTEXT("LblLashTint", "Ресницы — оттенок:"), LOCTEXT("TipLashTint", "Оттенок ресниц поверх базовой текстуры волосков."), &MaterialSettings.LashTint) ]
				+ SVerticalBox::Slot().AutoHeight()[ MakeScalarRow(LOCTEXT("LblLashClip", "Ресницы — густота (AlphaClip):"), LOCTEXT("TipLashClip", "Меньше = гуще ресницы, больше = тоньше волоски (по умолчанию 0.22)."), &MaterialSettings.LashAlphaClip, 0.05f, 0.85f) ]
				+ SVerticalBox::Slot().AutoHeight()[ MakeScalarRow(LOCTEXT("LblLashRough", "Ресницы — шероховатость:"), LOCTEXT("TipLashRough", "Roughness ресниц (0.1..1.0)."), &MaterialSettings.LashRoughness, 0.10f, 1.00f) ]

				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 5.0f)[ SNew(SSeparator) ]

				+ SVerticalBox::Slot().AutoHeight()[ MakeColorRow(LOCTEXT("LblTeethTint", "Зубы — оттенок эмали:"), LOCTEXT("TipTeethTint", "Оттенок зубов и дёсен."), &MaterialSettings.TeethTint) ]
				+ SVerticalBox::Slot().AutoHeight()[ MakeScalarRow(LOCTEXT("LblTeethFill", "Зубы — подсветка в тени рта:"), LOCTEXT("TipTeethFill", "Небольшой Emissive-fill, чтобы зубы не выглядели серыми в глубине рта (0.0..0.30)."), &MaterialSettings.TeethAmbientFill, 0.00f, 0.30f) ]
				+ SVerticalBox::Slot().AutoHeight()[ MakeScalarRow(LOCTEXT("LblTeethRough", "Зубы — шероховатость эмали:"), LOCTEXT("TipTeethRough", "Roughness зубов (0.18..0.28)."), &MaterialSettings.TeethRoughness, 0.05f, 0.80f) ]

				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 5.0f)[ SNew(SSeparator) ]

				+ SVerticalBox::Slot().AutoHeight()[ MakeColorRow(LOCTEXT("LblMouthCol", "Полость рта (MouthBag):"), LOCTEXT("TipMouthCol", "Тёмный цвет глубины полости рта."), &MaterialSettings.MouthInteriorColor) ]
				+ SVerticalBox::Slot().AutoHeight()[ MakeColorRow(LOCTEXT("LblInnerLip", "Внутренняя кромка губ:"), LOCTEXT("TipInnerLip", "Цвет внутренней поверхности губ."), &MaterialSettings.InnerLipColor) ]
				+ SVerticalBox::Slot().AutoHeight()[ MakeColorRow(LOCTEXT("LblTongue", "Язык:"), LOCTEXT("TipTongue", "Цвет языка."), &MaterialSettings.TongueColor) ]

				// Главная кнопка применения
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 10.0f, 0.0f, 4.0f)
				[
					SNew(SButton)
					.HAlign(HAlign_Center)
					.ContentPadding(FMargin(10.0f, 7.0f))
					.IsEnabled_Lambda([this]() { return TargetMesh.IsValid(); })
					.ButtonColorAndOpacity_Lambda([this]() -> FSlateColor
					{
						return LastDiag.IsReadyForMaterials()
							? FSlateColor(FLinearColor(0.20f, 0.48f, 0.85f))
							: FSlateColor(FLinearColor(0.55f, 0.34f, 0.14f));
					})
					.OnClicked(this, &SIsrionFacePanel::OnApplyMaterialsClicked)
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9.5f))
						.Text(LOCTEXT("BtnApplyMatsS3", "Создать/обновить MI_* и применить к мешу"))
					]
				]

				// Кнопки сброса и отката исходных слотов
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.45f).Padding(0.0f, 0.0f, 3.0f, 0.0f)
					[
						SNew(SButton)
						.HAlign(HAlign_Center)
						.Text(LOCTEXT("BtnResetMatsS3", "Сбросить цвета"))
						.OnClicked(this, &SIsrionFacePanel::OnResetMaterialsDefaultsClicked)
					]
					+ SHorizontalBox::Slot().FillWidth(0.55f).Padding(3.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SButton)
						.HAlign(HAlign_Center)
						.IsEnabled_Lambda([this]() { return UIsrionFaceAssetFactory::HasOriginalMeshMaterialsBackup(TargetMesh.Get()); })
						.Text(LOCTEXT("BtnRestoreOrigMatsS3", "Откатить к исходным слотам меша"))
						.ToolTipText(LOCTEXT("TipRestoreOrigMatsS3", "Возвращает все исходные материалы, которые стояли на этом SkeletalMesh до первого применения IsrionFace"))
						.OnClicked(this, &SIsrionFacePanel::OnRestoreOriginalMaterialsClicked)
					]
				]
			]
		]

		// Навигация Назад / Далее
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 0.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.38f).Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SButton)
				.HAlign(HAlign_Center)
				.ContentPadding(FMargin(8.0f, 6.0f))
				.Text(LOCTEXT("S3Back", "← Шаг 2: AI-риг"))
				.OnClicked_Lambda([this]() { GoToStep(1); return FReply::Handled(); })
			]
			+ SHorizontalBox::Slot().FillWidth(0.62f).Padding(4.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SButton)
				.HAlign(HAlign_Center)
				.ContentPadding(FMargin(8.0f, 6.0f))
				.ButtonColorAndOpacity(FSlateColor(FLinearColor(0.16f, 0.55f, 0.28f)))
				.OnClicked_Lambda([this]() { GoToStep(3); return FReply::Handled(); })
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
					.Text(LOCTEXT("S3Next", "Далее → Шаг 4: Глаза, Липсинк и Профиль"))
				]
			]
		];
}

// ============================================================================
// ШАГ 4: ГЛАЗА, ЛИПСИНК, ПРЕВЬЮ И СОХРАНЕНИЕ ПРОФИЛЯ ПЕРСОНАЖА
// ============================================================================
TSharedRef<SWidget> SIsrionFacePanel::BuildStep4EyesAndProfile()
{
	return SNew(SVerticalBox)

		// Глаза
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
			.Padding(10.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 4.0f)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("S4Title", "Шаг 4 из 4 — Глаза, Липсинк и сохранение профиля"))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f)
				[
					SNew(STextBlock)
					.AutoWrapText(true)
					.Text(LOCTEXT("S4Desc", "Выберите базовое поведение глаз и параметры губ персонажа, при желании проверьте морфы в превью и нажмите «Сохранить профиль»."))
					.ColorAndOpacity(FSlateColor(FLinearColor(0.75f, 0.78f, 0.82f)))
				]

				// Пресет глаз
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 3.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.36f).VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("LblEyePreset", "Пресет глаз по умолчанию:"))
						.ToolTipText(LOCTEXT("TipEyePreset", "Список берётся из Project Settings -> Plugins -> Isrion Face -> EyeStatePresets."))
					]
					+ SHorizontalBox::Slot().FillWidth(0.46f)
					[
						SAssignNew(EyePresetComboBox, SComboBox<TSharedPtr<FName>>)
						.OptionsSource(&EyePresetOptions)
						.InitiallySelectedItem(SelectedEyePresetItem)
						.OnSelectionChanged_Lambda([this](TSharedPtr<FName> NewVal, ESelectInfo::Type)
						{
							if (NewVal.IsValid())
							{
								SelectedEyePresetItem = NewVal;
								SelectedEyePreset = *NewVal;
							}
						})
						.OnGenerateWidget_Lambda([](TSharedPtr<FName> Item)
						{
							return SNew(STextBlock).Text(Item.IsValid() ? FText::FromName(*Item) : FText::GetEmpty());
						})
						[
							SNew(STextBlock)
							.Text_Lambda([this]() { return FText::FromName(SelectedEyePreset); })
						]
					]
					+ SHorizontalBox::Slot().FillWidth(0.18f).Padding(4.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SButton)
						.HAlign(HAlign_Center)
						.Text(LOCTEXT("BtnRefreshPresets", "Обновить"))
						.ToolTipText(LOCTEXT("TipRefreshPresets", "Перечитать пресеты из Project Settings"))
						.OnClicked(this, &SIsrionFacePanel::OnRefreshPresetsClicked)
					]
				]

				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 4.0f)
				[
					SNew(STextBlock)
					.AutoWrapText(true)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8.5f))
					.Text(this, &SIsrionFacePanel::GetSelectedPresetDescription)
					.ColorAndOpacity(FSlateColor(FLinearColor(0.68f, 0.75f, 0.80f)))
				]

				+ SVerticalBox::Slot().AutoHeight()[ MakeScalarRow(LOCTEXT("LblActLvl", "Шкала активности 0..10 (-1 = пресет):"), LOCTEXT("TipActLvl", "-1 = использовать пресет по имени; 0 = глаза закрыты; 1 = редко; 5 = норма; 8..10 = очень часто/быстро."), &DefaultEyeActivityLevel, -1.0f, 10.0f) ]
				+ SVerticalBox::Slot().AutoHeight()[ MakeScalarRow(LOCTEXT("LblFreqMul", "Множитель частоты моргания:"), LOCTEXT("TipFreqMul", "Индивидуальная частота (>1 чаще, <1 реже)."), &CharBlinkFreqMul, 0.10f, 4.00f) ]
				+ SVerticalBox::Slot().AutoHeight()[ MakeScalarRow(LOCTEXT("LblSpdMul", "Множитель скорости моргания:"), LOCTEXT("TipSpdMul", "Скорость смыкания/открытия век (>1 быстрее)."), &CharBlinkSpeedMul, 0.20f, 4.00f) ]
				+ SVerticalBox::Slot().AutoHeight()[ MakeScalarRow(LOCTEXT("LblBaseClose", "Базовый прищур век (0..0.6):"), LOCTEXT("TipBaseClose", "Персональная добавка прикрытия век в покое."), &CharBaseCloseOffset, 0.00f, 0.60f) ]

				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 6.0f)[ SNew(SSeparator) ]

				// Липсинк
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.5f)
					[
						SNew(SCheckBox)
						.IsChecked_Lambda([this]() { return LipSyncSettings.bEnableTextLipSync ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
						.OnCheckStateChanged_Lambda([this](ECheckBoxState S) { LipSyncSettings.bEnableTextLipSync = (S == ECheckBoxState::Checked); })
						[
							SNew(STextBlock).Text(LOCTEXT("ChkTextLS", "Текстовый липсинк (буквы)"))
						]
					]
					+ SHorizontalBox::Slot().FillWidth(0.5f)
					[
						SNew(SCheckBox)
						.IsChecked_Lambda([this]() { return LipSyncSettings.bEnableAudioLipSync ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
						.OnCheckStateChanged_Lambda([this](ECheckBoxState S) { LipSyncSettings.bEnableAudioLipSync = (S == ECheckBoxState::Checked); })
						[
							SNew(STextBlock).Text(LOCTEXT("ChkAudioLS", "Аудио-липсинк (Audio)"))
						]
					]
				]

				+ SVerticalBox::Slot().AutoHeight()[ MakeScalarRow(LOCTEXT("LblLSSpeed", "Скорость шевеления губ:"), LOCTEXT("TipLSSpeed", "Множитель скорости артикуляции персонажа (0.25..3.0)."), &LipSyncSettings.SpeedMultiplier, 0.25f, 3.00f) ]
				+ SVerticalBox::Slot().AutoHeight()[ MakeScalarRow(LOCTEXT("LblLSAmp", "Амплитуда открытия губ:"), LOCTEXT("TipLSAmp", "Сила открытия рта и визем (0.0..1.5)."), &LipSyncSettings.Amplitude, 0.00f, 1.50f) ]
				+ SVerticalBox::Slot().AutoHeight()[ MakeScalarRow(LOCTEXT("LblLSSmooth", "Плавность переходов:"), LOCTEXT("TipLSSmooth", "Скорость сглаживания между фонемами."), &LipSyncSettings.SmoothingSpeed, 2.00f, 40.00f) ]
			]
		]

		// Быстрая проверка морфов в превью (только если открыто из SkeletalMesh Editor)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 5.0f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
			.Padding(8.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 5.0f)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("SecPreviewS4", "Быстрая проверка морфов (работает, если панель открыта из SkeletalMesh Editor):"))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8.5f))
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SUniformGridPanel)
					.SlotPadding(FMargin(2.0f))
					+ SUniformGridPanel::Slot(0, 0)[ SNew(SButton).HAlign(HAlign_Center).Text(LOCTEXT("PvReset", "Покой")).OnClicked_Lambda([this]() { SetPreviewMorphs(0, 0, 0, 0, 0); return FReply::Handled(); }) ]
					+ SUniformGridPanel::Slot(1, 0)[ SNew(SButton).HAlign(HAlign_Center).Text(LOCTEXT("PvSleep", "Сон (глаза)")).OnClicked_Lambda([this]() { SetPreviewMorphs(1.0f, 0, 0, 0, 0); return FReply::Handled(); }) ]
					+ SUniformGridPanel::Slot(2, 0)[ SNew(SButton).HAlign(HAlign_Center).Text(LOCTEXT("PvTired", "Усталость")).OnClicked_Lambda([this]() { SetPreviewMorphs(0.32f, 0, 0, 0, 0); return FReply::Handled(); }) ]
					+ SUniformGridPanel::Slot(0, 1)[ SNew(SButton).HAlign(HAlign_Center).Text(LOCTEXT("PvA", "Рот: А")).OnClicked_Lambda([this]() { SetPreviewMorphs(0, 0.90f, 0, 0, 0); return FReply::Handled(); }) ]
					+ SUniformGridPanel::Slot(1, 1)[ SNew(SButton).HAlign(HAlign_Center).Text(LOCTEXT("PvO", "Рот: О")).OnClicked_Lambda([this]() { SetPreviewMorphs(0, 0.25f, 0.90f, 0, 0); return FReply::Handled(); }) ]
					+ SUniformGridPanel::Slot(2, 1)[ SNew(SButton).HAlign(HAlign_Center).Text(LOCTEXT("PvSmile", "Улыбка")).OnClicked_Lambda([this]() { SetPreviewMorphs(0, 0.15f, 0, 0.35f, 0.90f); return FReply::Handled(); }) ]
				]
			]
		]

		// Главная кнопка сохранения профиля
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 4.0f)
		[
			SNew(SButton)
			.HAlign(HAlign_Center)
			.ContentPadding(FMargin(12.0f, 8.0f))
			.IsEnabled_Lambda([this]() { return TargetMesh.IsValid() || ActiveProfile.IsValid(); })
			.ButtonColorAndOpacity(FSlateColor(FLinearColor(0.16f, 0.55f, 0.28f)))
			.OnClicked(this, &SIsrionFacePanel::OnSaveProfileClicked)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
				.Text(LOCTEXT("BtnSaveProfileS4", "Сохранить профиль персонажа (DA_*_FaceProfile + авто-бэкап)"))
			]
		]

		// Памятка подключения в Blueprint
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
			.Padding(8.0f)
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8.5f))
				.ColorAndOpacity(FSlateColor(FLinearColor(0.75f, 0.82f, 0.88f)))
				.Text(LOCTEXT("S4BpHint",
					"Как подключить на персонажа в игре:\n"
					"  1. В Blueprint персонажа (например AI_Character) нажмите + Add -> Isrion Face Component.\n"
					"  2. В поле Face Profile выберите сохранённый DA_*_FaceProfile.\n"
					"  3. В EventGraph / StateTree вызывайте ноды: SetEyeStatePreset (Sleep, Tired, Nervous...), SetEyeActivityLevel (0..10), SpeakText или BindAudioComponent."))
			]
		]

		// Навигация Назад / Сервис
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 0.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SButton)
				.HAlign(HAlign_Center)
				.ContentPadding(FMargin(8.0f, 6.0f))
				.Text(LOCTEXT("S4Back", "← Шаг 3: Материалы"))
				.OnClicked_Lambda([this]() { GoToStep(2); return FReply::Handled(); })
			]
			+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(4.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SButton)
				.HAlign(HAlign_Center)
				.ContentPadding(FMargin(8.0f, 6.0f))
				.Text(LOCTEXT("S4ToService", "Сервис: Бэкапы и Глобальные настройки"))
				.OnClicked_Lambda([this]() { GoToStep(4); return FReply::Handled(); })
			]
		];
}

// ============================================================================
// ВКЛАДКА «СЕРВИС»: ГЛОБАЛЬНЫЕ НАСТРОЙКИ, JSON-БЭКАПЫ, СКИЛЛ, МАСТЕР-МАТЕРИАЛЫ
// ============================================================================
TSharedRef<SWidget> SIsrionFacePanel::BuildServiceTab()
{
	return SNew(SVerticalBox)

		// 1. Бэкап и восстановление (JSON)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
			.Padding(10.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 6.0f)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("SrvBackup", "Бэкап и восстановление (Saved/IsrionFace/*.json)"))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
				]

				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0.0f, 0.0f, 3.0f, 0.0f)
					[
						SNew(SButton)
						.HAlign(HAlign_Center)
						.Text(LOCTEXT("BtnSaveCharBackup", "Бэкап персонажа (JSON)"))
						.OnClicked(this, &SIsrionFacePanel::OnSaveCharacterBackupClicked)
					]
					+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(3.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SButton)
						.HAlign(HAlign_Center)
						.IsEnabled_Lambda([this]() { return UIsrionFaceAssetFactory::HasCharacterBackup(TargetMesh.Get()); })
						.Text(LOCTEXT("BtnLoadCharBackup", "Загрузить бэкап персонажа"))
						.OnClicked(this, &SIsrionFacePanel::OnLoadCharacterBackupClicked)
					]
				]

				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 2.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0.0f, 0.0f, 3.0f, 0.0f)
					[
						SNew(SButton)
						.HAlign(HAlign_Center)
						.Text(LOCTEXT("BtnSaveGlobalBackup", "Бэкап глобальных настроек"))
						.OnClicked(this, &SIsrionFacePanel::OnSaveGlobalBackupClicked)
					]
					+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(3.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SButton)
						.HAlign(HAlign_Center)
						.IsEnabled_Lambda([]() { return UIsrionFaceAssetFactory::HasGlobalSettingsBackup(); })
						.Text(LOCTEXT("BtnRestoreGlobalBackup", "Восстановить глобальные"))
						.OnClicked(this, &SIsrionFacePanel::OnRestoreGlobalBackupClicked)
					]
				]

				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 0.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0.0f, 0.0f, 3.0f, 0.0f)
					[
						SNew(SButton)
						.HAlign(HAlign_Center)
						.IsEnabled_Lambda([this]() { return UIsrionFaceAssetFactory::HasOriginalMeshMaterialsBackup(TargetMesh.Get()); })
						.Text(LOCTEXT("BtnRestoreOrigMatsSrv", "Откатить слоты меша"))
						.OnClicked(this, &SIsrionFacePanel::OnRestoreOriginalMaterialsClicked)
					]
					+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(3.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SButton)
						.HAlign(HAlign_Center)
						.Text(LOCTEXT("BtnOpenBackupsDir", "Открыть Saved/IsrionFace"))
						.OnClicked(this, &SIsrionFacePanel::OnOpenBackupFolderClicked)
					]
				]
			]
		]

		// 2. Скилл UE 5.9 AI Assistant & MCP
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 6.0f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
			.Padding(10.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 4.0f)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("SrvSkill", "Агентский скилл UE 5.9 (AI Assistant & MCP)"))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
				[
					SNew(STextBlock)
					.AutoWrapText(true)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8.5f))
					.Text_Lambda([]()
					{
						const UIsrionFaceSettings* S = UIsrionFaceSettings::Get();
						return FText::FromString(FString::Printf(
							TEXT("Репозиторий: %s (%s / %s)"),
							S ? *S->SkillRepositoryUrl : TEXT("https://github.com/Mmitekk/IsrionFace.git"),
							S ? *S->SkillRepositoryBranch : TEXT("main"),
							S ? *S->SkillRelativePathInRepo : TEXT("Skills/isrion-face-rig")));
					})
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 6.0f)
				[
					SNew(STextBlock)
					.AutoWrapText(true)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8.5f))
					.Text_Lambda([this]() { return FText::FromString(SkillStatusText); })
					.ColorAndOpacity(FSlateColor(FLinearColor(0.75f, 0.86f, 0.76f)))
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.6f).Padding(0.0f, 0.0f, 4.0f, 0.0f)
					[
						SNew(SButton)
						.HAlign(HAlign_Center)
						.Text(LOCTEXT("BtnUpdateSkill", "Обновить скилл из репозитория"))
						.OnClicked(this, &SIsrionFacePanel::OnUpdateSkillClicked)
					]
					+ SHorizontalBox::Slot().FillWidth(0.4f).Padding(4.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SButton)
						.HAlign(HAlign_Center)
						.Text(LOCTEXT("BtnOpenSkillDir", "Открыть папку скилла"))
						.OnClicked(this, &SIsrionFacePanel::OnOpenSkillFolderClicked)
					]
				]
			]
		]

		// 3. Глобальные настройки и мастер-материалы плагина
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 6.0f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
			.Padding(10.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 6.0f)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("SrvPlugin", "Обслуживание плагина и глобальные пресеты"))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.55f).Padding(0.0f, 0.0f, 4.0f, 0.0f)
					[
						SNew(SButton)
						.HAlign(HAlign_Center)
						.Text(LOCTEXT("BtnOpenProjSettingsSrv", "Project Settings -> Isrion Face"))
						.OnClicked(this, &SIsrionFacePanel::OnOpenGlobalSettingsClicked)
					]
					+ SHorizontalBox::Slot().FillWidth(0.45f).Padding(4.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SButton)
						.HAlign(HAlign_Center)
						.Text(LOCTEXT("BtnRebuildMasters", "Пересобрать мастер-материалы"))
						.OnClicked(this, &SIsrionFacePanel::OnRebuildMasterAssetsClicked)
					]
				]
			]
		]

		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 0.0f)
		[
			SNew(SButton)
			.HAlign(HAlign_Center)
			.ContentPadding(FMargin(8.0f, 6.0f))
			.Text(LOCTEXT("SrvBackStep1", "← Вернуться к мастеру (Шаг 1)"))
			.OnClicked_Lambda([this]() { GoToStep(0); return FReply::Handled(); })
		];
}

void SIsrionFacePanel::GoToStep(int32 NewStepIndex)
{
	ActiveStepIndex = FMath::Clamp(NewStepIndex, 0, 4);
	if (ActiveStepIndex == 3)
	{
		RefreshEyePresetOptions();
	}
}

void SIsrionFacePanel::SetTargetContext(USkeletalMesh* InMesh, USkeletalMeshComponent* InPreviewComp, UIsrionFaceProfileAsset* InProfile)
{
	TargetMesh = InMesh;
	bMaterialsAppliedInSession = false;
	if (InPreviewComp)
	{
		PreviewMeshComp = InPreviewComp;
	}

	if (InProfile)
	{
		ActiveProfile = InProfile;
		LoadFromProfile(InProfile);
	}
	else if (InMesh)
	{
		if (UIsrionFaceProfileAsset* Found = UIsrionFaceAssetFactory::AutoFindFaceProfileForMesh(InMesh))
		{
			ActiveProfile = Found;
			LoadFromProfile(Found);
		}
		else
		{
			ActiveProfile = nullptr;
		}
	}

	RefreshEyePresetOptions();
	RefreshDiagnostics();
	ActiveStepIndex = 0;
}

void SIsrionFacePanel::LoadFromProfile(UIsrionFaceProfileAsset* Profile)
{
	if (!Profile)
	{
		return;
	}
	MaterialSettings = Profile->MaterialSettings;
	LipSyncSettings = Profile->LipSyncSettings;
	SelectedEyePreset = Profile->DefaultEyePresetName;
	DefaultEyeActivityLevel = Profile->DefaultEyeActivityLevel;
	CharBlinkFreqMul = Profile->CharacterBlinkFrequencyMultiplier;
	CharBlinkSpeedMul = Profile->CharacterBlinkSpeedMultiplier;
	CharBaseCloseOffset = Profile->CharacterBaseEyelidOffset;

	if (!TargetMesh.IsValid() && !Profile->TargetSkeletalMesh.IsNull())
	{
		TargetMesh = Profile->TargetSkeletalMesh.LoadSynchronous();
	}
	RefreshEyePresetOptions();
}

void SIsrionFacePanel::RefreshEyePresetOptions()
{
	EyePresetOptions.Reset();
	SelectedEyePresetItem.Reset();

	const UIsrionFaceSettings* Settings = UIsrionFaceSettings::Get();
	if (Settings)
	{
		for (const FName& Name : Settings->GetAllEyePresetNames())
		{
			TSharedPtr<FName> Item = MakeShared<FName>(Name);
			EyePresetOptions.Add(Item);
			if (Name == SelectedEyePreset)
			{
				SelectedEyePresetItem = Item;
			}
		}
	}

	if (!SelectedEyePresetItem.IsValid() && EyePresetOptions.Num() > 0)
	{
		SelectedEyePresetItem = EyePresetOptions[0];
		SelectedEyePreset = *SelectedEyePresetItem;
	}

	if (EyePresetComboBox.IsValid())
	{
		EyePresetComboBox->RefreshOptions();
		EyePresetComboBox->SetSelectedItem(SelectedEyePresetItem);
	}
}

void SIsrionFacePanel::RefreshDiagnostics()
{
	USkeletalMesh* Mesh = TargetMesh.Get();
	if (!Mesh)
	{
		LastDiag = FIsrionFaceMeshDiagnostic();
		DiagnosticSummary = TEXT("Персонаж не выбран. Укажите SkeletalMesh выше.");
		return;
	}

	LastDiag = UIsrionFaceAssetFactory::DiagnoseMesh(Mesh);

	const FString MorphStatus = (LastDiag.FoundStandardMorphs >= LastDiag.TotalStandardMorphs)
		? FString::Printf(TEXT("✓ Морфы лица: %d/%d (готово)"), LastDiag.FoundStandardMorphs, LastDiag.TotalStandardMorphs)
		: FString::Printf(TEXT("✗ Морфы лица: %d/%d (нужен Шаг 2: скилл isrion-face-rig)"), LastDiag.FoundStandardMorphs, LastDiag.TotalStandardMorphs);

	const FString SlotStatus = LastDiag.IsReadyForMaterials()
		? FString::Printf(TEXT("✓ Слоты лица: %d/%d (IsrionFace: %d)"), LastDiag.FoundFaceMaterialSlots, LastDiag.TotalFaceMaterialSlots, LastDiag.FoundIsrionNamedSlots)
		: FString::Printf(TEXT("⚠ Слоты лица: %d/%d (IsrionFace: %d — чужие UV, не применять материалы до Шага 2!)"), LastDiag.FoundFaceMaterialSlots, LastDiag.TotalFaceMaterialSlots, LastDiag.FoundIsrionNamedSlots);

	const FString ProfStatus = ActiveProfile.IsValid()
		? FString::Printf(TEXT("✓ Профиль: %s"), *ActiveProfile->GetName())
		: TEXT("○ Профиль: ещё не создан (создаётся на Шаге 4)");

	FString Summary = FString::Printf(TEXT("Меш: %s\n%s\n%s\n%s"), *Mesh->GetName(), *MorphStatus, *SlotStatus, *ProfStatus);
	if (LastDiag.FoundSlotSummary.Num() > 0)
	{
		Summary += TEXT("\nНайденные слоты: ") + FString::Join(LastDiag.FoundSlotSummary, TEXT(" | "));
	}
	DiagnosticSummary = Summary;
}

FString SIsrionFacePanel::GetTargetMeshPath() const
{
	return TargetMesh.IsValid() ? TargetMesh->GetPathName() : FString();
}

FString SIsrionFacePanel::GetActiveProfilePath() const
{
	return ActiveProfile.IsValid() ? ActiveProfile->GetPathName() : FString();
}

FText SIsrionFacePanel::GetTopGuidanceBannerText() const
{
	if (!TargetMesh.IsValid())
	{
		return LOCTEXT("BannerNoMesh", "Шаг 1: Выберите SkeletalMesh персонажа.");
	}
	if (!LastDiag.IsReadyForMaterials())
	{
		return FText::FromString(FString::Printf(
			TEXT("Нужен Шаг 2 (AI-риг): у «%s» найдено %d/9 морфов. Скопируйте промпт на Шаге 2, иначе материалы не совпадут по UV!"),
			*TargetMesh->GetName(), LastDiag.FoundStandardMorphs));
	}
	if (!ActiveProfile.IsValid())
	{
		return FText::FromString(FString::Printf(
			TEXT("Меш «%s» готов (%d/9 морфов)! Выполните Шаг 3 (Материалы) и Шаг 4 (Сохранить профиль)."),
			*TargetMesh->GetName(), LastDiag.FoundStandardMorphs));
	}
	return FText::FromString(FString::Printf(
		TEXT("✓ «%s» настроен! Профиль: %s — назначьте его на UIsrionFaceComponent."),
		*TargetMesh->GetName(), *ActiveProfile->GetName()));
}

FSlateColor SIsrionFacePanel::GetTopGuidanceBannerColor() const
{
	if (!TargetMesh.IsValid())
	{
		return FSlateColor(FLinearColor(0.95f, 0.85f, 0.55f));
	}
	if (!LastDiag.IsReadyForMaterials())
	{
		return FSlateColor(FLinearColor(1.0f, 0.55f, 0.45f));
	}
	if (!ActiveProfile.IsValid())
	{
		return FSlateColor(FLinearColor(0.65f, 0.88f, 1.0f));
	}
	return FSlateColor(FLinearColor(0.55f, 0.95f, 0.65f));
}

FText SIsrionFacePanel::GetSelectedPresetDescription() const
{
	const UIsrionFaceSettings* Settings = UIsrionFaceSettings::Get();
	FIsrionEyeStatePreset P;
	if (Settings && Settings->FindEyeStatePreset(SelectedEyePreset, P))
	{
		return FText::FromString(FString::Printf(
			TEXT("%s (интервал %.2f..%.2f с, скорость x%.2f, закрытие %.0f%%)"),
			*P.Description.ToString(),
			P.IntervalMinSec, P.IntervalMaxSec, P.SpeedMultiplier, P.BaseEyelidClose * 100.0f));
	}
	return LOCTEXT("PresetDescMissing", "Пресет не найден в Project Settings -> Isrion Face.");
}

TSharedRef<SWidget> SIsrionFacePanel::MakeColorRow(const FText& Label, const FText& Tooltip, FLinearColor* ColorPtr)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.55f).VAlign(VAlign_Center).Padding(0.0f, 2.0f)
		[
			SNew(STextBlock).Text(Label).ToolTipText(Tooltip)
		]
		+ SHorizontalBox::Slot().FillWidth(0.45f).Padding(0.0f, 2.0f)
		[
			SNew(SColorBlock)
			.Color_Lambda([ColorPtr]() { return *ColorPtr; })
			.Size(FVector2D(120.0f, 18.0f))
			.ShowBackgroundForAlpha(false)
			.OnMouseButtonDown_Lambda([ColorPtr](const FGeometry&, const FPointerEvent& MouseEvent) -> FReply
			{
				if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
				{
					FColorPickerArgs Args;
					Args.bUseAlpha = false;
					Args.bIsModal = false;
					Args.InitialColor = *ColorPtr;
					Args.OnColorCommitted = FOnLinearColorValueChanged::CreateLambda([ColorPtr](FLinearColor NewCol)
					{
						*ColorPtr = NewCol;
					});
					OpenColorPicker(Args);
					return FReply::Handled();
				}
				return FReply::Unhandled();
			})
		];
}

TSharedRef<SWidget> SIsrionFacePanel::MakeScalarRow(const FText& Label, const FText& Tooltip, float* ValPtr, float MinVal, float MaxVal)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.55f).VAlign(VAlign_Center).Padding(0.0f, 2.0f)
		[
			SNew(STextBlock).Text(Label).ToolTipText(Tooltip)
		]
		+ SHorizontalBox::Slot().FillWidth(0.45f).Padding(0.0f, 2.0f)
		[
			SNew(SSpinBox<float>)
			.MinValue(MinVal)
			.MaxValue(MaxVal)
			.MinSliderValue(MinVal)
			.MaxSliderValue(MaxVal)
			.Delta(0.01f)
			.Value_Lambda([ValPtr]() { return *ValPtr; })
			.OnValueChanged_Lambda([ValPtr](float NewVal) { *ValPtr = NewVal; })
		];
}

void SIsrionFacePanel::SetPreviewMorphs(float Blink, float Jaw, float VisO, float VisE, float Smile)
{
	USkeletalMeshComponent* Comp = PreviewMeshComp.Get();
	if (!Comp)
	{
		StatusMessage = TEXT("Чтобы проверять морфы прямо в превью, откройте эту панель кнопкой 'Isrion Face' в окне SkeletalMesh Editor.");
		return;
	}
	Comp->SetMorphTarget(TEXT("eyeBlinkBoth"), Blink, false);
	Comp->SetMorphTarget(TEXT("jawOpen"), Jaw, false);
	Comp->SetMorphTarget(TEXT("viseme_O"), VisO, false);
	Comp->SetMorphTarget(TEXT("viseme_E"), VisE, false);
	Comp->SetMorphTarget(TEXT("mouthSmile"), Smile, false);
}

FReply SIsrionFacePanel::OnOpenGlobalSettingsClicked()
{
	if (ISettingsModule* SettingsModule = FModuleManager::GetModulePtr<ISettingsModule>("Settings"))
	{
		SettingsModule->ShowViewer(TEXT("Project"), TEXT("Plugins"), TEXT("IsrionFace"));
	}
	return FReply::Handled();
}

FReply SIsrionFacePanel::OnCopyAiPromptClicked()
{
	const FString Prompt = UIsrionFaceAssetFactory::BuildAiPromptForMesh(TargetMesh.Get());
	FPlatformApplicationMisc::ClipboardCopy(*Prompt);
	StatusMessage = TEXT("Промпт скопирован! Вставьте его в UE 5.9 AI Assistant (или Antigravity) и дождитесь завершения.");
	ShowFaceToast(TEXT("Промпт для AI Assistant скопирован в буфер!"), true);
	return FReply::Handled();
}

FReply SIsrionFacePanel::OnRecheckMeshClicked()
{
	RefreshDiagnostics();
	if (LastDiag.IsReadyForMaterials())
	{
		StatusMessage = TEXT("Отлично! Меш готов (9/9 морфов и слоты лица найдены). Переходим к Шагу 3: Материалы.");
		ShowFaceToast(TEXT("Меш готов! Переход к Шагу 3."), true);
		GoToStep(2);
	}
	else
	{
		StatusMessage = FString::Printf(TEXT("Пока найдено %d/9 морфов. Запустите скопированный промпт в AI Assistant и реимпортируйте меш."), LastDiag.FoundStandardMorphs);
		ShowFaceToast(TEXT("Морфы лица ещё не найдены — выполните промпт в AI Assistant."), false);
	}
	return FReply::Handled();
}

FReply SIsrionFacePanel::OnRefreshPresetsClicked()
{
	RefreshEyePresetOptions();
	StatusMessage = FString::Printf(TEXT("Список пресетов обновлён (%d шт.)."), EyePresetOptions.Num());
	return FReply::Handled();
}

FReply SIsrionFacePanel::OnApplyMaterialsClicked()
{
	USkeletalMesh* Mesh = TargetMesh.Get();
	if (!Mesh)
	{
		ShowFaceToast(TEXT("Сначала выберите SkeletalMesh на Шаге 1."), false);
		return FReply::Handled();
	}

	RefreshDiagnostics();
	if (!LastDiag.IsReadyForMaterials())
	{
		const EAppReturnType::Type Choice = FMessageDialog::Open(
			EAppMsgType::YesNo,
			FText::FromString(FString::Printf(
				TEXT("Внимание! Меш «%s» ещё не обработан скиллом isrion-face-rig (найдено %d/9 морфов, слотов M_IsrionFace_*: %d).\n\n")
				TEXT("Применение материалов плагина к чужой UV-развёртке может скрыть или развернуть ресницы!\n")
				TEXT("(Исходные слоты будут автоматически сохранены для отката.)\n\n")
				TEXT("Всё равно применить материалы?"),
				*Mesh->GetName(), LastDiag.FoundStandardMorphs, LastDiag.FoundIsrionNamedSlots)),
			LOCTEXT("UvWarnDialogTitle", "Isrion Face — Проверка готовности меша"));

		if (Choice != EAppReturnType::Yes)
		{
			StatusMessage = TEXT("Применение отменено. Выполните сначала Шаг 2 (AI-риг), чтобы не сломать UV ресниц.");
			return FReply::Handled();
		}
	}

	FString Report;
	const bool bOk = UIsrionFaceAssetFactory::ApplyFaceMaterialsToMesh(Mesh, MaterialSettings, ActiveProfile.Get(), true, &Report);
	StatusMessage = Report;
	if (bOk)
	{
		bMaterialsAppliedInSession = true;
	}
	RefreshDiagnostics();
	ShowFaceToast(bOk ? TEXT("Материалы применены! (Исходные слоты сохранены в бэкап.)") : TEXT("Слоты материалов лица не найдены на меше."), bOk);
	return FReply::Handled();
}

FReply SIsrionFacePanel::OnResetMaterialsDefaultsClicked()
{
	MaterialSettings = FIsrionFaceMaterialSettings();
	StatusMessage = TEXT("Цвета сброшены к значениям по умолчанию. Нажмите «Создать/обновить MI_* и применить к мешу».");
	return FReply::Handled();
}

FReply SIsrionFacePanel::OnRestoreOriginalMaterialsClicked()
{
	USkeletalMesh* Mesh = TargetMesh.Get();
	FString Msg;
	const bool bOk = UIsrionFaceAssetFactory::RestoreOriginalMeshMaterials(Mesh, true, &Msg);
	StatusMessage = Msg;
	if (bOk)
	{
		bMaterialsAppliedInSession = false;
	}
	RefreshDiagnostics();
	ShowFaceToast(bOk ? TEXT("Исходные материалы меша восстановлены!") : Msg, bOk);
	return FReply::Handled();
}

FReply SIsrionFacePanel::OnRebuildMasterAssetsClicked()
{
	FString Report;
	const bool bOk = UIsrionFaceAssetFactory::EnsurePluginMasterAssets(true, &Report);
	StatusMessage = Report;
	ShowFaceToast(bOk ? TEXT("Мастер-материалы и текстуры /IsrionFace/ пересобраны!") : TEXT("Ошибка пересборки мастер-материалов."), bOk);
	return FReply::Handled();
}

FReply SIsrionFacePanel::OnSaveProfileClicked()
{
	USkeletalMesh* Mesh = TargetMesh.Get();
	FString Report;
	UIsrionFaceProfileAsset* Prof = UIsrionFaceAssetFactory::CreateOrUpdateFaceProfile(
		Mesh,
		ActiveProfile.Get(),
		SelectedEyePreset,
		DefaultEyeActivityLevel,
		CharBlinkFreqMul,
		CharBlinkSpeedMul,
		CharBaseCloseOffset,
		LipSyncSettings,
		MaterialSettings,
		true,
		&Report);

	if (Prof)
	{
		ActiveProfile = Prof;
		// Автоматически обновить JSON-бэкап персонажа при сохранении профиля
		if (Mesh)
		{
			FIsrionFaceCharacterBackupData AutoBak;
			AutoBak.TargetMeshPath = Mesh->GetPathName();
			AutoBak.ProfilePath = Prof->GetPathName();
			AutoBak.DefaultEyePresetName = SelectedEyePreset;
			AutoBak.DefaultEyeActivityLevel = DefaultEyeActivityLevel;
			AutoBak.CharacterBlinkFrequencyMultiplier = CharBlinkFreqMul;
			AutoBak.CharacterBlinkSpeedMultiplier = CharBlinkSpeedMul;
			AutoBak.CharacterBaseEyelidOffset = CharBaseCloseOffset;
			AutoBak.MaterialSettings = MaterialSettings;
			AutoBak.LipSyncSettings = LipSyncSettings;
			AutoBak.MorphMapping = Prof->MorphMapping;
			AutoBak.LODSettings = Prof->LODSettings;
			UIsrionFaceAssetFactory::SaveCharacterBackup(Mesh, AutoBak);
		}
		RefreshDiagnostics();
		StatusMessage = Report + TEXT(" (+ обновлён JSON-бэкап в Saved/IsrionFace/)");
		ShowFaceToast(TEXT("Профиль персонажа сохранён!"), true);
	}
	else
	{
		StatusMessage = Report;
		ShowFaceToast(TEXT("Не удалось сохранить профиль."), false);
	}
	return FReply::Handled();
}

FReply SIsrionFacePanel::OnUpdateSkillClicked()
{
	FString Report;
	const bool bOk = UIsrionFaceAssetFactory::UpdateSkillFromRepository(&Report);
	SkillStatusText = UIsrionFaceAssetFactory::GetSkillStatusSummary();
	StatusMessage = Report;
	ShowFaceToast(
		bOk ? TEXT("Скилл isrion-face-rig обновлён и перезагружен в UE 5.9 AI Assistant!") : TEXT("Ошибка обновления скилла (см. статус/лог)."),
		bOk);
	return FReply::Handled();
}

FReply SIsrionFacePanel::OnOpenSkillFolderClicked()
{
	const FString SkillDir = UIsrionFaceAssetFactory::GetPluginSkillDirectory();
	FPlatformProcess::ExploreFolder(*SkillDir);
	return FReply::Handled();
}

FReply SIsrionFacePanel::OnSaveCharacterBackupClicked()
{
	USkeletalMesh* Mesh = TargetMesh.Get();
	if (!Mesh)
	{
		ShowFaceToast(TEXT("Сначала выберите SkeletalMesh на Шаге 1."), false);
		return FReply::Handled();
	}

	FIsrionFaceCharacterBackupData Data;
	Data.TargetMeshPath = Mesh->GetPathName();
	Data.ProfilePath = ActiveProfile.IsValid() ? ActiveProfile->GetPathName() : FString();
	Data.DefaultEyePresetName = SelectedEyePreset;
	Data.DefaultEyeActivityLevel = DefaultEyeActivityLevel;
	Data.CharacterBlinkFrequencyMultiplier = CharBlinkFreqMul;
	Data.CharacterBlinkSpeedMultiplier = CharBlinkSpeedMul;
	Data.CharacterBaseEyelidOffset = CharBaseCloseOffset;
	Data.MaterialSettings = MaterialSettings;
	Data.LipSyncSettings = LipSyncSettings;
	if (ActiveProfile.IsValid())
	{
		Data.MorphMapping = ActiveProfile->MorphMapping;
		Data.LODSettings = ActiveProfile->LODSettings;
	}

	FString Msg;
	const bool bOk = UIsrionFaceAssetFactory::SaveCharacterBackup(Mesh, Data, &Msg);
	StatusMessage = Msg;
	ShowFaceToast(bOk ? TEXT("Бэкап персонажа сохранён в JSON!") : Msg, bOk);
	return FReply::Handled();
}

FReply SIsrionFacePanel::OnLoadCharacterBackupClicked()
{
	USkeletalMesh* Mesh = TargetMesh.Get();
	if (!Mesh)
	{
		ShowFaceToast(TEXT("Сначала выберите SkeletalMesh на Шаге 1."), false);
		return FReply::Handled();
	}

	FIsrionFaceCharacterBackupData Loaded;
	FString Msg;
	const bool bOk = UIsrionFaceAssetFactory::LoadCharacterBackup(Mesh, Loaded, &Msg);
	StatusMessage = Msg;
	if (bOk)
	{
		SelectedEyePreset = Loaded.DefaultEyePresetName;
		DefaultEyeActivityLevel = Loaded.DefaultEyeActivityLevel;
		CharBlinkFreqMul = Loaded.CharacterBlinkFrequencyMultiplier;
		CharBlinkSpeedMul = Loaded.CharacterBlinkSpeedMultiplier;
		CharBaseCloseOffset = Loaded.CharacterBaseEyelidOffset;
		MaterialSettings = Loaded.MaterialSettings;
		LipSyncSettings = Loaded.LipSyncSettings;
		RefreshEyePresetOptions();
		ShowFaceToast(TEXT("Бэкап персонажа загружен! Примените на Шаге 3 / сохраните профиль на Шаге 4."), true);
	}
	else
	{
		ShowFaceToast(Msg, false);
	}
	return FReply::Handled();
}

FReply SIsrionFacePanel::OnSaveGlobalBackupClicked()
{
	FString Msg;
	const bool bOk = UIsrionFaceAssetFactory::SaveGlobalSettingsBackup(&Msg);
	StatusMessage = Msg;
	ShowFaceToast(bOk ? TEXT("Бэкап глобальных настроек (Project Settings) сохранён!") : Msg, bOk);
	return FReply::Handled();
}

FReply SIsrionFacePanel::OnRestoreGlobalBackupClicked()
{
	FString Msg;
	const bool bOk = UIsrionFaceAssetFactory::RestoreGlobalSettingsBackup(&Msg);
	StatusMessage = Msg;
	if (bOk)
	{
		RefreshEyePresetOptions();
		ShowFaceToast(TEXT("Глобальные настройки восстановлены из бэкапа!"), true);
	}
	else
	{
		ShowFaceToast(Msg, false);
	}
	return FReply::Handled();
}

FReply SIsrionFacePanel::OnOpenBackupFolderClicked()
{
	const FString Dir = UIsrionFaceAssetFactory::GetBackupRootDirectory();
	IFileManager::Get().MakeDirectory(*Dir, true);
	FPlatformProcess::ExploreFolder(*Dir);
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
