// Copyright (c) 2026 Isrion Team. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

DECLARE_LOG_CATEGORY_EXTERN(LogIsrionFaceEditor, Log, All);

class SDockTab;
class FSpawnTabArgs;
class SIsrionFacePanel;
class USkeletalMesh;
class USkeletalMeshComponent;
class UIsrionFaceProfileAsset;
class IConsoleObject;

class ISRIONFACEEDITOR_API FIsrionFaceEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	static const FName FaceTabName;

	/** Открыть панель Isrion Face для указанного SkeletalMesh и/или профиля и опционального PreviewComponent. */
	void OpenFacePanelForContext(USkeletalMesh* InMesh, USkeletalMeshComponent* InPreviewComp = nullptr, UIsrionFaceProfileAsset* InProfile = nullptr);

private:
	TSharedRef<SDockTab> SpawnFaceTab(const FSpawnTabArgs& SpawnTabArgs);
	void RegisterToolbarExtensions();
	void UnregisterToolbarExtensions();
	void RegisterContentBrowserExtensions();

	TWeakPtr<SIsrionFacePanel> ActivePanel;
	FDelegateHandle SkelMeshToolbarExtenderHandle;
	FDelegateHandle ContentBrowserExtenderHandle;
	IConsoleObject* OpenPanelConsoleCmd = nullptr;
};
