// Copyright (c) 2026 Isrion Team. All Rights Reserved.

#include "IsrionFaceInspectCommandlet.h"
#include "IsrionFaceAssetFactory.h"
#include "IsrionFaceEditorModule.h"
#include "IsrionFaceComponent.h"
#include "IsrionFaceProfileAsset.h"
#include "IsrionFaceSettings.h"

#include "Engine/SkeletalMesh.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Misc/Parse.h"

UIsrionFaceInspectCommandlet::UIsrionFaceInspectCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UIsrionFaceInspectCommandlet::Main(const FString& Params)
{
	const bool bBuildMasters = FParse::Param(*Params, TEXT("BuildMasterAssets"));
	const bool bForceRebuild = FParse::Param(*Params, TEXT("ForceRebuild"));
	const bool bRunTests = FParse::Param(*Params, TEXT("RunTests")) || (!bBuildMasters && !Params.Contains(TEXT("SetupMesh=")));

	FString SetupMeshPath;
	FParse::Value(*Params, TEXT("SetupMesh="), SetupMeshPath);

	int32 FailCount = 0;

	if (bBuildMasters)
	{
		UE_LOG(LogIsrionFaceEditor, Display, TEXT("=== [IsrionFaceInspect] Step: BuildMasterAssets (Force=%d) ==="), bForceRebuild ? 1 : 0);
		FString Report;
		const bool bOk = UIsrionFaceAssetFactory::EnsurePluginMasterAssets(bForceRebuild, &Report);
		UE_LOG(LogIsrionFaceEditor, Display, TEXT("%s"), *Report);
		if (!bOk)
		{
			UE_LOG(LogIsrionFaceEditor, Error, TEXT("[FAIL] BuildMasterAssets failed."));
			FailCount++;
		}
		else
		{
			UE_LOG(LogIsrionFaceEditor, Display, TEXT("[PASS] Master textures & 5 master materials ready in /IsrionFace/."));
		}
	}

	if (!SetupMeshPath.IsEmpty())
	{
		UE_LOG(LogIsrionFaceEditor, Display, TEXT("=== [IsrionFaceInspect] Step: SetupMesh '%s' ==="), *SetupMeshPath);
		USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *SetupMeshPath);
		if (!Mesh)
		{
			UE_LOG(LogIsrionFaceEditor, Error, TEXT("[FAIL] Could not load SkeletalMesh: %s"), *SetupMeshPath);
			FailCount++;
		}
		else
		{
			const FIsrionFaceMeshDiagnostic Diag = UIsrionFaceAssetFactory::DiagnoseMesh(Mesh);
			UE_LOG(LogIsrionFaceEditor, Display, TEXT("DiagnoseMesh: Morphs=%d/%d, FaceSlots=%d/%d"),
				Diag.FoundStandardMorphs, Diag.TotalStandardMorphs,
				Diag.FoundFaceMaterialSlots, Diag.TotalFaceMaterialSlots);

			FIsrionFaceMaterialSettings MatSettings;
			FIsrionFaceLipSyncSettings LipSettings;
			FString ProfReport;
			UIsrionFaceProfileAsset* Profile = UIsrionFaceAssetFactory::CreateOrUpdateFaceProfile(
				Mesh,
				UIsrionFaceAssetFactory::AutoFindFaceProfileForMesh(Mesh),
				TEXT("Normal"),
				-1.0f,
				1.0f,
				1.0f,
				0.0f,
				LipSettings,
				MatSettings,
				true,
				&ProfReport);
			UE_LOG(LogIsrionFaceEditor, Display, TEXT("%s"), *ProfReport);

			FString MatReport;
			const bool bApplied = UIsrionFaceAssetFactory::ApplyFaceMaterialsToMesh(Mesh, MatSettings, Profile, true, &MatReport);
			UE_LOG(LogIsrionFaceEditor, Display, TEXT("%s"), *MatReport);
			if (!bApplied || !Profile)
			{
				UE_LOG(LogIsrionFaceEditor, Error, TEXT("[FAIL] SetupMesh failed."));
				FailCount++;
			}
			else
			{
				UE_LOG(LogIsrionFaceEditor, Display, TEXT("[PASS] SetupMesh created MI_* and %s."), *Profile->GetPathName());
			}
		}
	}

	if (bRunTests)
	{
		UE_LOG(LogIsrionFaceEditor, Display, TEXT("=== [IsrionFaceInspect] Step: Automated Self-Tests ==="));

		// Test 1: Project Settings defaults
		const UIsrionFaceSettings* Settings = UIsrionFaceSettings::Get();
		if (!Settings || Settings->EyeStatePresets.Num() < 9 || Settings->LipSyncLetterRules.Num() < 9)
		{
			UE_LOG(LogIsrionFaceEditor, Error, TEXT("[FAIL] Settings defaults incomplete (EyePresets=%d, LetterRules=%d)"),
				Settings ? Settings->EyeStatePresets.Num() : -1,
				Settings ? Settings->LipSyncLetterRules.Num() : -1);
			FailCount++;
		}
		else
		{
			UE_LOG(LogIsrionFaceEditor, Display, TEXT("[PASS] Settings loaded: %d eye presets, %d lip-sync letter rules."),
				Settings->EyeStatePresets.Num(), Settings->LipSyncLetterRules.Num());
		}

		// Test 2: Numeric Activity Scale 0..10 monotonicity & Sleep at 0
		if (Settings)
		{
			const FIsrionEyeStatePreset P0 = Settings->EvaluateActivityLevel(0.0f);
			const FIsrionEyeStatePreset P1 = Settings->EvaluateActivityLevel(1.0f);
			const FIsrionEyeStatePreset P5 = Settings->EvaluateActivityLevel(5.0f);
			const FIsrionEyeStatePreset P10 = Settings->EvaluateActivityLevel(10.0f);

			const bool bScaleOk =
				P0.bEyesLockedClosed && FMath::IsNearlyEqual(P0.BaseEyelidClose, 1.0f, 0.01f) && !P0.bBlinkingEnabled &&
				P1.bBlinkingEnabled && P5.bBlinkingEnabled && P10.bBlinkingEnabled &&
				(P1.IntervalMinSec > P5.IntervalMinSec) && (P5.IntervalMinSec > P10.IntervalMinSec) &&
				(P10.SpeedMultiplier > P5.SpeedMultiplier) && (P5.SpeedMultiplier > P1.SpeedMultiplier);

			if (!bScaleOk)
			{
				UE_LOG(LogIsrionFaceEditor, Error, TEXT("[FAIL] Activity scale 0..10 check failed: P0(closed=%d) P1(min=%.2f) P5(min=%.2f) P10(min=%.2f)"),
					P0.bEyesLockedClosed ? 1 : 0, P1.IntervalMinSec, P5.IntervalMinSec, P10.IntervalMinSec);
				FailCount++;
			}
			else
			{
				UE_LOG(LogIsrionFaceEditor, Display, TEXT("[PASS] Activity scale 0..10: L0=Closed, L1=%.2f..%.2fs, L5=%.2f..%.2fs, L10=%.2f..%.2fs"),
					P1.IntervalMinSec, P1.IntervalMaxSec, P5.IntervalMinSec, P5.IntervalMaxSec, P10.IntervalMinSec, P10.IntervalMaxSec);
			}

			// Test 3: LipSync letter rules (RU + EN + punctuation)
			FIsrionLipSyncVisemeWeights WA, WO, WP, WDot;
			float DA = 0, DO = 0, DP = 0, DDot = 0;
			const bool bRuA = Settings->EvaluateLetter(TEXT('А'), WA, DA);
			const bool bRuO = Settings->EvaluateLetter(TEXT('о'), WO, DO);
			const bool bEnP = Settings->EvaluateLetter(TEXT('P'), WP, DP);
			const bool bDot = Settings->EvaluateLetter(TEXT('.'), WDot, DDot);

			if (!bRuA || WA.JawOpen < 0.7f || !bRuO || WO.VisemeO < 0.7f || !bEnP || WP.VisemePP < 0.7f || !bDot || DDot < 1.5f)
			{
				UE_LOG(LogIsrionFaceEditor, Error, TEXT("[FAIL] Letter evaluation failed: A(%.2f) O(%.2f) P(%.2f) Dot(dur=%.2f)"),
					WA.JawOpen, WO.VisemeO, WP.VisemePP, DDot);
				FailCount++;
			}
			else
			{
				UE_LOG(LogIsrionFaceEditor, Display, TEXT("[PASS] LipSync letters: 'А'->Jaw=%.2f, 'о'->O=%.2f, 'P'->PP=%.2f, '.'->Dur=%.2f"),
					WA.JawOpen, WO.VisemeO, WP.VisemePP, DDot);
			}
		}

		// Test 4: Runtime UIsrionFaceComponent simulation (Sleep, Activity 8, SpeakText)
		{
			USkeletalMeshComponent* DummyMesh = NewObject<USkeletalMeshComponent>(GetTransientPackage());
			UIsrionFaceComponent* FaceComp = NewObject<UIsrionFaceComponent>(GetTransientPackage());
			FaceComp->SetTargetMeshComponent(DummyMesh);

			// Sleep -> weight reaches 1.0
			const bool bFoundSleep = FaceComp->SetEyeStatePreset(TEXT("Sleep"), 0.1f);
			for (int32 i = 0; i < 20; ++i)
			{
				FaceComp->StepSimulation(0.02f);
			}
			const float SleepWeight = FaceComp->GetCurrentBlinkWeight();

			// Activity 0 -> still 1.0, Activity 8 -> opens & blinks
			FaceComp->SetEyeActivityLevel(8.0f, 0.05f);
			FaceComp->TriggerBlink(false);
			float PeakBlink = 0.0f;
			float MinOpen = 1.0f;
			for (int32 i = 0; i < 40; ++i)
			{
				FaceComp->StepSimulation(0.02f);
				PeakBlink = FMath::Max(PeakBlink, FaceComp->GetCurrentBlinkWeight());
				MinOpen = FMath::Min(MinOpen, FaceComp->GetCurrentBlinkWeight());
			}

			// SpeakText RU + EN
			FaceComp->SpeakText(TEXT("Привет, мир! Hello!"), 0.8f);
			const bool bStartedSpeaking = FaceComp->IsSpeaking();
			for (int32 i = 0; i < 60; ++i)
			{
				FaceComp->StepSimulation(0.02f);
			}
			const bool bFinishedSpeaking = !FaceComp->IsSpeaking();

			if (!bFoundSleep || SleepWeight < 0.98f || PeakBlink < 0.85f || MinOpen > 0.15f || !bStartedSpeaking || !bFinishedSpeaking)
			{
				UE_LOG(LogIsrionFaceEditor, Error, TEXT("[FAIL] Component sim: Sleep=%.2f, PeakBlink=%.2f, MinOpen=%.2f, SpeakStart=%d, SpeakEnd=%d"),
					SleepWeight, PeakBlink, MinOpen, bStartedSpeaking ? 1 : 0, bFinishedSpeaking ? 1 : 0);
				FailCount++;
			}
			else
			{
				UE_LOG(LogIsrionFaceEditor, Display, TEXT("[PASS] Component sim: Sleep=%.2f, TriggerBlink peak=%.2f -> open=%.2f, SpeakText lifecycle OK."),
					SleepWeight, PeakBlink, MinOpen);
			}
		}

		// Test 5: JSON Backup & Restore round-trip (Global Settings + Character Backup)
		{
			FString GlobalMsg;
			const bool bSavedGlobal = UIsrionFaceAssetFactory::SaveGlobalSettingsBackup(&GlobalMsg);
			const bool bHasGlobal = UIsrionFaceAssetFactory::HasGlobalSettingsBackup();

			USkeletalMesh* SofiaMesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/FaceAnimTest/SKM_Sofia_VarC_Polished.SKM_Sofia_VarC_Polished"));
			bool bCharRoundTripOk = true;
			if (SofiaMesh)
			{
				FIsrionFaceCharacterBackupData SaveData;
				SaveData.DefaultEyePresetName = TEXT("Tired");
				SaveData.DefaultEyeActivityLevel = 3.5f;
				SaveData.CharacterBlinkFrequencyMultiplier = 1.35f;
				SaveData.MaterialSettings.LashAlphaClip = 0.28f;
				SaveData.MaterialSettings.TeethAmbientFill = 0.11f;
				SaveData.LipSyncSettings.SpeedMultiplier = 1.25f;

				FString CharSaveMsg, CharLoadMsg;
				const bool bSavedChar = UIsrionFaceAssetFactory::SaveCharacterBackup(SofiaMesh, SaveData, &CharSaveMsg);
				FIsrionFaceCharacterBackupData LoadData;
				const bool bLoadedChar = UIsrionFaceAssetFactory::LoadCharacterBackup(SofiaMesh, LoadData, &CharLoadMsg);

				bCharRoundTripOk =
					bSavedChar && bLoadedChar &&
					LoadData.DefaultEyePresetName == TEXT("Tired") &&
					FMath::IsNearlyEqual(LoadData.DefaultEyeActivityLevel, 3.5f, 0.01f) &&
					FMath::IsNearlyEqual(LoadData.CharacterBlinkFrequencyMultiplier, 1.35f, 0.01f) &&
					FMath::IsNearlyEqual(LoadData.MaterialSettings.LashAlphaClip, 0.28f, 0.01f) &&
					FMath::IsNearlyEqual(LoadData.LipSyncSettings.SpeedMultiplier, 1.25f, 0.01f);

				// Пересохранить с чистыми дефолтами (Normal), чтобы в Saved/IsrionFace лежал актуальный рабочий бэкап Софии
				FIsrionFaceCharacterBackupData CleanSofia;
				CleanSofia.DefaultEyePresetName = TEXT("Normal");
				UIsrionFaceAssetFactory::SaveCharacterBackup(SofiaMesh, CleanSofia);

				// Проверить авто-бэкап исходных слотов материалов и генерацию AI-промпта
				FString OrigMsg;
				const bool bOrigBackedUp = UIsrionFaceAssetFactory::BackupOriginalMeshMaterials(SofiaMesh, false, &OrigMsg)
					&& UIsrionFaceAssetFactory::HasOriginalMeshMaterialsBackup(SofiaMesh);
				const FString AiPrompt = UIsrionFaceAssetFactory::BuildAiPromptForMesh(SofiaMesh);
				if (!bOrigBackedUp || !AiPrompt.Contains(TEXT("IsrionFaceRigSkill")))
				{
					bCharRoundTripOk = false;
				}
			}

			if (!bSavedGlobal || !bHasGlobal || !bCharRoundTripOk)
			{
				UE_LOG(LogIsrionFaceEditor, Error, TEXT("[FAIL] JSON Backup round-trip failed (SavedGlobal=%d, HasGlobal=%d, CharRoundTrip=%d)"),
					bSavedGlobal ? 1 : 0, bHasGlobal ? 1 : 0, bCharRoundTripOk ? 1 : 0);
				FailCount++;
			}
			else
			{
				UE_LOG(LogIsrionFaceEditor, Display, TEXT("[PASS] JSON Backup/Restore round-trip OK (%s)"),
					*UIsrionFaceAssetFactory::GetBackupRootDirectory());
			}
		}
	}

	UE_LOG(LogIsrionFaceEditor, Display, TEXT("=== [IsrionFaceInspect] Finished with %d failures ==="), FailCount);
	return FailCount == 0 ? 0 : 1;
}
