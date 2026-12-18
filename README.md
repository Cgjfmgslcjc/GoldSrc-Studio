# GoldSrc Studio

An Android-first editor for GoldSrc maps and models.

GoldSrc Studio is intended to combine the capabilities of classic GoldSrc creation tools such as Valve Hammer Editor and MilkShape 3D in a touch-friendly application. It will also support inspecting and editing existing BSP maps.

## Project goals

- Android-first interface designed for touch, with keyboard and mouse support.
- GoldSrc BSP inspection and editing, including safe preservation of data that is not intentionally changed.
- MAP map creation and editing, with a compatible map compilation pipeline.
- GoldSrc model workflows: MDL inspection, SMD import/export, QC-based compilation, mesh, UV, skeleton and animation editing.
- Shared asset browser for BSP, WAD, MDL, SPR and project files.
- Optional Xash3D integration for in-engine preview and testing.

## Compatibility approach

GoldSrc BSP is the common map format. Xash3D is treated as a compatible runtime target, not as a separate map format or a required editor dependency. Engine-specific behavior and extensions will be handled as compatibility metadata where needed.

## Development principles

1. Inspect and document the behavior and formats of established tools before implementing equivalents.
2. Prefer documented formats and compatible open-source toolchains; respect original software licenses.
3. Keep parsing, editing, serialization, rendering and Android UI as separate layers.
4. Preserve unknown or untouched BSP data whenever practical.
5. Validate changes by round-tripping real maps and testing them in GoldSrc-compatible engines.
6. Build complete workflows rather than disconnected feature demos.

## Planned modules

- `core/bsp` — BSP versions, lump directory, parsing, validation and serialization.
- `core/map` — legacy and Valve 220 MAP parsing, brush/face/entity representation and serialization (initial implementation committed).
- `core/wad` — WAD3 archive parsing, miptex decoding and indexed palette extraction (initial implementation committed).
- `core/model` — MDL parsing and model data structures.
- `core/smd` — SMD import/export.
- `core/geometry` — convex Brush plane intersection, vertex reconstruction and outward polygon winding (initial implementation committed).
- `core/material` — mounts multiple WAD archives, resolves texture names case-insensitively, applies later-WAD override priority and binds MAP brush faces to texture locations.
- `core/renderer` — converts MAP convex brushes into indexed triangle meshes with per-face normals, UVs, WAD palette textures and masked-texture alpha; also provides camera matrices, screen rays and CPU face picking.
- `compiler` — map and model compilation adapters.
- `renderer` — shared 3D viewport and selection/picking.
- `android` — landscape Hammer-style four-pane workspace: Top, Front and Side orthographic grid views plus a textured OpenGL ES 3 camera view; JNI provides shared MAP brush wireframe projections, with pan/zoom in the 2D panes.

## Source audit

The first source-level audit of Hammer/Sledge, Hammertime, MilkShape-compatible Maverick Model 3D, TrenchBroom and studiomdl is recorded in [docs/source-audit.md](docs/source-audit.md). It documents reusable format knowledge, Android porting blockers and license constraints. No desktop editor has been copied into this repository.

## Initial milestone

The BSP30 header/lump parser and entity-lump editing API are present. The MAP core parses and serializes legacy and Valve 220 faces, entities, brush faces, texture projection data and comments. The WAD3 core reads archive directories and decodes embedded miptex base images plus RGB palettes. The MAP and WAD3 modules have synthetic fixture and malformed-input tests. The geometry module reconstructs convex brushes from face planes and normalizes polygon winding. All three modules build and pass their GitHub Actions tests (run #25). This is still a file-core foundation, not yet a functional map editor. The material library now connects MAP face texture names to mounted WAD3 archives; later-loaded WADs override earlier ones. It returns stable archive/entry locations and can decode a resolved texture. The renderer core now generates CPU-side triangle meshes from MAP brushes, resolves WAD materials, converts indexed palettes to RGBA and supports `{` masked-texture transparency. Valve 220 UV axes are applied directly; legacy UVs currently use a stable normal-derived planar projection, not exact Hammer legacy axis selection. The viewport foundation now provides OpenGL-compatible camera matrices, screen-coordinate rays and nearest-triangle face picking. The Android app now has a landscape Hammer-inspired four-pane workspace: Top (X/Y), Front (X/Z), Side (Y/Z) orthographic views and a textured 3D camera. The three 2D views draw the loaded MAP brush outlines from native mesh data, with independent pan/zoom and fit-to-map behavior. The 3D pane uses a GLES 3 draw backend with RGBA texture upload, depth-tested opaque/masked rendering and drag-to-orbit controls. Android's Storage Access Framework can select one MAP file and multiple WAD archives; JNI passes them into the C++ MAP/WAD/material/renderer pipeline. The Android debug-APK workflow targets arm64-v8a, armeabi-v7a and x86_64. Remaining viewport work includes BSP surface extraction, selection/editing tools, texture deduplication and device testing.

## Status

Repository bootstrap and first BSP foundation are committed. Source audit is complete at the initial review level. The Android application is locked to landscape and now presents a Hammer-style four-pane workspace. MAP files and WAD3 archives can be selected through Android's system file picker; the 3D pane renders textured brush geometry and the Top/Front/Side panes show projected brush outlines with pan/zoom. Full editing tools, BSP-to-surface rendering, device testing, and release packaging are still pending. A Linux GitHub Actions CMake/CTest workflow is active. The expanded BSP + MAP + WAD3 + geometry build and tests passed in GitHub Actions (run #25); material integration and the first renderer mesh-generation tests are registered in CI; the renderer cache, index-safety and viewport foundation tests are registered in CI; see the latest Actions run for their result.
