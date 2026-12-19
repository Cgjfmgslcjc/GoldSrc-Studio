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
- `core/map` — legacy and Valve 220 MAP parsing, brush/face/entity representation and serialization.
- `core/wad` — WAD3 archive parsing, miptex decoding and indexed palette extraction.
- `core/model` — MDL parsing and model data structures.
- `core/smd` — SMD import/export.
- `core/geometry` — convex Brush plane intersection, vertex reconstruction and outward polygon winding.
- `core/material` — multiple WAD archive mounts, texture-name resolution and MAP face material binding.
- `core/renderer` — CPU mesh generation, material resolution, camera matrices, screen rays and picking.
- `compiler` — map and model compilation adapters.
- `renderer` — shared 3D viewport and selection/picking.
- `android` — landscape four-pane editing workspace and touch-oriented Hammer-style UI.

## Source audit

The first source-level audit of Hammer/Sledge, Hammertime, MilkShape-compatible Maverick Model 3D, TrenchBroom and studiomdl is recorded in [docs/source-audit.md](docs/source-audit.md). It documents reusable format knowledge, Android porting blockers and license constraints. No desktop editor has been copied into this repository.

## Initial milestone

The BSP30 header/lump parser and entity-lump editing API are present. The MAP core parses and serializes legacy and Valve 220 faces, entities, brush faces, texture projection data and comments. The WAD3 core reads archive directories and decodes embedded miptex base images plus RGB palettes. The MAP and WAD3 modules have synthetic fixture and malformed-input tests. The geometry module reconstructs convex brushes from face planes and normalizes polygon winding. The material library connects MAP face texture names to mounted WAD3 archives; later-loaded WADs override earlier ones. The renderer core generates CPU-side triangle meshes from MAP brushes, resolves WAD materials, converts indexed palettes to RGBA and supports masked-texture transparency. The viewport foundation provides camera matrices, screen-coordinate rays and triangle picking.

## Current implementation status (2026-12-19)

### Implemented

- **MAP workflow:** parse, edit and serialize legacy and Valve 220 MAP files; create, select, move, resize, rotate and vertex-edit brush geometry; save MAP files.
- **BSP inspection:** parse BSP30 and extract/render map surfaces for read-only inspection. Direct BSP editing and safe BSP serialization are not implemented yet.
- **WAD3 browser:** read WAD3 archives, decode miptex and palette data, mount multiple WADs, resolve texture overrides and bind materials to brush faces. A dedicated full-screen texture browser supports browsing, previewing and applying a selected texture to a face.
- **Viewport:** landscape four-pane workspace with Top, Front, Side orthographic views and a textured OpenGL ES 3 3D view. Includes pan/zoom, fit-to-map, orbit, brush selection, 2D box selection, multi-selection and 3D picking.
- **Editing operations:** brush creation and transforms, vertex adjustment, point-entity creation, entity list and key/value property editing, delete, copy, paste, duplicate, undo and redo.
- **Android integration:** native C++ core connected to the Android UI through JNI; Android Storage Access Framework is used to select MAP and WAD files.
- **Top menu UI:** the File, Edit, View and Tools menus use custom anchored dropdown panels rather than Android's native item-list dialogs. The lower shortcut toolbar remains a direct-action toolbar and was not changed as part of this menu update.

### Known limitations / not implemented

- BSP maps are currently inspection-only; editing BSP geometry and writing modified BSP files are not available.
- Full Hammer parity is not yet achieved. Face Tool and UV editing, clipping, hollow/carve, grouping and VisGroups, FGD-driven entity definitions and typed property editors still need implementation.
- MAP compilation and a complete in-app compile/run workflow are not yet integrated.
- Model workflows (MDL editing, SMD import/export, QC compilation, skeleton and animation editing) remain planned.
- Device-level testing across different Android devices and screen sizes remains necessary.

### Latest verified build

- Latest source commit: `d66169569123db7fdd006286f5a4002bf7cd4beb` — `Fix selected brush bounds refresh compilation`.
- Android Build workflow run **#127**: passed, including debug APK build and artifact upload.
- Core Tests workflow run **#208**: passed, including build and test steps.
- The custom top-menu dropdown implementation and its toggle/switch behavior are included in the verified source revision.

### Next development focus

Continue bringing the Android editor closer to the actual Hammer workflow. Prioritize the missing editing tools and entity-definition pipeline while keeping the existing MAP/WAD/viewport workflows stable. Update this section in the same change whenever implementation progress or verified CI status changes.

## Development status policy

This README is the handoff record for continuing work across conversations. After every source-code modification, update the current implementation status, limitations and next focus here in the same change. Record only features that are actually implemented and CI results that have been verified; do not describe planned or partially implemented features as complete.
