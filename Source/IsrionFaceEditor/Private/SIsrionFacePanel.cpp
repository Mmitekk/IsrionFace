// Copyright (c) 2026 Isrion Team. All Rights Reserved.

#include "SIsrionFacePanel.h"
#include "IsrionFaceAssetFactory.h"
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
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Styling/AppStyle.h"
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
	DiagnosticSummary = TEXT("Выберите SkeletalMesh персонажа (подготовленный скиллом isrion-face-rig).");
	StatusMessage = TEXT("Готово. Глобальные пресеты глаз, шкала 0..10 и таблица букв липсинка настраиваются в Project Settings -> Plugins -> Isrion Face.");

	ChildSlot
	[
		SNew(SScrollBox)
		+ SScrollBox::Slot()
		.Padding(10.0f)
		[
			SNew(SVerticalBox)

			// Заголовок + кнопка глобальных настроек
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 0.0f, 0.0f, 8.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("FacePanelTitle", "Isrion Face — Материалы лица, Глаза и Липсинк"))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 13))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SButton)
					.Text(LOCTEXT("BtnOpenSettings", "Глобальные настройки (Project Settings)"))
					.ToolTipText(LOCTEXT("TipOpenSettings", "Открыть Project Settings -> Plugins -> Isrion Face (пресеты глаз, шкала 0..10, список букв для липсинка)"))
					.OnClicked(this, &SIsrionFacePanel::OnOpenGlobalSettingsClicked)
				]
			]

			// 1. Персонаж и профиль
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 4.0f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
				.Padding(8.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 6.0f)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("SecChar", "1. Персонаж и профиль лица"))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
					]

					// SkeletalMesh picker
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 3.0f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(0.36f).VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(LOCTEXT("LblSkm", "Персонаж (SkeletalMesh):"))
							.ToolTipText(LOCTEXT("TipSkm", "Скелетная сетка персонажа с морфами глаз/губ и слотами M_IsrionFace_*."))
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

					// FaceProfile picker
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 3.0f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(0.36f).VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(LOCTEXT("LblProfile", "Профиль (FaceProfile):"))
							.ToolTipText(LOCTEXT("TipProfile", "DataAsset профиля персонажа (DA_*_FaceProfile). Назначается на компонент UIsrionFaceComponent."))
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

					// Диагностика меша
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 2.0f)
					[
						SNew(STextBlock)
						.AutoWrapText(true)
						.Text_Lambda([this]() { return FText::FromString(DiagnosticSummary); })
						.ColorAndOpacity(FSlateColor(FLinearColor(0.75f, 0.85f, 0.95f)))
					]
				]
			]

			// 2. Материалы лица (ресницы, зубы, полость рта, губы, язык)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 6.0f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
				.Padding(8.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 6.0f)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("SecMats", "2. Материалы лица для этого персонажа"))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
					]

					+ SVerticalBox::Slot().AutoHeight()[ MakeColorRow(LOCTEXT("LblLashTint", "Ресницы — оттенок (LashTint):"), LOCTEXT("TipLashTint", "Множитель цвета ресниц поверх базовой текстуры волосков."), &MaterialSettings.LashTint) ]
					+ SVerticalBox::Slot().AutoHeight()[ MakeScalarRow(LOCTEXT("LblLashClip", "Ресницы — порог альфы (густота):"), LOCTEXT("TipLashClip", "Меньше = гуще и шире, больше = тоньше волоски (по умолчанию 0.22)."), &MaterialSettings.LashAlphaClip, 0.05f, 0.85f) ]
					+ SVerticalBox::Slot().AutoHeight()[ MakeScalarRow(LOCTEXT("LblLashRough", "Ресницы — шероховатость:"), LOCTEXT("TipLashRough", "Roughness ресниц (0.1..1.0)."), &MaterialSettings.LashRoughness, 0.10f, 1.00f) ]

					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f)[ SNew(SSeparator) ]

					+ SVerticalBox::Slot().AutoHeight()[ MakeColorRow(LOCTEXT("LblTeethTint", "Зубы — оттенок эмали (TeethTint):"), LOCTEXT("TipTeethTint", "Оттенок зубов и дёсен (белый/тёплый слоновой кости)."), &MaterialSettings.TeethTint) ]
					+ SVerticalBox::Slot().AutoHeight()[ MakeScalarRow(LOCTEXT("LblTeethFill", "Зубы — подсветка в тени рта:"), LOCTEXT("TipTeethFill", "Небольшой Emissive-fill, чтобы зубы внутри рта не темнели в черноту (0.0..0.30)."), &MaterialSettings.TeethAmbientFill, 0.00f, 0.30f) ]
					+ SVerticalBox::Slot().AutoHeight()[ MakeScalarRow(LOCTEXT("LblTeethRough", "Зубы — шероховатость эмали:"), LOCTEXT("TipTeethRough", "Roughness зубов (0.18..0.28 — влажная эмаль)."), &MaterialSettings.TeethRoughness, 0.05f, 0.80f) ]

					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f)[ SNew(SSeparator) ]

					+ SVerticalBox::Slot().AutoHeight()[ MakeColorRow(LOCTEXT("LblMouthCol", "Полость рта — цвет глубины:"), LOCTEXT("TipMouthCol", "Тёмно-бордовый цвет задней стенки полости рта (MouthBag)."), &MaterialSettings.MouthInteriorColor) ]
					+ SVerticalBox::Slot().AutoHeight()[ MakeColorRow(LOCTEXT("LblInnerLip", "Внутренняя кромка губ:"), LOCTEXT("TipInnerLip", "Цвет внутренней влажной поверхности губ."), &MaterialSettings.InnerLipColor) ]
					+ SVerticalBox::Slot().AutoHeight()[ MakeColorRow(LOCTEXT("LblTongue", "Язык — цвет:"), LOCTEXT("TipTongue", "Цвет поверхности языка."), &MaterialSettings.TongueColor) ]

					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 0.0f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(0.50f).Padding(0.0f, 0.0f, 4.0f, 0.0f)
						[
							SNew(SButton)
							.HAlign(HAlign_Center)
							.Text(LOCTEXT("BtnApplyMats", "Создать/обновить MI_* и применить к сетке"))
							.ToolTipText(LOCTEXT("TipApplyMats", "Создаст персональные MaterialInstance в FaceMaterials/ рядом с мешем и назначит в слоты ресниц, зубов и рта."))
							.OnClicked(this, &SIsrionFacePanel::OnApplyMaterialsClicked)
						]
						+ SHorizontalBox::Slot().FillWidth(0.25f).Padding(2.0f, 0.0f)
						[
							SNew(SButton)
							.HAlign(HAlign_Center)
							.Text(LOCTEXT("BtnResetMats", "Сбросить цвета"))
							.OnClicked(this, &SIsrionFacePanel::OnResetMaterialsDefaultsClicked)
						]
						+ SHorizontalBox::Slot().FillWidth(0.25f).Padding(4.0f, 0.0f, 0.0f, 0.0f)
						[
							SNew(SButton)
							.HAlign(HAlign_Center)
							.Text(LOCTEXT("BtnRebuildMasters", "Пересобрать мастеры"))
							.ToolTipText(LOCTEXT("TipRebuildMasters", "Пересоздать текстуры и 5 мастер-материалов плагина в /IsrionFace/Materials/"))
							.OnClicked(this, &SIsrionFacePanel::OnRebuildMasterAssetsClicked)
						]
					]
				]
			]

			// 3. Поведение глаз персонажа
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 6.0f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
				.Padding(8.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 6.0f)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("SecEyes", "3. Поведение глаз персонажа (пресет по умолчанию и скорость)"))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
					]

					// Выбор пресета из Project Settings
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 3.0f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(0.36f).VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(LOCTEXT("LblEyePreset", "Пресет глаз по умолчанию:"))
							.ToolTipText(LOCTEXT("TipEyePreset", "Берётся из глобального списка Project Settings -> Plugins -> Isrion Face -> EyeStatePresets."))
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
							.ToolTipText(LOCTEXT("TipRefreshPresets", "Перечитать список пресетов из Project Settings"))
							.OnClicked(this, &SIsrionFacePanel::OnRefreshPresetsClicked)
						]
					]

					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 4.0f)
					[
						SNew(STextBlock)
						.AutoWrapText(true)
						.Text(this, &SIsrionFacePanel::GetSelectedPresetDescription)
						.ColorAndOpacity(FSlateColor(FLinearColor(0.68f, 0.72f, 0.76f)))
					]

					+ SVerticalBox::Slot().AutoHeight()[ MakeScalarRow(LOCTEXT("LblActLvl", "Шкала активности 0..10 (-1 = пресет):"), LOCTEXT("TipActLvl", "-1 = использовать пресет по имени; 0 = глаза закрыты; 1 = редко; 5 = норма; 8..10 = очень часто/быстро."), &DefaultEyeActivityLevel, -1.0f, 10.0f) ]
					+ SVerticalBox::Slot().AutoHeight()[ MakeScalarRow(LOCTEXT("LblFreqMul", "Множитель частоты моргания:"), LOCTEXT("TipFreqMul", "Индивидуальная частота для персонажа (>1 чаще, <1 реже)."), &CharBlinkFreqMul, 0.10f, 4.00f) ]
					+ SVerticalBox::Slot().AutoHeight()[ MakeScalarRow(LOCTEXT("LblSpdMul", "Множитель скорости моргания:"), LOCTEXT("TipSpdMul", "Индивидуальная скорость смыкания/открытия век (>1 быстрее)."), &CharBlinkSpeedMul, 0.20f, 4.00f) ]
					+ SVerticalBox::Slot().AutoHeight()[ MakeScalarRow(LOCTEXT("LblBaseClose", "Базовый прищур век (0..0.6):"), LOCTEXT("TipBaseClose", "Персональная добавка прикрытия век в покое."), &CharBaseCloseOffset, 0.00f, 0.60f) ]
				]
			]

			// 4. Губы и липсинк персонажа
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 6.0f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
				.Padding(8.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 6.0f)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("SecLipSync", "4. Губы и липсинк персонажа"))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
					]

					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(0.5f)
						[
							SNew(SCheckBox)
							.IsChecked_Lambda([this]() { return LipSyncSettings.bEnableTextLipSync ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
							.OnCheckStateChanged_Lambda([this](ECheckBoxState S) { LipSyncSettings.bEnableTextLipSync = (S == ECheckBoxState::Checked); })
							[
								SNew(STextBlock).Text(LOCTEXT("ChkTextLS", "Текстовый липсинк (по таблице букв)"))
							]
						]
						+ SHorizontalBox::Slot().FillWidth(0.5f)
						[
							SNew(SCheckBox)
							.IsChecked_Lambda([this]() { return LipSyncSettings.bEnableAudioLipSync ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
							.OnCheckStateChanged_Lambda([this](ECheckBoxState S) { LipSyncSettings.bEnableAudioLipSync = (S == ECheckBoxState::Checked); })
							[
								SNew(STextBlock).Text(LOCTEXT("ChkAudioLS", "Аудио-липсинк (AudioComponent)"))
							]
						]
					]

					+ SVerticalBox::Slot().AutoHeight()[ MakeScalarRow(LOCTEXT("LblLSSpeed", "Скорость шевеления губ:"), LOCTEXT("TipLSSpeed", "Индивидуальная скорость артикуляции персонажа (0.25..3.0)."), &LipSyncSettings.SpeedMultiplier, 0.25f, 3.00f) ]
					+ SVerticalBox::Slot().AutoHeight()[ MakeScalarRow(LOCTEXT("LblLSAmp", "Амплитуда открытия губ:"), LOCTEXT("TipLSAmp", "Сила открытия рта и визем (0.0..1.5)."), &LipSyncSettings.Amplitude, 0.00f, 1.50f) ]
					+ SVerticalBox::Slot().AutoHeight()[ MakeScalarRow(LOCTEXT("LblLSSmooth", "Плавность переходов:"), LOCTEXT("TipLSSmooth", "Скорость сглаживания между фонемами (выше = чётче, ниже = плавнее)."), &LipSyncSettings.SmoothingSpeed, 2.00f, 40.00f) ]
				]
			]

			// 5. Превью морфов в SkeletalMeshEditor (если открыт из тулбара)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 6.0f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
				.Padding(8.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 6.0f)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("SecPreview", "5. Быстрая проверка морфов (если открыт SkeletalMesh Editor)"))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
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

			// 6. Агентский скилл UE 5.9 (AI Assistant / MCP)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 6.0f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
				.Padding(8.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 4.0f)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("SecSkill", "6. Агентский скилл UE 5.9 (AI Assistant & MCP)"))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
					[
						SNew(STextBlock)
						.AutoWrapText(true)
						.Text_Lambda([]()
						{
							const UIsrionFaceSettings* S = UIsrionFaceSettings::Get();
							return FText::FromString(FString::Printf(
								TEXT("Репозиторий скиллов: %s  (%s / %s)"),
								S ? *S->SkillRepositoryUrl : TEXT("https://github.com/Mmitekk/IsrionFace.git"),
								S ? *S->SkillRepositoryBranch : TEXT("main"),
								S ? *S->SkillRelativePathInRepo : TEXT("Skills/isrion-face-rig")));
						})
						.ColorAndOpacity(FSlateColor(FLinearColor(0.72f, 0.84f, 0.96f)))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 6.0f)
					[
						SNew(STextBlock)
						.AutoWrapText(true)
						.Text_Lambda([this]() { return FText::FromString(SkillStatusText); })
						.ColorAndOpacity(FSlateColor(FLinearColor(0.76f, 0.86f, 0.76f)))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(0.65f).Padding(0.0f, 0.0f, 4.0f, 0.0f)
						[
							SNew(SButton)
							.HAlign(HAlign_Center)
							.Text(LOCTEXT("BtnUpdateSkill", "Обновить скилл из репозитория"))
							.ToolTipText(LOCTEXT("TipUpdateSkill", "Подтянуть свежую версию скилла isrion-face-rig из GitHub/локального репо и горячо перезагрузить его в UE 5.9 AI Assistant & MCP"))
							.OnClicked(this, &SIsrionFacePanel::OnUpdateSkillClicked)
						]
						+ SHorizontalBox::Slot().FillWidth(0.35f).Padding(4.0f, 0.0f, 0.0f, 0.0f)
						[
							SNew(SButton)
							.HAlign(HAlign_Center)
							.Text(LOCTEXT("BtnOpenSkillDir", "Открыть папку скилла"))
							.OnClicked(this, &SIsrionFacePanel::OnOpenSkillFolderClicked)
						]
					]
				]
			]

			// 7. Бэкап и восстановление (JSON — по единому стандарту с IsrionCloth / IsrionAutoRig)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 6.0f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
				.Padding(8.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 6.0f)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("SecBackup", "7. Бэкап и восстановление (Saved/IsrionFace/*.json)"))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
					]

					// Строка 1: Бэкап/Загрузка текущего персонажа
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0.0f, 0.0f, 3.0f, 0.0f)
						[
							SNew(SButton)
							.HAlign(HAlign_Center)
							.Text(LOCTEXT("BtnSaveCharBackup", "Сохранить бэкап персонажа (JSON)"))
							.ToolTipText(LOCTEXT("TipSaveCharBackup", "Сохраняет материалы, пресет глаз и настройки липсинка текущего персонажа в Saved/IsrionFace/<Mesh>.face.json и создаёт снимок с датой в Backups/"))
							.OnClicked(this, &SIsrionFacePanel::OnSaveCharacterBackupClicked)
						]
						+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(3.0f, 0.0f, 0.0f, 0.0f)
						[
							SNew(SButton)
							.HAlign(HAlign_Center)
							.IsEnabled_Lambda([this]() { return UIsrionFaceAssetFactory::HasCharacterBackup(TargetMesh.Get()); })
							.Text(LOCTEXT("BtnLoadCharBackup", "Загрузить бэкап персонажа"))
							.ToolTipText(LOCTEXT("TipLoadCharBackup", "Загружает ранее сохранённый JSON-бэкап материалов, глаз и липсинка для выбранного персонажа"))
							.OnClicked(this, &SIsrionFacePanel::OnLoadCharacterBackupClicked)
						]
					]

					// Строка 2: Бэкап/Восстановление глобальных настроек (Project Settings)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 2.0f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0.0f, 0.0f, 3.0f, 0.0f)
						[
							SNew(SButton)
							.HAlign(HAlign_Center)
							.Text(LOCTEXT("BtnSaveGlobalBackup", "Бэкап глобальных настроек"))
							.ToolTipText(LOCTEXT("TipSaveGlobalBackup", "Сохраняет все глобальные пресеты/реакции глаз, шкалу 0..10 и таблицу букв липсинка из Project Settings в JSON (+ снимок с датой)"))
							.OnClicked(this, &SIsrionFacePanel::OnSaveGlobalBackupClicked)
						]
						+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(3.0f, 0.0f, 0.0f, 0.0f)
						[
							SNew(SButton)
							.HAlign(HAlign_Center)
							.IsEnabled_Lambda([]() { return UIsrionFaceAssetFactory::HasGlobalSettingsBackup(); })
							.Text(LOCTEXT("BtnRestoreGlobalBackup", "Восстановить глобальные"))
							.ToolTipText(LOCTEXT("TipRestoreGlobalBackup", "Восстанавливает пресеты глаз, шкалу 0..10 и таблицу букв в Project Settings -> Isrion Face из Saved/IsrionFace/GlobalSettings.isrionface.json"))
							.OnClicked(this, &SIsrionFacePanel::OnRestoreGlobalBackupClicked)
						]
					]

					// Строка 3: Открыть папку бэкапов
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 0.0f)
					[
						SNew(SButton)
						.HAlign(HAlign_Center)
						.Text(LOCTEXT("BtnOpenBackupsDir", "Открыть папку бэкапов (Saved/IsrionFace)"))
						.OnClicked(this, &SIsrionFacePanel::OnOpenBackupFolderClicked)
					]
				]
			]

			// Главная кнопка сохранения профиля
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 8.0f, 0.0f, 4.0f)
			[
				SNew(SButton)
				.HAlign(HAlign_Center)
				.ContentPadding(FMargin(12.0f, 6.0f))
				.Text(LOCTEXT("BtnSaveProfile", "Сохранить / создать профиль персонажа (DA_*_FaceProfile)"))
				.ToolTipText(LOCTEXT("TipSaveProfile", "Сохранить настройки глаз, липсинка и материалов в DataAsset-профиль персонажа."))
				.OnClicked(this, &SIsrionFacePanel::OnSaveProfileClicked)
			]

			// Строка статуса
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 6.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.Text_Lambda([this]() { return FText::FromString(StatusMessage); })
				.ColorAndOpacity(FSlateColor(FLinearColor(0.80f, 0.90f, 0.78f)))
			]
		]
	];
}

void SIsrionFacePanel::SetTargetContext(USkeletalMesh* InMesh, USkeletalMeshComponent* InPreviewComp, UIsrionFaceProfileAsset* InProfile)
{
	TargetMesh = InMesh;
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
		DiagnosticSummary = TEXT("Выберите SkeletalMesh персонажа.");
		return;
	}

	const FIsrionFaceMeshDiagnostic Diag = UIsrionFaceAssetFactory::DiagnoseMesh(Mesh);
	FString Summary = FString::Printf(
		TEXT("Меш: %s | Морфы: %d/%d | Слоты лица: %d/%d"),
		*Mesh->GetName(),
		Diag.FoundStandardMorphs, Diag.TotalStandardMorphs,
		Diag.FoundFaceMaterialSlots, Diag.TotalFaceMaterialSlots);

	if (Diag.MissingMorphs.Num() > 0)
	{
		TArray<FString> MissStrs;
		for (const FName& M : Diag.MissingMorphs) { MissStrs.Add(M.ToString()); }
		Summary += TEXT("\nОтсутствуют морфы: ") + FString::Join(MissStrs, TEXT(", "));
	}
	if (Diag.FoundSlotSummary.Num() > 0)
	{
		Summary += TEXT("\nСлоты: ") + FString::Join(Diag.FoundSlotSummary, TEXT(" | "));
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
		StatusMessage = TEXT("Откройте панель через кнопку 'Isrion Face' в окне SkeletalMesh Editor, чтобы проверять морфы прямо в превью.");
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
		ShowFaceToast(TEXT("Сначала выберите SkeletalMesh персонажа."), false);
		return FReply::Handled();
	}

	FString Report;
	const bool bOk = UIsrionFaceAssetFactory::ApplyFaceMaterialsToMesh(Mesh, MaterialSettings, ActiveProfile.Get(), true, &Report);
	StatusMessage = Report;
	RefreshDiagnostics();
	ShowFaceToast(bOk ? TEXT("Материалы лица применены и сохранены!") : TEXT("Не найдено слотов материалов лица на меше."), bOk);
	return FReply::Handled();
}

FReply SIsrionFacePanel::OnResetMaterialsDefaultsClicked()
{
	MaterialSettings = FIsrionFaceMaterialSettings();
	StatusMessage = TEXT("Параметры материалов сброшены к значениям по умолчанию (нажмите 'Применить' чтобы обновить MI_*).");
	return FReply::Handled();
}

FReply SIsrionFacePanel::OnRebuildMasterAssetsClicked()
{
	FString Report;
	const bool bOk = UIsrionFaceAssetFactory::EnsurePluginMasterAssets(true, &Report);
	StatusMessage = Report;
	ShowFaceToast(bOk ? TEXT("Мастер-материалы и текстуры /IsrionFace/ пересобраны!") : TEXT("Ошибка при пересборке мастер-материалов."), bOk);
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
		StatusMessage = Report;
		ShowFaceToast(TEXT("Профиль лица сохранён!"), true);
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
		ShowFaceToast(TEXT("Сначала выберите SkeletalMesh персонажа."), false);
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
		ShowFaceToast(TEXT("Сначала выберите SkeletalMesh персонажа."), false);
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
		ShowFaceToast(TEXT("Бэкап персонажа загружен! Нажмите «Применить» / «Сохранить профиль» для записи в ассеты."), true);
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
