// Copyright (c) 2026 Isrion Team. All Rights Reserved.

#include "IsrionFaceAssetFactory.h"
#include "IsrionFaceEditorModule.h"
#include "IsrionFaceProfileAsset.h"
#include "IsrionFaceSettings.h"

#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionSubtract.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionSaturate.h"
#include "MaterialEditingLibrary.h"
#include "Factories/MaterialFactoryNew.h"
#include "Factories/MaterialInstanceConstantFactoryNew.h"

#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Interfaces/IPluginManager.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformMisc.h"
#include "Engine/Engine.h"
#include "JsonObjectConverter.h"
#include "Misc/Crc.h"

namespace
{
	FString CleanMeshBaseName(const FString& RawName)
	{
		FString Name = RawName;
		if (Name.StartsWith(TEXT("SKM_")))
		{
			Name.RightChopInline(4);
		}
		else if (Name.StartsWith(TEXT("SK_")))
		{
			Name.RightChopInline(3);
		}
		return Name.IsEmpty() ? TEXT("Character") : Name;
	}

	UTexture2D* ImportPluginTexture(const FString& SourcePngPath, const FString& PackagePath, const FString& AssetName, bool bIsMask, bool bForceRebuild, FString& OutLog)
	{
		const FString FullObjectPath = PackagePath + TEXT(".") + AssetName;
		if (!bForceRebuild)
		{
			if (UTexture2D* Existing = LoadObject<UTexture2D>(nullptr, *FullObjectPath))
			{
				return Existing;
			}
		}

		TArray<uint8> FileData;
		if (!FFileHelper::LoadFileToArray(FileData, *SourcePngPath))
		{
			OutLog += FString::Printf(TEXT("  [WARN] Source PNG not found: %s\n"), *SourcePngPath);
			return LoadObject<UTexture2D>(nullptr, *FullObjectPath);
		}

		IImageWrapperModule& ImageWrapperModule = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		TSharedPtr<IImageWrapper> ImageWrapper = ImageWrapperModule.CreateImageWrapper(EImageFormat::PNG);
		if (!ImageWrapper.IsValid() || !ImageWrapper->SetCompressed(FileData.GetData(), FileData.Num()))
		{
			OutLog += FString::Printf(TEXT("  [ERR] Failed to decode PNG: %s\n"), *SourcePngPath);
			return nullptr;
		}

		TArray<uint8> RawBGRA;
		if (!ImageWrapper->GetRaw(ERGBFormat::BGRA, 8, RawBGRA))
		{
			OutLog += FString::Printf(TEXT("  [ERR] Failed to extract BGRA from PNG: %s\n"), *SourcePngPath);
			return nullptr;
		}

		const int32 Width = ImageWrapper->GetWidth();
		const int32 Height = ImageWrapper->GetHeight();

		UPackage* Pkg = CreatePackage(*PackagePath);
		if (!Pkg)
		{
			return nullptr;
		}
		Pkg->FullyLoad();

		UTexture2D* Tex = FindObject<UTexture2D>(Pkg, *AssetName);
		const bool bCreatedNew = (Tex == nullptr);
		if (!Tex)
		{
			Tex = NewObject<UTexture2D>(Pkg, *AssetName, RF_Public | RF_Standalone);
		}

		Tex->Modify();
		Tex->Source.Init(Width, Height, 1, 1, TSF_BGRA8, RawBGRA.GetData());
		Tex->SRGB = !bIsMask;
		Tex->CompressionSettings = bIsMask ? TC_Masks : TC_Default;
		Tex->MipGenSettings = TMGS_FromTextureGroup;
		Tex->AddressX = TA_Clamp;
		Tex->AddressY = TA_Clamp;
		Tex->UpdateResource();
		Tex->PostEditChange();

		if (bCreatedNew)
		{
			FAssetRegistryModule::AssetCreated(Tex);
		}
		Pkg->MarkPackageDirty();

		FString SaveErr;
		if (!UIsrionFaceAssetFactory::SaveAssetPackage(Tex, &SaveErr))
		{
			OutLog += FString::Printf(TEXT("  [WARN] Save failed for %s: %s\n"), *PackagePath, *SaveErr);
		}
		else
		{
			OutLog += FString::Printf(TEXT("  [OK] Texture %s (%dx%d, Mask=%d)\n"), *PackagePath, Width, Height, bIsMask ? 1 : 0);
		}
		return Tex;
	}

	UMaterial* CreateOrPrepareMasterMaterial(const FString& PackagePath, const FString& AssetName, bool bForceRebuild, bool& bOutShouldBuild)
	{
		bOutShouldBuild = false;
		const FString FullObjectPath = PackagePath + TEXT(".") + AssetName;
		if (!bForceRebuild)
		{
			if (UMaterial* Existing = LoadObject<UMaterial>(nullptr, *FullObjectPath))
			{
				return Existing;
			}
		}

		UPackage* Pkg = CreatePackage(*PackagePath);
		if (!Pkg)
		{
			return nullptr;
		}
		Pkg->FullyLoad();

		UMaterial* Mat = FindObject<UMaterial>(Pkg, *AssetName);
		if (!Mat)
		{
			UMaterialFactoryNew* Factory = NewObject<UMaterialFactoryNew>();
			Mat = Cast<UMaterial>(Factory->FactoryCreateNew(UMaterial::StaticClass(), Pkg, *AssetName, RF_Public | RF_Standalone, nullptr, GWarn));
			if (Mat)
			{
				FAssetRegistryModule::AssetCreated(Mat);
			}
		}

		if (Mat)
		{
			bOutShouldBuild = true;
		}
		return Mat;
	}

	void FinalizeAndSaveMasterMaterial(UMaterial* Mat, const FString& PackagePath, FString& OutLog)
	{
		if (!Mat)
		{
			return;
		}
		bool bNeedsRecompile = false;
		Mat->SetMaterialUsage(bNeedsRecompile, MATUSAGE_SkeletalMesh);
		Mat->SetMaterialUsage(bNeedsRecompile, MATUSAGE_MorphTargets);
		Mat->TwoSided = true;
		Mat->PostEditChange();
		UMaterialEditingLibrary::RecompileMaterial(Mat);
		Mat->MarkPackageDirty();

		FString SaveErr;
		if (UIsrionFaceAssetFactory::SaveAssetPackage(Mat, &SaveErr))
		{
			OutLog += FString::Printf(TEXT("  [OK] Master Material %s\n"), *PackagePath);
		}
		else
		{
			OutLog += FString::Printf(TEXT("  [WARN] Master Material save failed %s: %s\n"), *PackagePath, *SaveErr);
		}
	}

	UMaterialInstanceConstant* CreateOrUpdateMIC(
		const FString& PackagePath,
		const FString& AssetName,
		UMaterialInterface* ParentMat,
		const TMap<FName, float>& ScalarParams,
		const TMap<FName, FLinearColor>& VectorParams,
		bool bSave,
		FString& OutLog)
	{
		if (!ParentMat)
		{
			return nullptr;
		}

		UPackage* Pkg = CreatePackage(*PackagePath);
		if (!Pkg)
		{
			return nullptr;
		}
		Pkg->FullyLoad();

		UMaterialInstanceConstant* MIC = FindObject<UMaterialInstanceConstant>(Pkg, *AssetName);
		if (!MIC)
		{
			MIC = LoadObject<UMaterialInstanceConstant>(nullptr, *(PackagePath + TEXT(".") + AssetName));
		}

		const bool bCreatedNew = (MIC == nullptr);
		if (!MIC)
		{
			UMaterialInstanceConstantFactoryNew* Factory = NewObject<UMaterialInstanceConstantFactoryNew>();
			Factory->InitialParent = ParentMat;
			MIC = Cast<UMaterialInstanceConstant>(
				Factory->FactoryCreateNew(UMaterialInstanceConstant::StaticClass(), Pkg, *AssetName, RF_Public | RF_Standalone, nullptr, GWarn));
		}

		if (!MIC)
		{
			return nullptr;
		}

		MIC->Modify();
		UMaterialEditingLibrary::SetMaterialInstanceParent(MIC, ParentMat);
		for (const auto& Pair : ScalarParams)
		{
			UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(MIC, Pair.Key, Pair.Value);
		}
		for (const auto& Pair : VectorParams)
		{
			UMaterialEditingLibrary::SetMaterialInstanceVectorParameterValue(MIC, Pair.Key, Pair.Value);
		}
		UMaterialEditingLibrary::UpdateMaterialInstance(MIC);
		MIC->PostEditChange();

		if (bCreatedNew)
		{
			FAssetRegistryModule::AssetCreated(MIC);
		}
		MIC->MarkPackageDirty();

		if (bSave)
		{
			FString SaveErr;
			if (!UIsrionFaceAssetFactory::SaveAssetPackage(MIC, &SaveErr))
			{
				OutLog += FString::Printf(TEXT("  [WARN] Failed to save %s: %s\n"), *PackagePath, *SaveErr);
			}
		}
		return MIC;
	}

	int32 FindMatchingFaceSlotIndex(const TArray<FSkeletalMaterial>& Mats, const TArray<FString>& Keywords)
	{
		for (int32 i = 0; i < Mats.Num(); ++i)
		{
			const FString SlotStr = Mats[i].MaterialSlotName.ToString();
			const FString ImpStr  = Mats[i].ImportedMaterialSlotName.ToString();
			for (const FString& Key : Keywords)
			{
				if (SlotStr.Contains(Key, ESearchCase::IgnoreCase) || ImpStr.Contains(Key, ESearchCase::IgnoreCase))
				{
					return i;
				}
			}
		}
		return INDEX_NONE;
	}
}

bool UIsrionFaceAssetFactory::SaveAssetPackage(UObject* Asset, FString* OutError)
{
	if (!Asset)
	{
		if (OutError) { *OutError = TEXT("Asset is null"); }
		return false;
	}

	UPackage* Pkg = Asset->GetOutermost();
	if (!Pkg)
	{
		if (OutError) { *OutError = TEXT("Package is null"); }
		return false;
	}

	FString PackageFileName;
	if (!FPackageName::TryConvertLongPackageNameToFilename(Pkg->GetName(), PackageFileName, FPackageName::GetAssetPackageExtension()))
	{
		if (OutError) { *OutError = FString::Printf(TEXT("Cannot resolve filename for %s"), *Pkg->GetName()); }
		return false;
	}

	IFileManager::Get().MakeDirectory(*FPaths::GetPath(PackageFileName), true);

	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	SaveArgs.Error = GError;
	SaveArgs.SaveFlags = SAVE_NoError;

	const bool bSaved = UPackage::SavePackage(Pkg, Asset, *PackageFileName, SaveArgs);
	if (!bSaved && OutError)
	{
		*OutError = FString::Printf(TEXT("UPackage::SavePackage returned false for %s"), *PackageFileName);
	}
	return bSaved;
}

bool UIsrionFaceAssetFactory::EnsurePluginMasterAssets(bool bForceRebuild, FString* OutReport)
{
	FString Report;
	TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("IsrionFace"));
	if (!Plugin.IsValid())
	{
		Report = TEXT("[ERR] Plugin 'IsrionFace' not found in IPluginManager.");
		if (OutReport) { *OutReport = Report; }
		UE_LOG(LogIsrionFaceEditor, Error, TEXT("%s"), *Report);
		return false;
	}

	const FString SrcTexDir = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Resources"), TEXT("SourceTextures"));

	// 1. Импортировать 3 встроенные текстуры в /IsrionFace/Textures/
	UTexture2D* TexLashBC = ImportPluginTexture(
		FPaths::Combine(SrcTexDir, TEXT("T_IsrionFace_Eyelashes_BC.png")),
		TEXT("/IsrionFace/Textures/T_IsrionFace_Eyelashes_BC"),
		TEXT("T_IsrionFace_Eyelashes_BC"),
		false, bForceRebuild, Report);

	UTexture2D* TexLashAlpha = ImportPluginTexture(
		FPaths::Combine(SrcTexDir, TEXT("T_IsrionFace_Eyelashes_Alpha.png")),
		TEXT("/IsrionFace/Textures/T_IsrionFace_Eyelashes_Alpha"),
		TEXT("T_IsrionFace_Eyelashes_Alpha"),
		true, bForceRebuild, Report);

	UTexture2D* TexTeethBC = ImportPluginTexture(
		FPaths::Combine(SrcTexDir, TEXT("T_IsrionFace_Teeth_BC.png")),
		TEXT("/IsrionFace/Textures/T_IsrionFace_Teeth_BC"),
		TEXT("T_IsrionFace_Teeth_BC"),
		false, bForceRebuild, Report);

	bool bAllOk = true;

	// 2. Мастер-материал ресниц: M_IsrionFace_Eyelashes
	{
		bool bBuild = false;
		const FString PkgPath = TEXT("/IsrionFace/Materials/M_IsrionFace_Eyelashes");
		UMaterial* Mat = CreateOrPrepareMasterMaterial(PkgPath, TEXT("M_IsrionFace_Eyelashes"), bForceRebuild, bBuild);
		if (Mat && bBuild)
		{
			Mat->PreEditChange(nullptr);
			UMaterialEditingLibrary::DeleteAllMaterialExpressions(Mat);
			Mat->BlendMode = BLEND_Masked;
			Mat->OpacityMaskClipValue = 0.50f;

			auto* SampleBC = Cast<UMaterialExpressionTextureSampleParameter2D>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -600, -200));
			SampleBC->ParameterName = TEXT("LashBaseColor");
			SampleBC->Texture = TexLashBC;
			SampleBC->SamplerType = SAMPLERTYPE_Color;

			auto* Tint = Cast<UMaterialExpressionVectorParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionVectorParameter::StaticClass(), -600, 40));
			Tint->ParameterName = TEXT("LashTint");
			Tint->DefaultValue = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);

			auto* MulColor = Cast<UMaterialExpressionMultiply>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -260, -120));
			MulColor->A.Connect(0, SampleBC);
			MulColor->B.Connect(0, Tint);
			UMaterialEditingLibrary::ConnectMaterialProperty(MulColor, TEXT(""), MP_BaseColor);

			auto* SampleAlpha = Cast<UMaterialExpressionTextureSampleParameter2D>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -680, 260));
			SampleAlpha->ParameterName = TEXT("LashAlpha");
			SampleAlpha->Texture = TexLashAlpha;
			SampleAlpha->SamplerType = SAMPLERTYPE_Masks;

			auto* ClipParam = Cast<UMaterialExpressionScalarParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionScalarParameter::StaticClass(), -680, 500));
			ClipParam->ParameterName = TEXT("LashAlphaClip");
			ClipParam->DefaultValue = 0.22f;

			auto* SubClip = Cast<UMaterialExpressionSubtract>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionSubtract::StaticClass(), -420, 320));
			SubClip->A.Connect(1, SampleAlpha); // R channel
			SubClip->B.Connect(0, ClipParam);

			auto* AddHalf = Cast<UMaterialExpressionAdd>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionAdd::StaticClass(), -260, 320));
			AddHalf->A.Connect(0, SubClip);
			AddHalf->ConstB = 0.50f;

			auto* SatMask = Cast<UMaterialExpressionSaturate>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionSaturate::StaticClass(), -120, 320));
			SatMask->Input.Connect(0, AddHalf);
			UMaterialEditingLibrary::ConnectMaterialProperty(SatMask, TEXT(""), MP_OpacityMask);

			auto* Rough = Cast<UMaterialExpressionScalarParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionScalarParameter::StaticClass(), -260, 60));
			Rough->ParameterName = TEXT("LashRoughness");
			Rough->DefaultValue = 0.65f;
			UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);

			auto* Spec = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -260, 140));
			Spec->R = 0.15f;
			UMaterialEditingLibrary::ConnectMaterialProperty(Spec, TEXT(""), MP_Specular);

			FinalizeAndSaveMasterMaterial(Mat, PkgPath, Report);
		}
		else if (!Mat)
		{
			bAllOk = false;
		}
	}

	// 3. Мастер-материал зубов и дёсен: M_IsrionFace_Teeth
	{
		bool bBuild = false;
		const FString PkgPath = TEXT("/IsrionFace/Materials/M_IsrionFace_Teeth");
		UMaterial* Mat = CreateOrPrepareMasterMaterial(PkgPath, TEXT("M_IsrionFace_Teeth"), bForceRebuild, bBuild);
		if (Mat && bBuild)
		{
			Mat->PreEditChange(nullptr);
			UMaterialEditingLibrary::DeleteAllMaterialExpressions(Mat);
			Mat->BlendMode = BLEND_Opaque;

			auto* SampleBC = Cast<UMaterialExpressionTextureSampleParameter2D>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -600, -180));
			SampleBC->ParameterName = TEXT("TeethBaseColor");
			SampleBC->Texture = TexTeethBC;
			SampleBC->SamplerType = SAMPLERTYPE_Color;

			auto* Tint = Cast<UMaterialExpressionVectorParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionVectorParameter::StaticClass(), -600, 60));
			Tint->ParameterName = TEXT("TeethTint");
			Tint->DefaultValue = FLinearColor(1.0f, 0.98f, 0.95f, 1.0f);

			auto* MulColor = Cast<UMaterialExpressionMultiply>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -300, -80));
			MulColor->A.Connect(0, SampleBC);
			MulColor->B.Connect(0, Tint);
			UMaterialEditingLibrary::ConnectMaterialProperty(MulColor, TEXT(""), MP_BaseColor);

			auto* FillParam = Cast<UMaterialExpressionScalarParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionScalarParameter::StaticClass(), -340, 120));
			FillParam->ParameterName = TEXT("TeethAmbientFill");
			FillParam->DefaultValue = 0.08f;

			auto* MulEmissive = Cast<UMaterialExpressionMultiply>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -140, 80));
			MulEmissive->A.Connect(0, MulColor);
			MulEmissive->B.Connect(0, FillParam);
			UMaterialEditingLibrary::ConnectMaterialProperty(MulEmissive, TEXT(""), MP_EmissiveColor);

			auto* Rough = Cast<UMaterialExpressionScalarParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionScalarParameter::StaticClass(), -260, 240));
			Rough->ParameterName = TEXT("TeethRoughness");
			Rough->DefaultValue = 0.22f;
			UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);

			auto* Spec = Cast<UMaterialExpressionScalarParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionScalarParameter::StaticClass(), -260, 320));
			Spec->ParameterName = TEXT("TeethSpecular");
			Spec->DefaultValue = 0.55f;
			UMaterialEditingLibrary::ConnectMaterialProperty(Spec, TEXT(""), MP_Specular);

			FinalizeAndSaveMasterMaterial(Mat, PkgPath, Report);
		}
		else if (!Mat)
		{
			bAllOk = false;
		}
	}

	// 4. Простые параметризованные мастер-материалы: MouthInterior, InnerLip, Tongue
	auto BuildSolidMaster = [&](const FString& AssetName, FName ColorParamName, const FLinearColor& DefColor, float DefRough, float DefSpec)
	{
		bool bBuild = false;
		const FString PkgPath = TEXT("/IsrionFace/Materials/") + AssetName;
		UMaterial* Mat = CreateOrPrepareMasterMaterial(PkgPath, AssetName, bForceRebuild, bBuild);
		if (Mat && bBuild)
		{
			Mat->PreEditChange(nullptr);
			UMaterialEditingLibrary::DeleteAllMaterialExpressions(Mat);
			Mat->BlendMode = BLEND_Opaque;

			auto* ColorParam = Cast<UMaterialExpressionVectorParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionVectorParameter::StaticClass(), -340, -100));
			ColorParam->ParameterName = ColorParamName;
			ColorParam->DefaultValue = DefColor;
			UMaterialEditingLibrary::ConnectMaterialProperty(ColorParam, TEXT(""), MP_BaseColor);

			auto* Rough = Cast<UMaterialExpressionScalarParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionScalarParameter::StaticClass(), -340, 120));
			Rough->ParameterName = TEXT("Roughness");
			Rough->DefaultValue = DefRough;
			UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);

			auto* Spec = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -340, 220));
			Spec->R = DefSpec;
			UMaterialEditingLibrary::ConnectMaterialProperty(Spec, TEXT(""), MP_Specular);

			FinalizeAndSaveMasterMaterial(Mat, PkgPath, Report);
		}
		else if (!Mat)
		{
			bAllOk = false;
		}
	};

	BuildSolidMaster(TEXT("M_IsrionFace_MouthInterior"), TEXT("MouthInteriorColor"), FLinearColor(0.015f, 0.003f, 0.004f, 1.0f), 0.95f, 0.02f);
	BuildSolidMaster(TEXT("M_IsrionFace_InnerLip"),      TEXT("InnerLipColor"),      FLinearColor(0.140f, 0.040f, 0.045f, 1.0f), 0.42f, 0.35f);
	BuildSolidMaster(TEXT("M_IsrionFace_Tongue"),        TEXT("TongueColor"),        FLinearColor(0.220f, 0.052f, 0.058f, 1.0f), 0.45f, 0.30f);

	if (OutReport)
	{
		*OutReport = Report;
	}
	UE_LOG(LogIsrionFaceEditor, Log, TEXT("[IsrionFace] EnsurePluginMasterAssets done (Ok=%d):\n%s"), bAllOk ? 1 : 0, *Report);
	return bAllOk;
}

bool UIsrionFaceAssetFactory::ApplyFaceMaterialsToMesh(
	USkeletalMesh* Mesh,
	const FIsrionFaceMaterialSettings& MatSettings,
	UIsrionFaceProfileAsset* OptionalProfile,
	bool bSaveAssets,
	FString* OutReport)
{
	if (!Mesh)
	{
		if (OutReport) { *OutReport = TEXT("Не выбран SkeletalMesh."); }
		return false;
	}

	FString MasterReport;
	EnsurePluginMasterAssets(false, &MasterReport);

	const UIsrionFaceSettings* Settings = UIsrionFaceSettings::Get();
	if (!Settings)
	{
		return false;
	}

	UMaterialInterface* MasterLash   = Settings->DefaultEyelashesMaterial.LoadSynchronous();
	UMaterialInterface* MasterTeeth  = Settings->DefaultTeethMaterial.LoadSynchronous();
	UMaterialInterface* MasterMouth  = Settings->DefaultMouthInteriorMaterial.LoadSynchronous();
	UMaterialInterface* MasterLip    = Settings->DefaultInnerLipMaterial.LoadSynchronous();
	UMaterialInterface* MasterTongue = Settings->DefaultTongueMaterial.LoadSynchronous();

	const FString MeshDir = FPackageName::GetLongPackagePath(Mesh->GetOutermost()->GetName());
	const FString CleanName = CleanMeshBaseName(Mesh->GetName());
	const FString MatFolder = MeshDir + TEXT("/FaceMaterials");

	FString Log;

	// Создать/обновить 5 MI_* для этого персонажа
	UMaterialInstanceConstant* MILash = CreateOrUpdateMIC(
		MatFolder + TEXT("/MI_") + CleanName + TEXT("_Eyelashes"),
		TEXT("MI_") + CleanName + TEXT("_Eyelashes"),
		MasterLash,
		{ { TEXT("LashAlphaClip"), MatSettings.LashAlphaClip }, { TEXT("LashRoughness"), MatSettings.LashRoughness } },
		{ { TEXT("LashTint"), MatSettings.LashTint } },
		bSaveAssets, Log);

	UMaterialInstanceConstant* MITeeth = CreateOrUpdateMIC(
		MatFolder + TEXT("/MI_") + CleanName + TEXT("_Teeth"),
		TEXT("MI_") + CleanName + TEXT("_Teeth"),
		MasterTeeth,
		{ { TEXT("TeethAmbientFill"), MatSettings.TeethAmbientFill }, { TEXT("TeethRoughness"), MatSettings.TeethRoughness } },
		{ { TEXT("TeethTint"), MatSettings.TeethTint } },
		bSaveAssets, Log);

	UMaterialInstanceConstant* MIMouth = CreateOrUpdateMIC(
		MatFolder + TEXT("/MI_") + CleanName + TEXT("_MouthInterior"),
		TEXT("MI_") + CleanName + TEXT("_MouthInterior"),
		MasterMouth,
		{},
		{ { TEXT("MouthInteriorColor"), MatSettings.MouthInteriorColor } },
		bSaveAssets, Log);

	UMaterialInstanceConstant* MILip = CreateOrUpdateMIC(
		MatFolder + TEXT("/MI_") + CleanName + TEXT("_InnerLip"),
		TEXT("MI_") + CleanName + TEXT("_InnerLip"),
		MasterLip,
		{},
		{ { TEXT("InnerLipColor"), MatSettings.InnerLipColor } },
		bSaveAssets, Log);

	UMaterialInstanceConstant* MITongue = CreateOrUpdateMIC(
		MatFolder + TEXT("/MI_") + CleanName + TEXT("_Tongue"),
		TEXT("MI_") + CleanName + TEXT("_Tongue"),
		MasterTongue,
		{},
		{ { TEXT("TongueColor"), MatSettings.TongueColor } },
		bSaveAssets, Log);

	// Авто-бэкап исходных слотов материалов перед первым изменением (чтобы всегда можно было откатить в 1 клик)
	BackupOriginalMeshMaterials(Mesh, true);

	// Назначить в слоты SkeletalMesh
	Mesh->Modify();
	TArray<FSkeletalMaterial>& Mats = Mesh->GetMaterials();
	int32 AssignedCount = 0;

	auto AssignIfFound = [&](const TArray<FString>& Keys, UMaterialInterface* Mat, const TCHAR* Label)
	{
		const int32 Idx = FindMatchingFaceSlotIndex(Mats, Keys);
		if (Idx != INDEX_NONE && Mat)
		{
			Mats[Idx].MaterialInterface = Mat;
			AssignedCount++;
			Log += FString::Printf(TEXT("  [Slot %d] %s -> %s\n"), Idx, *Mats[Idx].MaterialSlotName.ToString(), *Mat->GetName());
		}
		else
		{
			Log += FString::Printf(TEXT("  [Skip] Слот '%s' не найден на меше\n"), Label);
		}
	};

	AssignIfFound({ TEXT("Eyelash"), TEXT("Lash") },             MILash,   TEXT("Eyelashes"));
	AssignIfFound({ TEXT("Teeth"), TEXT("Tooth") },              MITeeth,  TEXT("Teeth"));
	AssignIfFound({ TEXT("MouthInterior"), TEXT("MouthBag") },   MIMouth,  TEXT("MouthInterior"));
	AssignIfFound({ TEXT("InnerLip") },                          MILip,    TEXT("InnerLip"));
	AssignIfFound({ TEXT("Tongue") },                            MITongue, TEXT("Tongue"));

	Mesh->PostEditChange();
	Mesh->MarkPackageDirty();

	if (bSaveAssets)
	{
		FString SaveErr;
		if (!SaveAssetPackage(Mesh, &SaveErr))
		{
			Log += FString::Printf(TEXT("  [WARN] Save SKM failed: %s\n"), *SaveErr);
		}
	}

	// Обновить профиль, если передан
	if (OptionalProfile)
	{
		OptionalProfile->Modify();
		OptionalProfile->MaterialSettings = MatSettings;
		OptionalProfile->EyelashesMaterial = MILash;
		OptionalProfile->TeethMaterial = MITeeth;
		OptionalProfile->MouthInteriorMaterial = MIMouth;
		OptionalProfile->InnerLipMaterial = MILip;
		OptionalProfile->TongueMaterial = MITongue;
		OptionalProfile->TargetSkeletalMesh = Mesh;
		OptionalProfile->MarkPackageDirty();
		if (bSaveAssets)
		{
			SaveAssetPackage(OptionalProfile);
		}
	}

	const FString Summary = FString::Printf(TEXT("Назначено слотов лица: %d/5 (MI_* в %s)\n%s"), AssignedCount, *MatFolder, *Log);
	if (OutReport)
	{
		*OutReport = Summary;
	}
	UE_LOG(LogIsrionFaceEditor, Log, TEXT("[IsrionFace] ApplyFaceMaterialsToMesh(%s): %s"), *Mesh->GetName(), *Summary);
	return AssignedCount > 0;
}

UIsrionFaceProfileAsset* UIsrionFaceAssetFactory::CreateOrUpdateFaceProfile(
	USkeletalMesh* Mesh,
	UIsrionFaceProfileAsset* ExistingProfile,
	const FName& DefaultEyePreset,
	float DefaultEyeActivityLevel,
	float CharBlinkFreqMul,
	float CharBlinkSpeedMul,
	float CharBaseCloseOffset,
	const FIsrionFaceLipSyncSettings& LipSyncSettings,
	const FIsrionFaceMaterialSettings& MaterialSettings,
	bool bSaveAsset,
	FString* OutReport)
{
	UIsrionFaceProfileAsset* Profile = ExistingProfile;
	bool bCreatedNew = false;

	if (!Profile)
	{
		if (!Mesh)
		{
			if (OutReport) { *OutReport = TEXT("Выберите SkeletalMesh для создания профиля."); }
			return nullptr;
		}
		const FString MeshDir = FPackageName::GetLongPackagePath(Mesh->GetOutermost()->GetName());
		const FString CleanName = CleanMeshBaseName(Mesh->GetName());
		const FString AssetName = TEXT("DA_") + CleanName + TEXT("_FaceProfile");
		const FString PkgPath = MeshDir + TEXT("/") + AssetName;

		Profile = LoadObject<UIsrionFaceProfileAsset>(nullptr, *(PkgPath + TEXT(".") + AssetName));
		if (!Profile)
		{
			UPackage* Pkg = CreatePackage(*PkgPath);
			if (!Pkg)
			{
				return nullptr;
			}
			Pkg->FullyLoad();
			Profile = NewObject<UIsrionFaceProfileAsset>(Pkg, *AssetName, RF_Public | RF_Standalone);
			bCreatedNew = (Profile != nullptr);
		}
	}

	if (!Profile)
	{
		return nullptr;
	}

	Profile->Modify();
	Profile->DefaultEyePresetName = DefaultEyePreset;
	Profile->DefaultEyeActivityLevel = DefaultEyeActivityLevel;
	Profile->CharacterBlinkFrequencyMultiplier = CharBlinkFreqMul;
	Profile->CharacterBlinkSpeedMultiplier = CharBlinkSpeedMul;
	Profile->CharacterBaseEyelidOffset = CharBaseCloseOffset;
	Profile->LipSyncSettings = LipSyncSettings;
	Profile->MaterialSettings = MaterialSettings;
	if (Mesh)
	{
		Profile->TargetSkeletalMesh = Mesh;
	}
	Profile->MarkPackageDirty();

	if (bCreatedNew)
	{
		FAssetRegistryModule::AssetCreated(Profile);
	}

	if (bSaveAsset)
	{
		FString SaveErr;
		if (!SaveAssetPackage(Profile, &SaveErr))
		{
			if (OutReport) { *OutReport = FString::Printf(TEXT("Ошибка сохранения профиля: %s"), *SaveErr); }
			return Profile;
		}
	}

	if (OutReport)
	{
		*OutReport = FString::Printf(TEXT("Профиль сохранён: %s"), *Profile->GetPathName());
	}
	return Profile;
}

UIsrionFaceProfileAsset* UIsrionFaceAssetFactory::AutoFindFaceProfileForMesh(USkeletalMesh* Mesh)
{
	if (!Mesh)
	{
		return nullptr;
	}

	const FString MeshDir = FPackageName::GetLongPackagePath(Mesh->GetOutermost()->GetName());
	const FString CleanName = CleanMeshBaseName(Mesh->GetName());
	const FString ExpectedName = TEXT("DA_") + CleanName + TEXT("_FaceProfile");
	const FString ExpectedPath = MeshDir + TEXT("/") + ExpectedName + TEXT(".") + ExpectedName;

	if (UIsrionFaceProfileAsset* Direct = LoadObject<UIsrionFaceProfileAsset>(nullptr, *ExpectedPath))
	{
		return Direct;
	}

	// Поиск по AssetRegistry в той же папке
	FAssetRegistryModule& ARM = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
	FARFilter Filter;
	Filter.ClassPaths.Add(UIsrionFaceProfileAsset::StaticClass()->GetClassPathName());
	Filter.PackagePaths.Add(*MeshDir);
	Filter.bRecursivePaths = false;

	TArray<FAssetData> Assets;
	ARM.Get().GetAssets(Filter, Assets);
	for (const FAssetData& AD : Assets)
	{
		if (UIsrionFaceProfileAsset* Candidate = Cast<UIsrionFaceProfileAsset>(AD.GetAsset()))
		{
			if (Candidate->TargetSkeletalMesh.Get() == Mesh || Candidate->TargetSkeletalMesh.ToSoftObjectPath() == FSoftObjectPath(Mesh))
			{
				return Candidate;
			}
		}
	}
	return nullptr;
}

FIsrionFaceMeshDiagnostic UIsrionFaceAssetFactory::DiagnoseMesh(USkeletalMesh* Mesh, const FIsrionFaceMorphMapping& MorphMap)
{
	FIsrionFaceMeshDiagnostic Diag;
	if (!Mesh)
	{
		return Diag;
	}

	const TArray<FName> ExpectedMorphs = {
		MorphMap.EyeBlinkBoth,
		MorphMap.EyeBlinkLeft,
		MorphMap.EyeBlinkRight,
		MorphMap.JawOpen,
		MorphMap.VisemeO,
		MorphMap.VisemeE,
		MorphMap.VisemePP,
		MorphMap.VisemeFF,
		MorphMap.MouthSmile
	};

	Diag.TotalStandardMorphs = ExpectedMorphs.Num();
	for (const FName& M : ExpectedMorphs)
	{
		if (Mesh->FindMorphTarget(M))
		{
			Diag.FoundStandardMorphs++;
		}
		else
		{
			Diag.MissingMorphs.Add(M);
		}
	}

	const TArray<FSkeletalMaterial>& Mats = Mesh->GetMaterials();
	struct FSlotCheck { const TCHAR* Label; TArray<FString> Keys; };
	const TArray<FSlotCheck> Checks = {
		{ TEXT("Eyelashes"),     { TEXT("Eyelash"), TEXT("Lash") } },
		{ TEXT("Teeth"),         { TEXT("Teeth"), TEXT("Tooth") } },
		{ TEXT("MouthInterior"), { TEXT("MouthInterior"), TEXT("MouthBag") } },
		{ TEXT("InnerLip"),      { TEXT("InnerLip") } },
		{ TEXT("Tongue"),        { TEXT("Tongue") } }
	};

	Diag.TotalFaceMaterialSlots = Checks.Num();
	for (const FSlotCheck& C : Checks)
	{
		const int32 Idx = FindMatchingFaceSlotIndex(Mats, C.Keys);
		if (Idx != INDEX_NONE)
		{
			Diag.FoundFaceMaterialSlots++;
			const FString SlotStr = Mats[Idx].MaterialSlotName.ToString();
			if (SlotStr.StartsWith(TEXT("M_IsrionFace_"), ESearchCase::IgnoreCase) ||
				SlotStr.StartsWith(TEXT("M_Sofia_"), ESearchCase::IgnoreCase))
			{
				Diag.FoundIsrionNamedSlots++;
			}
			const FString MatName = Mats[Idx].MaterialInterface ? Mats[Idx].MaterialInterface->GetName() : TEXT("None");
			Diag.FoundSlotSummary.Add(FString::Printf(TEXT("%s [слот %d: %s]"), C.Label, Idx, *MatName));
		}
	}

	return Diag;
}

FString UIsrionFaceAssetFactory::GetPluginSkillDirectory()
{
	const UIsrionFaceSettings* Settings = UIsrionFaceSettings::Get();
	const FString RelPath = (Settings && !Settings->SkillRelativePathInRepo.IsEmpty())
		? Settings->SkillRelativePathInRepo
		: TEXT("Skills/isrion-face-rig");

	if (TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("IsrionFace")))
	{
		return FPaths::ConvertRelativePathToFull(FPaths::Combine(Plugin->GetBaseDir(), RelPath));
	}
	return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectPluginsDir(), TEXT("IsrionFace"), RelPath));
}

FString UIsrionFaceAssetFactory::GetSkillStatusSummary()
{
	const FString SkillDir = GetPluginSkillDirectory();
	const FString SkillMdPath = FPaths::Combine(SkillDir, TEXT("SKILL.md"));
	if (!IFileManager::Get().FileExists(*SkillMdPath))
	{
		return FString::Printf(TEXT("Скилл не найден (%s). Нажмите «Обновить скилл»."), *SkillMdPath);
	}

	TArray<FString> PyScripts;
	IFileManager::Get().FindFilesRecursive(PyScripts, *FPaths::Combine(SkillDir, TEXT("scripts")), TEXT("*.py"), true, false);
	const FDateTime ModTime = IFileManager::Get().GetTimeStamp(*SkillMdPath);
	return FString::Printf(
		TEXT("Установлен (UE 5.9 AI Assistant + MCP) | SKILL.md + %d скриптов | Обновлён: %s"),
		PyScripts.Num(),
		*ModTime.ToString(TEXT("%Y-%m-%d %H:%M")));
}

bool UIsrionFaceAssetFactory::UpdateSkillFromRepository(FString* OutReport)
{
	const UIsrionFaceSettings* Settings = UIsrionFaceSettings::Get();
	if (!Settings)
	{
		if (OutReport) { *OutReport = TEXT("Не удалось загрузить UIsrionFaceSettings."); }
		return false;
	}

	const FString RepoUrl = Settings->SkillRepositoryUrl.TrimStartAndEnd();
	const FString Branch  = Settings->SkillRepositoryBranch.IsEmpty() ? TEXT("main") : Settings->SkillRepositoryBranch.TrimStartAndEnd();
	const FString RelPath = Settings->SkillRelativePathInRepo.IsEmpty() ? TEXT("Skills/isrion-face-rig") : Settings->SkillRelativePathInRepo.TrimStartAndEnd();
	const FString LocalRepo = Settings->LocalSkillRepoPath.TrimStartAndEnd();
	const FString TargetSkillDir = GetPluginSkillDirectory();

	FString Report;
	FString SourceSkillDir;
	FString TempCloneDir;

	auto RunGit = [](const FString& Args, FString& OutStd, FString& OutErr) -> int32
	{
		int32 RetCode = -1;
		FPlatformProcess::ExecProcess(TEXT("git"), *Args, &RetCode, &OutStd, &OutErr);
		return RetCode;
	};

	// Вариант 1: Локальный клон репозитория (например D:/GitHub/IsrionFace) — сначала пробуем git pull
	if (!LocalRepo.IsEmpty() && IFileManager::Get().DirectoryExists(*FPaths::Combine(LocalRepo, TEXT(".git"))))
	{
		FString StdOut, StdErr;
		const FString PullArgs = FString::Printf(TEXT("-C \"%s\" pull --ff-only origin %s"), *LocalRepo, *Branch);
		const int32 PullCode = RunGit(PullArgs, StdOut, StdErr);
		if (PullCode == 0)
		{
			Report += FString::Printf(TEXT("[OK] git pull (%s): %s\n"), *LocalRepo, *StdOut.TrimStartAndEnd());
		}
		else
		{
			Report += FString::Printf(TEXT("[INFO] git pull вернул код %d (%s), синхронизируем из локального репо.\n"), PullCode, *StdErr.TrimStartAndEnd());
		}
		const FString Candidate = FPaths::Combine(LocalRepo, RelPath);
		if (IFileManager::Get().FileExists(*FPaths::Combine(Candidate, TEXT("SKILL.md"))))
		{
			SourceSkillDir = Candidate;
		}
	}

	// Вариант 2: Прямой shallow sparse-clone с GitHub (работает на любой машине без локального клона)
	if (SourceSkillDir.IsEmpty() && !RepoUrl.IsEmpty())
	{
		TempCloneDir = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Temp"), TEXT("IsrionFaceSkillSync")));
		IFileManager::Get().DeleteDirectory(*TempCloneDir, false, true);

		FString StdOut, StdErr;
		const FString CloneArgs = FString::Printf(
			TEXT("clone --depth 1 --branch %s --filter=blob:none --sparse \"%s\" \"%s\""),
			*Branch, *RepoUrl, *TempCloneDir);
		const int32 CloneCode = RunGit(CloneArgs, StdOut, StdErr);
		if (CloneCode != 0)
		{
			Report += FString::Printf(TEXT("[ERR] git clone failed (%d): %s\n"), CloneCode, *StdErr.TrimStartAndEnd());
			if (OutReport) { *OutReport = Report; }
			UE_LOG(LogIsrionFaceEditor, Error, TEXT("[IsrionFace] UpdateSkillFromRepository failed: %s"), *Report);
			return false;
		}

		const FString SparseArgs = FString::Printf(TEXT("-C \"%s\" sparse-checkout set \"%s\""), *TempCloneDir, *RelPath);
		RunGit(SparseArgs, StdOut, StdErr);

		const FString Candidate = FPaths::Combine(TempCloneDir, RelPath);
		if (IFileManager::Get().FileExists(*FPaths::Combine(Candidate, TEXT("SKILL.md"))))
		{
			SourceSkillDir = Candidate;
			Report += FString::Printf(TEXT("[OK] Загружен актуальный скилл из %s (%s)\n"), *RepoUrl, *Branch);
		}
	}

	if (SourceSkillDir.IsEmpty())
	{
		Report += TEXT("[ERR] SKILL.md не найден ни в локальном репо, ни в удалённом репозитории.");
		if (!TempCloneDir.IsEmpty()) { IFileManager::Get().DeleteDirectory(*TempCloneDir, false, true); }
		if (OutReport) { *OutReport = Report; }
		return false;
	}

	// Копирование в Plugins/IsrionFace/Skills/...
	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
	IFileManager::Get().MakeDirectory(*TargetSkillDir, true);
	const bool bCopiedPlugin = PlatformFile.CopyDirectoryTree(*TargetSkillDir, *SourceSkillDir, true);
	if (!bCopiedPlugin)
	{
		Report += FString::Printf(TEXT("[ERR] Не удалось скопировать скилл в %s\n"), *TargetSkillDir);
		if (!TempCloneDir.IsEmpty()) { IFileManager::Get().DeleteDirectory(*TempCloneDir, false, true); }
		if (OutReport) { *OutReport = Report; }
		return false;
	}
	Report += FString::Printf(TEXT("[OK] Плагин обновлён: %s\n"), *TargetSkillDir);

	// Опциональное зеркалирование в ~/.agents/skills/<skillName> для внешних AI-агентов
	if (Settings->bSyncToGlobalAgentSkills)
	{
		const FString UserProfile = FPlatformMisc::GetEnvironmentVariable(TEXT("USERPROFILE"));
		if (!UserProfile.IsEmpty())
		{
			const FString SkillFolderName = FPaths::GetCleanFilename(RelPath);
			const FString GlobalSkillDir = FPaths::Combine(UserProfile, TEXT(".agents"), TEXT("skills"), SkillFolderName);
			IFileManager::Get().MakeDirectory(*GlobalSkillDir, true);
			if (PlatformFile.CopyDirectoryTree(*GlobalSkillDir, *TargetSkillDir, true))
			{
				Report += FString::Printf(TEXT("[OK] Синхронизирован глобальный скилл: %s\n"), *GlobalSkillDir);
			}
		}
	}

	// Очистка временного клона
	if (!TempCloneDir.IsEmpty())
	{
		IFileManager::Get().DeleteDirectory(*TempCloneDir, false, true);
	}

	// Горячая перезагрузка @agent_skill внутри работающего UE 5.9 AI Assistant / MCP
	if (GEngine)
	{
		GEngine->Exec(nullptr, TEXT("py import isrion_face.skills; isrion_face.skills.reload_skills()"));
		Report += TEXT("[OK] Перезагружен UE 5.9 AI Assistant / MCP скилл (IsrionFaceRigSkill).");
	}

	if (OutReport) { *OutReport = Report; }
	UE_LOG(LogIsrionFaceEditor, Log, TEXT("[IsrionFace] UpdateSkillFromRepository:\n%s"), *Report);
	return true;
}

FString UIsrionFaceAssetFactory::GetBackupRootDirectory()
{
	return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("IsrionFace")));
}

FString UIsrionFaceAssetFactory::GetCharacterBackupFilePath(USkeletalMesh* Mesh)
{
	if (!Mesh)
	{
		return FString();
	}
	const FString MeshPath = Mesh->GetPathName();
	const uint32 PathHash = FCrc::StrCrc32(*MeshPath);
	const FString FileName = FString::Printf(TEXT("%s_%08X.face.json"), *Mesh->GetName(), PathHash);
	return FPaths::Combine(GetBackupRootDirectory(), FileName);
}

FString UIsrionFaceAssetFactory::GetGlobalSettingsBackupFilePath()
{
	return FPaths::Combine(GetBackupRootDirectory(), TEXT("GlobalSettings.isrionface.json"));
}

bool UIsrionFaceAssetFactory::HasCharacterBackup(USkeletalMesh* Mesh)
{
	const FString Path = GetCharacterBackupFilePath(Mesh);
	return !Path.IsEmpty() && FPaths::FileExists(Path);
}

bool UIsrionFaceAssetFactory::HasGlobalSettingsBackup()
{
	return FPaths::FileExists(GetGlobalSettingsBackupFilePath());
}

bool UIsrionFaceAssetFactory::SaveCharacterBackup(USkeletalMesh* Mesh, const FIsrionFaceCharacterBackupData& Data, FString* OutMessage)
{
	if (!Mesh)
	{
		if (OutMessage) { *OutMessage = TEXT("Сначала выберите SkeletalMesh персонажа."); }
		return false;
	}

	FIsrionFaceCharacterBackupData Copy = Data;
	Copy.SchemaVersion = 1;
	Copy.SavedAtUtc = FDateTime::UtcNow().ToIso8601();
	Copy.TargetMeshPath = Mesh->GetPathName();

	FString JsonStr;
	if (!FJsonObjectConverter::UStructToJsonObjectString(Copy, JsonStr, 0, 0, 0, nullptr, true))
	{
		if (OutMessage) { *OutMessage = TEXT("Не удалось сериализовать настройки персонажа в JSON."); }
		return false;
	}

	const FString RootDir = GetBackupRootDirectory();
	const FString SnapDir = FPaths::Combine(RootDir, TEXT("Backups"));
	IFileManager::Get().MakeDirectory(*RootDir, true);
	IFileManager::Get().MakeDirectory(*SnapDir, true);

	const FString MainPath = GetCharacterBackupFilePath(Mesh);
	const FString Stamp = FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S"));
	const FString SnapPath = FPaths::Combine(SnapDir, FString::Printf(TEXT("%s_%s.face.json"), *Mesh->GetName(), *Stamp));

	const bool bSavedMain = FFileHelper::SaveStringToFile(JsonStr, *MainPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	FFileHelper::SaveStringToFile(JsonStr, *SnapPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);

	if (!bSavedMain)
	{
		if (OutMessage) { *OutMessage = FString::Printf(TEXT("Ошибка записи файла бэкапа: %s"), *MainPath); }
		return false;
	}

	const FString Msg = FString::Printf(TEXT("Бэкап персонажа сохранён: %s (+ снимок в Backups/)"), *MainPath);
	if (OutMessage) { *OutMessage = Msg; }
	UE_LOG(LogIsrionFaceEditor, Log, TEXT("[IsrionFace] %s"), *Msg);
	return true;
}

bool UIsrionFaceAssetFactory::LoadCharacterBackup(USkeletalMesh* Mesh, FIsrionFaceCharacterBackupData& OutData, FString* OutMessage)
{
	const FString MainPath = GetCharacterBackupFilePath(Mesh);
	if (MainPath.IsEmpty() || !FPaths::FileExists(MainPath))
	{
		if (OutMessage) { *OutMessage = TEXT("Сохранённый JSON-бэкап для этого персонажа не найден."); }
		return false;
	}

	FString JsonStr;
	if (!FFileHelper::LoadFileToString(JsonStr, *MainPath))
	{
		if (OutMessage) { *OutMessage = FString::Printf(TEXT("Не удалось прочитать файл бэкапа: %s"), *MainPath); }
		return false;
	}

	FIsrionFaceCharacterBackupData Loaded;
	if (!FJsonObjectConverter::JsonObjectStringToUStruct(JsonStr, &Loaded, 0, 0))
	{
		if (OutMessage) { *OutMessage = FString::Printf(TEXT("Ошибка разбора JSON-бэкапа: %s"), *MainPath); }
		return false;
	}

	OutData = Loaded;
	const FString Msg = FString::Printf(TEXT("Бэкап персонажа загружен из %s (от %s)"), *MainPath, *Loaded.SavedAtUtc);
	if (OutMessage) { *OutMessage = Msg; }
	UE_LOG(LogIsrionFaceEditor, Log, TEXT("[IsrionFace] %s"), *Msg);
	return true;
}

bool UIsrionFaceAssetFactory::SaveGlobalSettingsBackup(FString* OutMessage)
{
	const UIsrionFaceSettings* Settings = UIsrionFaceSettings::Get();
	if (!Settings)
	{
		if (OutMessage) { *OutMessage = TEXT("Не удалось получить UIsrionFaceSettings."); }
		return false;
	}

	FIsrionFaceGlobalSettingsBackupData Data;
	Data.SchemaVersion = 1;
	Data.SavedAtUtc = FDateTime::UtcNow().ToIso8601();
	Data.DefaultEyePresetName = Settings->DefaultEyePresetName;
	Data.EyeStatePresets = Settings->EyeStatePresets;
	Data.ActivityClosedThreshold = Settings->ActivityClosedThreshold;
	Data.ActivityLevel1IntervalSec = Settings->ActivityLevel1IntervalSec;
	Data.ActivityLevel5IntervalSec = Settings->ActivityLevel5IntervalSec;
	Data.ActivityLevel10IntervalSec = Settings->ActivityLevel10IntervalSec;
	Data.LipSyncLetterRules = Settings->LipSyncLetterRules;
	Data.DefaultCharsPerSecond = Settings->DefaultCharsPerSecond;
	Data.SkillRepositoryUrl = Settings->SkillRepositoryUrl;
	Data.SkillRepositoryBranch = Settings->SkillRepositoryBranch;
	Data.SkillRelativePathInRepo = Settings->SkillRelativePathInRepo;
	Data.LocalSkillRepoPath = Settings->LocalSkillRepoPath;
	Data.bSyncToGlobalAgentSkills = Settings->bSyncToGlobalAgentSkills;

	FString JsonStr;
	if (!FJsonObjectConverter::UStructToJsonObjectString(Data, JsonStr, 0, 0, 0, nullptr, true))
	{
		if (OutMessage) { *OutMessage = TEXT("Не удалось сериализовать глобальные настройки в JSON."); }
		return false;
	}

	const FString RootDir = GetBackupRootDirectory();
	const FString SnapDir = FPaths::Combine(RootDir, TEXT("Backups"));
	IFileManager::Get().MakeDirectory(*RootDir, true);
	IFileManager::Get().MakeDirectory(*SnapDir, true);

	const FString MainPath = GetGlobalSettingsBackupFilePath();
	const FString Stamp = FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S"));
	const FString SnapPath = FPaths::Combine(SnapDir, FString::Printf(TEXT("GlobalSettings_%s.isrionface.json"), *Stamp));

	const bool bSaved = FFileHelper::SaveStringToFile(JsonStr, *MainPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	FFileHelper::SaveStringToFile(JsonStr, *SnapPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);

	if (!bSaved)
	{
		if (OutMessage) { *OutMessage = FString::Printf(TEXT("Ошибка записи глобального бэкапа: %s"), *MainPath); }
		return false;
	}

	const FString Msg = FString::Printf(
		TEXT("Глобальный бэкап сохранён (%d пресетов глаз, %d правил букв): %s"),
		Data.EyeStatePresets.Num(), Data.LipSyncLetterRules.Num(), *MainPath);
	if (OutMessage) { *OutMessage = Msg; }
	UE_LOG(LogIsrionFaceEditor, Log, TEXT("[IsrionFace] %s"), *Msg);
	return true;
}

bool UIsrionFaceAssetFactory::RestoreGlobalSettingsBackup(FString* OutMessage)
{
	const FString MainPath = GetGlobalSettingsBackupFilePath();
	if (!FPaths::FileExists(MainPath))
	{
		if (OutMessage) { *OutMessage = TEXT("Файл бэкапа глобальных настроек не найден."); }
		return false;
	}

	FString JsonStr;
	if (!FFileHelper::LoadFileToString(JsonStr, *MainPath))
	{
		if (OutMessage) { *OutMessage = FString::Printf(TEXT("Не удалось прочитать: %s"), *MainPath); }
		return false;
	}

	FIsrionFaceGlobalSettingsBackupData Loaded;
	if (!FJsonObjectConverter::JsonObjectStringToUStruct(JsonStr, &Loaded, 0, 0))
	{
		if (OutMessage) { *OutMessage = FString::Printf(TEXT("Ошибка разбора JSON: %s"), *MainPath); }
		return false;
	}

	UIsrionFaceSettings* MutableSettings = GetMutableDefault<UIsrionFaceSettings>();
	if (!MutableSettings)
	{
		if (OutMessage) { *OutMessage = TEXT("Не удалось получить изменяемый UIsrionFaceSettings."); }
		return false;
	}

	MutableSettings->Modify();
	MutableSettings->DefaultEyePresetName = Loaded.DefaultEyePresetName;
	if (Loaded.EyeStatePresets.Num() > 0)
	{
		MutableSettings->EyeStatePresets = Loaded.EyeStatePresets;
	}
	MutableSettings->ActivityClosedThreshold = Loaded.ActivityClosedThreshold;
	MutableSettings->ActivityLevel1IntervalSec = Loaded.ActivityLevel1IntervalSec;
	MutableSettings->ActivityLevel5IntervalSec = Loaded.ActivityLevel5IntervalSec;
	MutableSettings->ActivityLevel10IntervalSec = Loaded.ActivityLevel10IntervalSec;
	if (Loaded.LipSyncLetterRules.Num() > 0)
	{
		MutableSettings->LipSyncLetterRules = Loaded.LipSyncLetterRules;
	}
	MutableSettings->DefaultCharsPerSecond = Loaded.DefaultCharsPerSecond;
	if (!Loaded.SkillRepositoryUrl.IsEmpty())
	{
		MutableSettings->SkillRepositoryUrl = Loaded.SkillRepositoryUrl;
	}
	if (!Loaded.SkillRepositoryBranch.IsEmpty())
	{
		MutableSettings->SkillRepositoryBranch = Loaded.SkillRepositoryBranch;
	}
	if (!Loaded.SkillRelativePathInRepo.IsEmpty())
	{
		MutableSettings->SkillRelativePathInRepo = Loaded.SkillRelativePathInRepo;
	}
	MutableSettings->LocalSkillRepoPath = Loaded.LocalSkillRepoPath;
	MutableSettings->bSyncToGlobalAgentSkills = Loaded.bSyncToGlobalAgentSkills;

	MutableSettings->TryUpdateDefaultConfigFile();
	MutableSettings->SaveConfig();

	const FString Msg = FString::Printf(
		TEXT("Глобальные настройки восстановлены из бэкапа (%d пресетов, %d правил букв, от %s)."),
		MutableSettings->EyeStatePresets.Num(), MutableSettings->LipSyncLetterRules.Num(), *Loaded.SavedAtUtc);
	if (OutMessage) { *OutMessage = Msg; }
	UE_LOG(LogIsrionFaceEditor, Log, TEXT("[IsrionFace] %s"), *Msg);
	return true;
}

namespace
{
	FString GetOriginalMaterialsBackupPath(USkeletalMesh* Mesh)
	{
		if (!Mesh)
		{
			return FString();
		}
		const uint32 Hash = FCrc::StrCrc32(*Mesh->GetPathName());
		const FString FileName = FString::Printf(TEXT("%s_%08X.origmats.json"), *Mesh->GetName(), Hash);
		return FPaths::Combine(UIsrionFaceAssetFactory::GetBackupRootDirectory(), TEXT("OriginalMaterials"), FileName);
	}
}

bool UIsrionFaceAssetFactory::BackupOriginalMeshMaterials(USkeletalMesh* Mesh, bool bOnlyIfMissing, FString* OutMessage)
{
	if (!Mesh)
	{
		return false;
	}

	const FString Path = GetOriginalMaterialsBackupPath(Mesh);
	if (bOnlyIfMissing && FPaths::FileExists(Path))
	{
		return true;
	}

	FIsrionFaceOriginalMaterialsBackup Data;
	Data.SavedAtUtc = FDateTime::UtcNow().ToIso8601();
	Data.TargetMeshPath = Mesh->GetPathName();

	const TArray<FSkeletalMaterial>& Mats = Mesh->GetMaterials();
	for (const FSkeletalMaterial& M : Mats)
	{
		Data.SlotNames.Add(M.MaterialSlotName.ToString());
		Data.MaterialPaths.Add(M.MaterialInterface ? M.MaterialInterface->GetPathName() : FString());
	}

	FString JsonStr;
	if (!FJsonObjectConverter::UStructToJsonObjectString(Data, JsonStr, 0, 0, 0, nullptr, true))
	{
		return false;
	}

	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	const bool bOk = FFileHelper::SaveStringToFile(JsonStr, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	if (OutMessage)
	{
		*OutMessage = bOk
			? FString::Printf(TEXT("Исходные материалы меша сохранены в %s"), *Path)
			: TEXT("Не удалось сохранить исходные материалы меша.");
	}
	return bOk;
}

bool UIsrionFaceAssetFactory::HasOriginalMeshMaterialsBackup(USkeletalMesh* Mesh)
{
	const FString Path = GetOriginalMaterialsBackupPath(Mesh);
	return !Path.IsEmpty() && FPaths::FileExists(Path);
}

bool UIsrionFaceAssetFactory::RestoreOriginalMeshMaterials(USkeletalMesh* Mesh, bool bSaveAsset, FString* OutMessage)
{
	if (!Mesh)
	{
		if (OutMessage) { *OutMessage = TEXT("Сначала выберите SkeletalMesh."); }
		return false;
	}

	const FString Path = GetOriginalMaterialsBackupPath(Mesh);
	if (!FPaths::FileExists(Path))
	{
		if (OutMessage) { *OutMessage = TEXT("Резервная копия исходных материалов для этого меша не найдена."); }
		return false;
	}

	FString JsonStr;
	if (!FFileHelper::LoadFileToString(JsonStr, *Path))
	{
		if (OutMessage) { *OutMessage = TEXT("Не удалось прочитать файл резервной копии материалов."); }
		return false;
	}

	FIsrionFaceOriginalMaterialsBackup Data;
	if (!FJsonObjectConverter::JsonObjectStringToUStruct(JsonStr, &Data, 0, 0))
	{
		if (OutMessage) { *OutMessage = TEXT("Ошибка разбора файла резервной копии материалов."); }
		return false;
	}

	Mesh->Modify();
	TArray<FSkeletalMaterial>& Mats = Mesh->GetMaterials();
	int32 RestoredCount = 0;
	const int32 Count = FMath::Min(Mats.Num(), Data.MaterialPaths.Num());
	for (int32 i = 0; i < Count; ++i)
	{
		if (!Data.MaterialPaths[i].IsEmpty())
		{
			if (UMaterialInterface* OrigMat = LoadObject<UMaterialInterface>(nullptr, *Data.MaterialPaths[i]))
			{
				Mats[i].MaterialInterface = OrigMat;
				RestoredCount++;
			}
		}
	}

	Mesh->PostEditChange();
	Mesh->MarkPackageDirty();
	if (bSaveAsset)
	{
		SaveAssetPackage(Mesh);
	}

	const FString Msg = FString::Printf(TEXT("Восстановлены исходные материалы меша (%d слотов, бэкап от %s)."), RestoredCount, *Data.SavedAtUtc);
	if (OutMessage) { *OutMessage = Msg; }
	UE_LOG(LogIsrionFaceEditor, Log, TEXT("[IsrionFace] %s"), *Msg);
	return RestoredCount > 0;
}

FString UIsrionFaceAssetFactory::BuildAiPromptForMesh(USkeletalMesh* Mesh)
{
	const FString MeshPath = Mesh ? Mesh->GetPathName() : TEXT("<укажите путь к SkeletalMesh>");
	const FString MeshName = Mesh ? Mesh->GetName() : TEXT("персонажа");
	return FString::Printf(
		TEXT("Используй скилл IsrionFaceRigSkill (isrion-face-rig): подготовь лицо для %s (%s) — сохрани существующий скелет и веса тела, убери старые пластины ресниц и добавь 3D альфа-ресницы (слот M_IsrionFace_Eyelashes), очисти полость рта, сделай чистый разрез губ, зубы с дёснами и язык (слоты M_IsrionFace_*), запеки 9 стандартных морфов (eyeBlinkLeft, eyeBlinkRight, eyeBlinkBoth, jawOpen, viseme_O, viseme_E, viseme_PP, viseme_FF, mouthSmile), предварительно сделай бэкап исходного меша и реимпортируй в UE 5.9."),
		*MeshName,
		*MeshPath);
}
