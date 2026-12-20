// Copyright (c) 2026 Isrion Team. All Rights Reserved.

#include "IsrionFaceModule.h"

DEFINE_LOG_CATEGORY(LogIsrionFace);

void FIsrionFaceModule::StartupModule()
{
	UE_LOG(LogIsrionFace, Log, TEXT("[IsrionFace] Runtime Module Started (v1.1.0)"));
}

void FIsrionFaceModule::ShutdownModule()
{
}

IMPLEMENT_MODULE(FIsrionFaceModule, IsrionFace)
