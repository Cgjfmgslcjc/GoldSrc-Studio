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
- `core/map` — MAP parsing, brush/face/entity representation and serialization.
- `core/wad` — WAD texture archives and texture metadata.
- `core/model` — MDL parsing and model data structures.
- `core/smd` — SMD import/export.
- `core/geometry` — mesh and brush geometry operations.
- `compiler` — map and model compilation adapters.
- `renderer` — shared 3D viewport and selection/picking.
- `android` — Android application and touch-first workspace.

## Initial milestone

Implement and test a robust GoldSrc BSP reader/writer, beginning with header and lump-directory validation, followed by entity-lump editing and safe serialization. Geometry editing will build on the parsed BSP representation after the round-trip foundation is reliable.

## Status

Project bootstrap and technical design are in progress. No editor features should be considered implemented until code and tests are present.
