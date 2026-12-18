# Architecture and implementation plan

## 1. Layer boundaries

### Format/core layer
Portable C++ libraries should own binary format parsing, validation, editing models and serialization. They must not depend on Android UI or Xash3D.

### Android application layer
Kotlin owns project navigation, file access, touch gestures, panels, tool state, undo/redo presentation and lifecycle integration. Native code is exposed through a narrow JNI boundary only where profiling or shared C++ implementation justifies it.

### Rendering layer
A shared 3D viewport renders map geometry and model meshes. It should expose selection, ray picking, transform gizmos, camera controls and material previews without owning file-format logic.

### Compiler adapters
Map and model compilation should initially wrap compatible existing tools where licensing and Android build feasibility permit. Reimplement only where necessary, with deterministic inputs/outputs and captured diagnostics.

### Runtime preview
Xash3D is optional. It loads exported assets for preview/testing; it is not required to parse or edit BSP, MAP, MDL or SMD files.

## 2. BSP editing strategy

Support two distinct workflows:

1. **Surgical BSP editing:** modify selected lumps (initially entities) while retaining untouched lump byte ranges and metadata wherever valid.
2. **Structural map editing:** reconstruct editable geometry and entities from BSP data, edit them, then rebuild the affected BSP structures through a compiler pipeline.

A BSP does not preserve every piece of the original MAP authoring data. Therefore, BSP-to-MAP conversion cannot promise exact recovery of the original brush construction or all original texture alignment intent.

The first implementation must identify and validate the BSP version and lump directory, check offsets/lengths against file bounds, and reject malformed or overlapping structures safely. Entity-lump editing is the first write feature because it can be isolated from geometry rebuilding.

## 3. Suggested implementation sequence

1. Repository bootstrap, format references and test fixtures.
2. BSP header/lump parser with bounds checks and round-trip tests.
3. Entity lump parser/editor/serializer, preserving unrelated lumps.
4. MAP parser/serializer with legacy and Valve 220 texture projection support. (Initial core implementation is now committed.)
5. WAD3 reader, miptex/palette decoding and texture browser. (Initial archive reader and indexed texture decoder are now committed.)
6. Convex brush geometry reconstruction from face planes. (Initial intersection and outward-winding implementation is now committed.)
7. WAD texture-to-material binding and MAP texture preview. (Core archive mounting, override resolution and per-face binding are implemented.)
8. CPU render-mesh generation: triangulated brush faces, normals, UV projection and indexed-palette conversion. (Implemented; exact legacy Hammer texture-axis selection remains pending.)
9. Viewport math and interaction foundation: OpenGL-compatible view/projection matrices, pixel-to-world screen rays and nearest-triangle face picking. (Implemented and covered by unit tests.)
10. Android OpenGL ES 3 viewport and document loading: SAF MAP/WAD selection, JNI bridge, MAP parsing, WAD3 mounting, material resolution, mesh generation and GPU upload. (Initial end-to-end MAP/WAD preview path committed; Android build and device validation remain in progress.)
11. BSP inspection UI and entity property editor.
12. Shared viewport, selection and brush editing.
13. Compiler integration and map validation.
14. MDL reader, SMD import/export and QC pipeline.
15. Mesh/UV/skeleton/animation editing.
16. Xash3D preview integration and device-level testing.

## 4. Testing requirements

- Unit tests for valid and malformed headers/lump ranges.
- Golden-file tests using legally distributable sample maps.
- MAP parser tests for legacy and Valve 220 face syntax, property escaping, serialization round trips, invalid scales and malformed comments.
- WAD3 tests for directory bounds, mip-level ranges, palette decoding and invalid palette data.
- Material tests for multiple WAD precedence, case-insensitive lookup, missing textures, MAP face bindings and invalid archive handling.
- Convex brush geometry tests for a cube, reversed input plane winding, face vertex counts and degenerate planes.
- Renderer tests for brush triangulation, Valve 220 UV projection, WAD palette conversion, masked transparency and malformed brush rejection.
- Viewport tests for camera matrices, screen-ray generation, nearest-face picking and malformed mesh rejection.
- Round-trip tests that compare untouched lump bytes.
- Entity edits tested for correct parsing, escaping, serialization and engine loading.
- Regression fixtures for BSP variants encountered in supported GoldSrc-compatible games.
- No proprietary game assets should be committed without permission; tests may use generated fixtures or user-provided local files.

## 5. Licensing and reverse engineering

Analyze observable functionality and file compatibility, and use public documentation or legally available source code where possible. Do not copy proprietary implementation code or redistribute decompiled binaries. Keep third-party components and their licenses documented.
