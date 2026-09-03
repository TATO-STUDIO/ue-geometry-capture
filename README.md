# Geometry Capture for Unreal Engine

A small editor plugin that captures the active level viewport as three aligned images:

| Pass | What you get |
|---|---|
| `color` | Final tonemapped colour, sRGB, opaque |
| `depth` | Scene depth normalised on inverse depth between the 2nd and 98th percentile. Near is white, far and sky are black |
| `normal` | World normals remapped from [-1, 1] to [0, 1], stored as RGB |

All three are rendered off-screen from the same camera pose at the same size, so they line up pixel for pixel.

## Why

Every browser-based generative tool starts from a flat picture. It does not know what is a wall, what is a character, or how far anything is from the camera. The engine knows all of that. When you hand a model the real depth and normals of the scene next to the colour render, you can relight, restyle or re-dress a shot while objects stay exactly where the artist placed them.

This module is the capture pass behind the Lock Geometry feature of [Pixelport](https://tato.studio) by TATO STUDIO, extracted so that any Unreal tool developer can read the same buffers without reimplementing it.

## Install

Copy the folder into `<YourProject>/Plugins/GeometryCapture` and restart the editor. The plugin is editor-only and ships no content.

Tested on Unreal Engine 5.7 and 5.8. It uses only long-standing engine API (`SceneCapture2D`, `FImageUtils`) and is expected to build on 5.4 through 5.6 unchanged. Please open an issue if it does not.

## Use

### Console command

```
GeometryCapture.Capture 1280 720 D:/captures myshot
```

Writes `myshot_color.png`, `myshot_depth.png` and `myshot_normal.png` into `D:/captures`. All arguments are optional; the defaults are 1024x1024 into `<Project>/Saved/GeometryCapture/capture_*.png`.

### C++

```cpp
#include "GeometryCaptureLibrary.h"

FGeometryCaptureResult Result;
FString Error;
if (UGeometryCaptureLibrary::CaptureViewport(1280, 720, Result, Error))
{
    // Result.ColorPng, Result.DepthPng, Result.NormalPng are PNG byte arrays.
    // Result.EmptyFraction tells you how much of the frame is sky or void.
}
```

Add `GeometryCapture` to your module's dependencies in `Build.cs`.

### Blueprint (editor utilities)

`Capture Viewport` and `Capture Viewport To Files` are exposed under the Geometry Capture category for Editor Utility Widgets and Blueprints.

## Notes

- Captures run on the game thread and block until the readback completes. A 1024x1024 capture of all three passes takes well under a second on a desktop GPU.
- The normal pass reads the GBuffer. In a forward-shaded or mobile-preview view it comes back empty and the call fails with an error instead of returning a fake mid-grey image.
- Editor drawing (selection outline, gizmo, grid, billboards) is excluded from every pass. Temporal AA and motion blur are disabled because a one-shot capture has no history to accumulate against.
- Depth uses percentiles rather than min and max so a single stray far pixel cannot flatten the whole range.

## Contributing

Issues and pull requests are welcome. Keep the plugin dependency-free beyond the engine itself; that is the point of it.

## License

MIT. See `LICENSE`.
