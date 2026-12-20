// Copyright (c) 2026 Isrion Team. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "IsrionFaceInspectCommandlet.generated.h"

/**
 * Командлет сборки мастер-материалов, настройки меша и автотестов плагина IsrionFace.
 * Пример:
 *   UnrealEditor-Cmd.exe KingdomOfIsrion.uproject -run=IsrionFaceInspect
 *     -BuildMasterAssets
 *     -SetupMesh=/Game/FaceAnimTest/SKM_Sofia_VarC_Polished.SKM_Sofia_VarC_Polished
 *     -RunTests
 */
UCLASS()
class ISRIONFACEEDITOR_API UIsrionFaceInspectCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UIsrionFaceInspectCommandlet();
	virtual int32 Main(const FString& Params) override;
};
