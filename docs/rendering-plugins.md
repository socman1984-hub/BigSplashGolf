# Pluggable Rendering & Visuals API (`IOTGVisualsProvider`)

Big Splash Golf exposes a lightweight, header-only `IModularFeature` interface in
`unreal/OpenTeeGolf/Source/OpenTeeGolf/Public/Visuals/OTGVisualsInterface.h` so external Unreal
Engine plugins can customize or replace procedural course rendering without forking or modifying
core game code.

When no visuals plugin is installed (or when launched with `-novisualplugin`),
`GetOTGVisualsProvider()` returns `nullptr` and OpenTeeGolf runs 100% stock with zero overhead.

## How a Plugin Hooks In

1. Add `OpenTeeGolf` to `PrivateIncludePathModuleNames` in your plugin's `.Build.cs` (header path
   only — no link dependency required).
2. Include `"Visuals/OTGVisualsInterface.h"` and subclass `IOTGVisualsProvider`.
3. Register your provider during `StartupModule()` (`LoadingPhase`: `"PreDefault"` or
   `"PostConfigInit"`) and unregister it in `ShutdownModule()`:

```cpp
IModularFeatures::Get().RegisterModularFeature(IOTGVisualsProvider::FeatureName(), Provider.Get());
```

## Available Hook Points

| Stage | Hook | Purpose |
|---|---|---|
| Ground material | `OverrideGroundBaseMaterial(Ctx)` | Replace `M_CourseGround_Runtime` (e.g. RVT, bunker edge blending, Nanite Tessellation). |
| Ground material | `ConfigureGroundMaterial(Ctx, GroundMat)` | Set custom scalar/vector/texture/RVT parameters after stock `SetPictures()`. |
| Ground geometry | `OverrideBuildGroundTiles(Ctx)` | Return `true` to replace stock tile geometry completely (default `false`). |
| Ground post-pass | `OnGroundBuilt(Ctx)` | Add procedural 3D bunker lips, divot decals, or foreground details. |
| Grass rules | `CustomizeGrassRules(CourseName, Rules)` | Adjust per-surface density, scale, draw distance, width, and tint. |
| Grass geometry | `OverrideBuildGrass(Ctx)` / `OnGrassBuilt(Ctx)` | Replace stock HISM grass spawner (return `true`) or run a post-pass. |
| Trees & understory | `OverrideBuildTrees(Ctx)` / `OnTreesBuilt(Ctx)` | Replace tree placement (return `true`) or add understory/litter/RT pool tuning. |
| Water & shorelines | `OverrideBuildWater(Ctx)` / `OnWaterBuilt(Ctx)` | Replace water surfaces (return `true`) or add shoreline mud/riprap/reeds. |
| Lighting & grading | `OnApplyLook(Ctx)` | Adjust `PostProcessVolume`, atmosphere, sky, or tonemapping after stock `ApplyLook()`. |
| Scalability | `OnCourseQualityChanged()` | Reapply custom GPU/RT/Nanite CVars when video settings change. |

## Runtime Disable Switch

Pass `-novisualplugin` on the command line at any time to ignore registered visual plugins and force
stock Big Splash Golf rendering.
