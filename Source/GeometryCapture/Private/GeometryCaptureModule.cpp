#include "GeometryCaptureModule.h"
#include "GeometryCaptureLibrary.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"

#define LOCTEXT_NAMESPACE "FGeometryCaptureModule"

namespace
{
	FAutoConsoleCommand GCaptureCommand(
		TEXT("GeometryCapture.Capture"),
		TEXT("Captures the active level viewport as colour, depth and normal PNGs.\n")
		TEXT("Usage: GeometryCapture.Capture [Width=1024] [Height=1024] [OutputDirectory=<Project>/Saved/GeometryCapture] [BaseName=capture]"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const int32 Width = Args.Num() > 0 ? FMath::Clamp(FCString::Atoi(*Args[0]), 64, 8192) : 1024;
			const int32 Height = Args.Num() > 1 ? FMath::Clamp(FCString::Atoi(*Args[1]), 64, 8192) : 1024;
			const FString OutDir = Args.Num() > 2 ? Args[2] : FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("GeometryCapture"));
			const FString BaseName = Args.Num() > 3 ? Args[3] : TEXT("capture");

			FString Error;
			if (UGeometryCaptureLibrary::CaptureViewportToFiles(Width, Height, OutDir, BaseName, Error))
			{
				UE_LOG(LogTemp, Log, TEXT("GeometryCapture: wrote %s_{color,depth,normal}.png (%dx%d) to %s"),
					*BaseName, Width, Height, *OutDir);
			}
			else
			{
				UE_LOG(LogTemp, Error, TEXT("GeometryCapture: %s"), *Error);
			}
		}));
}

void FGeometryCaptureModule::StartupModule()
{
}

void FGeometryCaptureModule::ShutdownModule()
{
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FGeometryCaptureModule, GeometryCapture)
