// Copyright (c) 2026 Isrion Team. All Rights Reserved.

#include "IsrionFaceEditorModule.h"
#include "SIsrionFacePanel.h"
#include "IsrionFaceProfileAsset.h"
#include "ContentBrowserModule.h"
#include "ContentBrowserDelegates.h"
#include "Editor.h"
#include "ISkeletalMeshEditorModule.h"
#include "ISkeletalMeshEditor.h"
#include "IPersonaToolkit.h"
#include "Animation/DebugSkelMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Widgets/Docking/SDockTab.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"
#include "Styling/AppStyle.h"
#include "HAL/IConsoleManager.h"

#define LOCTEXT_NAMESPACE "FIsrionFaceEditorModule"

DEFINE_LOG_CATEGORY(LogIsrionFaceEditor);

const FName FIsrionFaceEditorModule::FaceTabName(TEXT("IsrionFaceTab"));

void FIsrionFaceEditorModule::StartupModule()
{
	FGlobalTabmanager::Get()->RegisterNomadTabSpawner(
		FaceTabName,
		FOnSpawnTab::CreateRaw(this, &FIsrionFaceEditorModule::SpawnFaceTab))
		.SetDisplayName(LOCTEXT("FaceTabTitle", "Isrion Face"))
		.SetTooltipText(LOCTEXT("FaceTabTip", "Настройка материалов лица (ресницы, зубы, полость рта), профилей глаз и липсинка персонажей"))
		.SetGroup(WorkspaceMenu::GetMenuStructure().GetToolsCategory())
		.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.MorphTarget"));

	RegisterToolbarExtensions();
	RegisterContentBrowserExtensions();

	// Консольная команда-мост: IsrionFace.OpenPanel <SKMOrProfilePath>
	OpenPanelConsoleCmd = IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("IsrionFace.OpenPanel"),
		TEXT("Open Isrion Face panel with optional SkeletalMesh or IsrionFaceProfileAsset path."),
		FConsoleCommandWithArgsDelegate::CreateLambda([this](const TArray<FString>& Args)
		{
			USkeletalMesh* Mesh = nullptr;
			UIsrionFaceProfileAsset* Profile = nullptr;
			if (Args.Num() >= 1 && !Args[0].IsEmpty())
			{
				UObject* Obj = StaticLoadObject(UObject::StaticClass(), nullptr, *Args[0]);
				Mesh = Cast<USkeletalMesh>(Obj);
				Profile = Cast<UIsrionFaceProfileAsset>(Obj);
			}
			OpenFacePanelForContext(Mesh, nullptr, Profile);
		}),
		ECVF_Default);

	UE_LOG(LogIsrionFaceEditor, Log, TEXT("[IsrionFaceEditor] Editor Module Started"));
}

void FIsrionFaceEditorModule::ShutdownModule()
{
	if (OpenPanelConsoleCmd)
	{
		IConsoleManager::Get().UnregisterConsoleObject(OpenPanelConsoleCmd);
		OpenPanelConsoleCmd = nullptr;
	}

	UnregisterToolbarExtensions();

	if (FModuleManager::Get().IsModuleLoaded("ContentBrowser"))
	{
		FContentBrowserModule& ContentBrowserModule = FModuleManager::GetModuleChecked<FContentBrowserModule>("ContentBrowser");
		ContentBrowserModule.GetAllAssetViewContextMenuExtenders().RemoveAll([this](const FContentBrowserMenuExtender_SelectedAssets& Delegate)
		{
			return Delegate.GetHandle() == ContentBrowserExtenderHandle;
		});
	}

	if (FSlateApplication::IsInitialized())
	{
		FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(FaceTabName);
	}
}

TSharedRef<SDockTab> FIsrionFaceEditorModule::SpawnFaceTab(const FSpawnTabArgs& SpawnTabArgs)
{
	TSharedRef<SIsrionFacePanel> Panel = SNew(SIsrionFacePanel);
	ActivePanel = Panel;
	return SNew(SDockTab)
		.TabRole(ETabRole::NomadTab)
		[
			Panel
		];
}

void FIsrionFaceEditorModule::OpenFacePanelForContext(USkeletalMesh* InMesh, USkeletalMeshComponent* InPreviewComp, UIsrionFaceProfileAsset* InProfile)
{
	FGlobalTabmanager::Get()->TryInvokeTab(FaceTabName);
	if (TSharedPtr<SIsrionFacePanel> Panel = ActivePanel.Pin())
	{
		Panel->SetTargetContext(InMesh, InPreviewComp, InProfile);
	}
}

void FIsrionFaceEditorModule::RegisterToolbarExtensions()
{
	if (FModuleManager::Get().IsModuleLoaded("SkeletalMeshEditor") || FModuleManager::Get().LoadModule("SkeletalMeshEditor"))
	{
		ISkeletalMeshEditorModule& SkelEditorMod = FModuleManager::GetModuleChecked<ISkeletalMeshEditorModule>("SkeletalMeshEditor");
		ISkeletalMeshEditorModule::FSkeletalMeshEditorToolbarExtender ExtenderDelegate =
			ISkeletalMeshEditorModule::FSkeletalMeshEditorToolbarExtender::CreateLambda(
				[this](const TSharedRef<FUICommandList> CommandList, TSharedRef<ISkeletalMeshEditor> SkelEditor)
				{
					TSharedRef<FExtender> Extender = MakeShared<FExtender>();
					Extender->AddToolBarExtension(
						"Asset",
						EExtensionHook::After,
						CommandList,
						FToolBarExtensionDelegate::CreateLambda([this, WeakEditor = TWeakPtr<ISkeletalMeshEditor>(SkelEditor)](FToolBarBuilder& ToolbarBuilder)
						{
							ToolbarBuilder.AddToolBarButton(
								FUIAction(FExecuteAction::CreateLambda([this, WeakEditor]()
								{
									TSharedPtr<ISkeletalMeshEditor> Ed = WeakEditor.Pin();
									if (!Ed.IsValid()) { return; }
									TSharedRef<IPersonaToolkit> PT = Ed->GetPersonaToolkit();
									USkeletalMesh* SKM = PT->GetMesh();
									UDebugSkelMeshComponent* PreviewComp = PT->GetPreviewMeshComponent();
									OpenFacePanelForContext(SKM, PreviewComp, nullptr);
								})),
								NAME_None,
								LOCTEXT("SkelFaceBtn", "Isrion Face"),
								LOCTEXT("SkelFaceTip", "Открыть панель Isrion Face для настройки материалов лица, пресетов глаз и липсинка"),
								FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.MorphTarget")
							);
						})
					);
					return Extender;
				}
			);
		SkelMeshToolbarExtenderHandle = ExtenderDelegate.GetHandle();
		SkelEditorMod.GetAllSkeletalMeshEditorToolbarExtenders().Add(ExtenderDelegate);
	}
}

void FIsrionFaceEditorModule::UnregisterToolbarExtensions()
{
	if (FModuleManager::Get().IsModuleLoaded("SkeletalMeshEditor") && SkelMeshToolbarExtenderHandle.IsValid())
	{
		ISkeletalMeshEditorModule& SkelEditorMod = FModuleManager::GetModuleChecked<ISkeletalMeshEditorModule>("SkeletalMeshEditor");
		SkelEditorMod.GetAllSkeletalMeshEditorToolbarExtenders().RemoveAll([this](const ISkeletalMeshEditorModule::FSkeletalMeshEditorToolbarExtender& D)
		{
			return D.GetHandle() == SkelMeshToolbarExtenderHandle;
		});
		SkelMeshToolbarExtenderHandle.Reset();
	}
}

void FIsrionFaceEditorModule::RegisterContentBrowserExtensions()
{
	if (!FModuleManager::Get().IsModuleLoaded("ContentBrowser"))
	{
		return;
	}

	FContentBrowserModule& ContentBrowserModule = FModuleManager::GetModuleChecked<FContentBrowserModule>("ContentBrowser");
	FContentBrowserMenuExtender_SelectedAssets Extender = FContentBrowserMenuExtender_SelectedAssets::CreateLambda(
		[this](const TArray<FAssetData>& SelectedAssets)
		{
			TSharedRef<FExtender> MenuExtender = MakeShared<FExtender>();
			if (SelectedAssets.Num() == 1)
			{
				const FTopLevelAssetPath AssetClass = SelectedAssets[0].AssetClassPath;
				if (AssetClass == USkeletalMesh::StaticClass()->GetClassPathName() ||
					AssetClass == UIsrionFaceProfileAsset::StaticClass()->GetClassPathName())
				{
					const FAssetData TargetAD = SelectedAssets[0];
					MenuExtender->AddMenuExtension(
						"GetAssetActions",
						EExtensionHook::After,
						nullptr,
						FMenuExtensionDelegate::CreateLambda([this, TargetAD](FMenuBuilder& MenuBuilder)
						{
							MenuBuilder.AddMenuEntry(
								LOCTEXT("CB_SetupIsrionFace", "Настроить лицо и материалы (Isrion Face)..."),
								LOCTEXT("CB_SetupIsrionFaceTip", "Открыть персонажа или профиль в панели Isrion Face"),
								FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.MorphTarget"),
								FUIAction(FExecuteAction::CreateLambda([this, TargetAD]()
								{
									if (UObject* Asset = TargetAD.GetAsset())
									{
										if (USkeletalMesh* SKM = Cast<USkeletalMesh>(Asset))
										{
											OpenFacePanelForContext(SKM, nullptr, nullptr);
										}
										else if (UIsrionFaceProfileAsset* Prof = Cast<UIsrionFaceProfileAsset>(Asset))
										{
											OpenFacePanelForContext(Prof->TargetSkeletalMesh.LoadSynchronous(), nullptr, Prof);
										}
									}
								}))
							);
						})
					);
				}
			}
			return MenuExtender;
		}
	);

	ContentBrowserExtenderHandle = Extender.GetHandle();
	ContentBrowserModule.GetAllAssetViewContextMenuExtenders().Add(Extender);
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FIsrionFaceEditorModule, IsrionFaceEditor)
