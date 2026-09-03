#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "GeometryCaptureLibrary.generated.h"

/**
 * One capture of the active level viewport, rendered off-screen from the viewport camera pose.
 * All three images share the same size and the same camera, so they line up pixel for pixel.
 */
USTRUCT(BlueprintType)
struct GEOMETRYCAPTURE_API FGeometryCaptureResult
{
	GENERATED_BODY()

	/** Final colour after tonemapping, sRGB, opaque. */
	UPROPERTY(BlueprintReadOnly, Category = "Geometry Capture")
	TArray<uint8> ColorPng;

	/** Scene depth normalised on inverse depth between the 2nd and 98th percentile. Near is white, far and sky are black. */
	UPROPERTY(BlueprintReadOnly, Category = "Geometry Capture")
	TArray<uint8> DepthPng;

	/** World normals remapped from [-1,1] to [0,1] and stored as RGB. */
	UPROPERTY(BlueprintReadOnly, Category = "Geometry Capture")
	TArray<uint8> NormalPng;

	UPROPERTY(BlueprintReadOnly, Category = "Geometry Capture")
	int32 Width = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Geometry Capture")
	int32 Height = 0;

	/** Share of the frame that resolved to no geometry (sky, far plane, void). Useful to decide whether depth is worth using. */
	UPROPERTY(BlueprintReadOnly, Category = "Geometry Capture")
	float EmptyFraction = 0.0f;
};

UCLASS()
class GEOMETRYCAPTURE_API UGeometryCaptureLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Captures colour, depth and normals of the active level viewport at the requested size.
	 * Returns false and fills OutError when there is no active viewport or a pass came back empty.
	 * Runs on the game thread and blocks until the readback completes.
	 */
	UFUNCTION(BlueprintCallable, Category = "Geometry Capture", meta = (DevelopmentOnly))
	static bool CaptureViewport(int32 Width, int32 Height, FGeometryCaptureResult& OutResult, FString& OutError);

	/**
	 * Captures the viewport and writes <BaseName>_color.png, <BaseName>_depth.png and <BaseName>_normal.png
	 * into OutputDirectory. Creates the directory when missing.
	 */
	UFUNCTION(BlueprintCallable, Category = "Geometry Capture", meta = (DevelopmentOnly))
	static bool CaptureViewportToFiles(int32 Width, int32 Height, const FString& OutputDirectory, const FString& BaseName,
	                                   FString& OutError);

	/** Individual passes, for callers that only need one of them. */
	static bool CaptureColorPng(int32 Width, int32 Height, TArray<uint8>& OutPng, FString& OutError);
	static bool CaptureDepthPng(int32 Width, int32 Height, TArray<uint8>& OutPng, FString& OutError, float* OutEmptyFraction = nullptr);
	static bool CaptureNormalPng(int32 Width, int32 Height, TArray<uint8>& OutPng, FString& OutError);
};
