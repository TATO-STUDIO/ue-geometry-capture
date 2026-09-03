#include "GeometryCaptureLibrary.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Editor.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "LevelEditorViewport.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "TextureResource.h"
#include "UnrealClient.h"

namespace
{
	/**
	 * Spawns a SceneCapture2D in the active viewport camera pose, renders one pass off-screen and reads it back.
	 *
	 * Rendering off-screen instead of reading the viewport back matters: Viewport->ReadPixels returns the
	 * editor's composited frame, which carries selection outlines, the transform gizmo and the grid whenever an
	 * actor is selected, and comes back at window size. The capture rig gives all passes the same size and the
	 * same camera, which is what makes them line up.
	 */
	bool CaptureSceneBuffer(ESceneCaptureSource Source, TArray<FLinearColor>& OutData,
	                        int32 Width, int32 Height, FString& OutError)
	{
		if (!GEditor)
		{
			OutError = TEXT("No editor context");
			return false;
		}
		FViewport* Viewport = GEditor->GetActiveViewport();
		FLevelEditorViewportClient* Client = Viewport
			? static_cast<FLevelEditorViewportClient*>(Viewport->GetClient()) : nullptr;
		UWorld* World = GEditor->GetEditorWorldContext().World();
		if (!Client || !World)
		{
			OutError = TEXT("No active level viewport");
			return false;
		}

		ASceneCapture2D* CaptureActor = World->SpawnActor<ASceneCapture2D>(
			Client->GetViewLocation(), Client->GetViewRotation());
		if (!CaptureActor)
		{
			OutError = TEXT("Failed to spawn scene capture");
			return false;
		}

		UTextureRenderTarget2D* RT = NewObject<UTextureRenderTarget2D>(GetTransientPackage());
		RT->InitCustomFormat(Width, Height, PF_FloatRGBA, true);

		USceneCaptureComponent2D* Capture = CaptureActor->GetCaptureComponent2D();
		Capture->TextureTarget = RT;
		Capture->CaptureSource = Source;
		Capture->FOVAngle = Client->ViewFOV;
		Capture->bCaptureEveryFrame = false;
		Capture->bCaptureOnMovement = false;
		// None of the editor's own drawing belongs in a capture.
		Capture->ShowFlags.SetSelection(false);
		Capture->ShowFlags.SetSelectionOutline(false);
		Capture->ShowFlags.SetModeWidgets(false);
		Capture->ShowFlags.SetBillboardSprites(false);
		Capture->ShowFlags.SetGrid(false);
		Capture->ShowFlags.SetCameraFrustums(false);
		Capture->ShowFlags.SetLightRadius(false);
		// One-shot captures have no history for these to accumulate against; TAA in particular ghosts badly.
		Capture->ShowFlags.SetTemporalAA(false);
		Capture->ShowFlags.SetMotionBlur(false);
		Capture->CaptureScene();

		FRenderTarget* Resource = RT->GameThread_GetRenderTargetResource();
		const bool bOk = Resource && Resource->ReadLinearColorPixels(OutData);
		CaptureActor->Destroy();
		if (!bOk || OutData.Num() != Width * Height)
		{
			OutError = TEXT("Scene capture readback failed");
			return false;
		}
		return true;
	}

	bool CompressPng(const TArray<FColor>& Pixels, int32 Width, int32 Height, TArray<uint8>& OutPng, FString& OutError)
	{
		TArray64<uint8> Png64;
		FImageUtils::PNGCompressImageArray(Width, Height, Pixels, Png64);
		if (Png64.Num() == 0)
		{
			OutError = TEXT("PNG compression failed");
			return false;
		}
		OutPng = TArray<uint8>(Png64.GetData(), Png64.Num());
		return true;
	}
}

bool UGeometryCaptureLibrary::CaptureColorPng(int32 Width, int32 Height, TArray<uint8>& OutPng, FString& OutError)
{
	TArray<FLinearColor> Data;
	if (!CaptureSceneBuffer(SCS_FinalColorLDR, Data, Width, Height, OutError))
	{
		return false;
	}

	TArray<FColor> Pixels;
	Pixels.SetNumUninitialized(Data.Num());
	for (int32 i = 0; i < Data.Num(); ++i)
	{
		Pixels[i] = Data[i].ToFColor(/*bSRGB=*/true);
		// The tonemapper leaves alpha at zero unless r.PostProcessing.PropagateAlpha is on.
		Pixels[i].A = 255;
	}
	return CompressPng(Pixels, Width, Height, OutPng, OutError);
}

bool UGeometryCaptureLibrary::CaptureDepthPng(int32 Width, int32 Height, TArray<uint8>& OutPng, FString& OutError,
                                              float* OutEmptyFraction)
{
	TArray<FLinearColor> Data;
	if (!CaptureSceneBuffer(SCS_SceneDepth, Data, Width, Height, OutError))
	{
		return false;
	}

	// Robust normalisation on inverse depth: near is white, far and sky are black.
	// Percentiles instead of min/max so a single stray pixel cannot flatten the whole range.
	TArray<float> Depths;
	Depths.Reserve(Data.Num());
	for (const FLinearColor& C : Data)
	{
		if (FMath::IsFinite(C.R) && C.R > 1.0f && C.R < 1.0e7f)
		{
			Depths.Add(C.R);
		}
	}
	if (Depths.Num() < 100)
	{
		OutError = TEXT("Depth capture returned no usable data");
		return false;
	}
	if (OutEmptyFraction)
	{
		*OutEmptyFraction = 1.0f - static_cast<float>(Depths.Num()) / static_cast<float>(Data.Num());
	}
	Depths.Sort();
	const float NearD = Depths[FMath::Clamp(int32(Depths.Num() * 0.02f), 0, Depths.Num() - 1)];
	const float FarD = Depths[FMath::Clamp(int32(Depths.Num() * 0.98f), 0, Depths.Num() - 1)];
	const float InvNear = 1.0f / FMath::Max(NearD, 1.0f);
	const float InvFar = 1.0f / FMath::Max(FarD, NearD + 1.0f);
	const float Range = FMath::Max(InvNear - InvFar, 1.0e-8f);

	TArray<FColor> Pixels;
	Pixels.SetNumUninitialized(Data.Num());
	for (int32 i = 0; i < Data.Num(); ++i)
	{
		const float D = FMath::Max(Data[i].R, 1.0f);
		const float V = FMath::Clamp((1.0f / D - InvFar) / Range, 0.0f, 1.0f);
		const uint8 G = uint8(V * 255.0f + 0.5f);
		Pixels[i] = FColor(G, G, G, 255);
	}
	return CompressPng(Pixels, Width, Height, OutPng, OutError);
}

bool UGeometryCaptureLibrary::CaptureNormalPng(int32 Width, int32 Height, TArray<uint8>& OutPng, FString& OutError)
{
	TArray<FLinearColor> Data;
	if (!CaptureSceneBuffer(SCS_Normal, Data, Width, Height, OutError))
	{
		return false;
	}
	// SCS_Normal reads the GBuffer, which a forward-shaded or mobile-preview view does not fill. Fail instead of
	// handing a uniform mid-grey image to the caller as if it were a normal map.
	int32 Shaded = 0;
	for (const FLinearColor& C : Data)
	{
		if (FMath::IsFinite(C.R) && (FMath::Abs(C.R) + FMath::Abs(C.G) + FMath::Abs(C.B)) > 0.01f)
		{
			++Shaded;
		}
	}
	if (Shaded < 100)
	{
		OutError = TEXT("Normal capture returned an empty GBuffer");
		return false;
	}

	TArray<FColor> Pixels;
	Pixels.SetNumUninitialized(Data.Num());
	for (int32 i = 0; i < Data.Num(); ++i)
	{
		FLinearColor C = Data[i];
		if (C.R < -0.01f || C.G < -0.01f || C.B < -0.01f)
		{
			C = C * 0.5f + FLinearColor(0.5f, 0.5f, 0.5f, 0.0f);
		}
		Pixels[i] = FColor(
			uint8(FMath::Clamp(C.R, 0.0f, 1.0f) * 255.0f + 0.5f),
			uint8(FMath::Clamp(C.G, 0.0f, 1.0f) * 255.0f + 0.5f),
			uint8(FMath::Clamp(C.B, 0.0f, 1.0f) * 255.0f + 0.5f), 255);
	}
	return CompressPng(Pixels, Width, Height, OutPng, OutError);
}

bool UGeometryCaptureLibrary::CaptureViewport(int32 Width, int32 Height, FGeometryCaptureResult& OutResult, FString& OutError)
{
	OutResult = FGeometryCaptureResult();
	if (!CaptureColorPng(Width, Height, OutResult.ColorPng, OutError)) return false;
	if (!CaptureDepthPng(Width, Height, OutResult.DepthPng, OutError, &OutResult.EmptyFraction)) return false;
	if (!CaptureNormalPng(Width, Height, OutResult.NormalPng, OutError)) return false;
	OutResult.Width = Width;
	OutResult.Height = Height;
	return true;
}

bool UGeometryCaptureLibrary::CaptureViewportToFiles(int32 Width, int32 Height, const FString& OutputDirectory,
                                                     const FString& BaseName, FString& OutError)
{
	FGeometryCaptureResult Result;
	if (!CaptureViewport(Width, Height, Result, OutError))
	{
		return false;
	}
	IFileManager::Get().MakeDirectory(*OutputDirectory, /*Tree=*/true);

	const TPair<FString, const TArray<uint8>*> Files[] = {
		{ TEXT("color"),  &Result.ColorPng },
		{ TEXT("depth"),  &Result.DepthPng },
		{ TEXT("normal"), &Result.NormalPng },
	};
	for (const auto& File : Files)
	{
		const FString Path = FPaths::Combine(OutputDirectory, FString::Printf(TEXT("%s_%s.png"), *BaseName, *File.Key));
		if (!FFileHelper::SaveArrayToFile(*File.Value, *Path))
		{
			OutError = FString::Printf(TEXT("Could not write %s"), *Path);
			return false;
		}
	}
	return true;
}
