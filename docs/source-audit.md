# Source code audit: Hammer and MilkShape 3D

Audit date: 2026-12-18

This document records the first source-level review for the Android-first GoldSrc Studio project. The goal is not to package desktop editors unchanged. It is to identify reusable format knowledge, editing algorithms, architectural references, Android blockers, and license obligations.

## Executive decision

Build a native Android application with a portable C++ format/model core, Kotlin application UI, and an OpenGL ES 3 renderer. Treat the desktop projects as references and selective algorithm sources, not as complete Android ports.

Recommended source priorities:

1. **Hammertime** — primary reference for Hammer-like GoldSrc map editing concepts and GoldSrc environment behavior. Its BSD-3-Clause license is comparatively permissive, but its current editor stack is Windows/.NET-oriented.
2. **Maverick Model 3D (MM3D)** — primary behavioral and format reference for MilkShape-style mesh, skeleton, animation, and MS3D workflows. Its GPL-2.0-or-later license makes direct code reuse a deliberate copyleft decision; initially use it as a reference and build independent codecs.
3. **TrenchBroom** — secondary reference for robust 2D/3D brush editing, selection, UV tools, undo/redo, and viewport interaction. Its GPL-3.0 license and Qt desktop architecture make direct integration unsuitable without a project-wide licensing and porting decision.
4. **studiomdl** — reference for the GoldSrc QC/SMD-to-MDL compilation pipeline only. Its repository carries the Half-Life SDK license; do not bundle or redistribute its code until the exact permitted use and distribution model have been reviewed.

## 1. Hammertime / Sledge

Repositories:
- https://github.com/Duude92/hammertime
- https://github.com/LogicAndTrick/sledge

### Verified architecture

Hammertime describes itself as a GoldSrc-focused fork of Sledge. Its README identifies .NET and Veldrid rendering, with DirectX 10. The GoldSource project currently targets `net6.0-windows` and references the Sledge editor and tool projects. This is not an Android-ready application: the project uses Windows Forms and the existing renderer/windowing/input stack is desktop-specific.

The repository is split into substantial subsystems, including:
- `Sledge.BspEditor`
- `Sledge.BspEditor.Editing`
- `Sledge.BspEditor.Rendering`
- `Sledge.BspEditor.Tools`
- `Sledge.DataStructures`
- `Sledge.FileSystem`
- `Sledge.Providers`
- `Sledge.Rendering`
- `HammerTime.GoldSource`
- `HammerTime.Formats.Copy`

### Useful findings

- The editor's GoldSource environment explicitly wires WAD3, sprite, environment/sky texture and FGD providers. The format-conversion project references the separate NuGet packages `Sledge.Formats`, `Sledge.Formats.Bsp` and `Sledge.Formats.Map`; the MAP/BSP parser implementation is therefore not all present in the visible Hammertime source tree. These package versions and their own licenses must be audited separately before reuse.
- Its environment searches game/mod directories and addon/download/HD folders, which is a useful reference for a future Android project asset browser.
- GoldSource texture behavior includes special handling for null/bevel, clip, trigger, hint, origin and skip textures.
- Its map conversion layer has explicit Entity, Solid and Face adapters. Face data carries texture name, plane, vertices, U/V axes, scale, shift and rotation. This is a useful checklist for our MAP representation.
- The editor has discrete tools for brush creation, clipping, vertex editing, texture manipulation, entity editing, prefabs, selection and camera navigation.
- Its editing layer includes undo/redo history, map validation/problem checks, entity property editing and compile profiles.

### What not to port wholesale

- Windows Forms UI and dialogs.
- Desktop renderer/window/input integration.
- Windows-specific build assumptions.
- The entire .NET dependency graph before verifying each dependency and target framework.

### License

Hammertime's repository root declares BSD 3-Clause. Any copied source must retain the required copyright/license notices and disclaimer, and the app's third-party notices must identify the reused component. The project also contains inherited Sledge code and dependencies, so the license and provenance of each file/subproject must be checked before copying it.

## 2. Sledge original

The original Sledge project page says development is no longer active and describes GoldSrc as its supported target. Its documented map formats include MAP, RMF and VMF. It is still useful as a historical reference for Hammer-compatible authoring semantics, but Hammertime is the more relevant fork to inspect for newer GoldSrc-specific work.

Do not confuse MAP/RMF authoring data with compiled BSP data. A BSP does not retain every authoring detail, so exact BSP-to-MAP reconstruction is not generally possible.

## 3. Maverick Model 3D / MilkShape 3D workflows

Repository:
- https://github.com/clover-moe/mm3d

### Verified architecture and capabilities

MM3D is a C++ model editor based on Misfit Model 3D. Its README requires Qt 5 and OpenGL. The source tree separates a reusable-looking model core under `src/libmm3d` from Qt UI code under `src/implui`, `src/qtui` and related directories.

Important source areas:
- `src/libmm3d/model.h` and `model_*.cc`: core model, geometry, animation, groups, influences, texture and undo-related logic.
- `src/libmm3d/ms3dfilter.cc`: MilkShape MS3D format filter.
- `src/libmm3d/smdfilter.cc`: SMD export filter.
- `src/libmm3d/model_anim.cc`: animation logic.
- `src/libmm3d/model_influence.cc`: bone/vertex influence logic.
- `src/libmm3d/model_texture.cc`: model material/texture logic.
- `src/tests/libmm3d/filter_ms3d_test.cc`: MS3D format tests.

The model core represents geometry as triangles and includes vertices, groups/material assignments, texture coordinates, joints, points, skeletal animation, frame animation and influence data. The MS3D filter implements both reading and writing, and its test suite performs load → save → reload comparisons against reference model files, including a weighted model. It supports MS3D file versions 3 and 4 and preserves several sub-version/extra metadata fields. The inspected reader also contains a TODO to verify the declared vertex count against the remaining file size, so our independent parser should add strict count/overflow/bounds checks rather than copying that behavior. The SMD filter explicitly identifies GoldSrc/GoldSource vertex format behavior and disables multiple influences for that target, but its `readFile` returns unsupported; the inspected implementation is an exporter, not a complete bidirectional SMD solution.

### Android implications

MM3D's data model is useful, but its OpenGL desktop drawing and Qt UI should not be imported as-is. We should implement a platform-neutral model representation and independent MS3D/SMD readers/writers, then render it through our Android viewport.

### License

The repository uses GNU GPL version 2 or, at the user's option, any later version. Directly copying or adapting its model core into the app would bring GPL obligations to the combined distributed work. For the first implementation, use the public format behavior and tests as reference material, write independent code, and do not copy MM3D source files. If we later decide to reuse the core, make that a conscious project-wide licensing decision.

## 4. TrenchBroom

Repository:
- https://github.com/TrenchBroom/TrenchBroom

TrenchBroom is a modern C++/Qt cross-platform Quake-engine level editor. Its documented strengths include 2D and 3D views, high-performance rendering, undo/redo, brush vertex editing, clipping, CSG operations, UV editing, entity definitions, model display and game configurations.

It is a strong reference for viewport and brush-editing behavior. However:
- The application is built around Qt and a desktop UI.
- The project is GPL-3.0.
- Its documented game support is Quake-family oriented; Half-Life support should not be assumed from the general Quake-engine description without inspecting the actual game configuration and format implementation.

Decision: study its interaction design and geometry algorithms, but do not directly import its code into the initial Android app.

## 5. studiomdl

Repository:
- https://github.com/fnky/studiomdl

The project compiles QC + SMD model sources into GoldSrc MDL. Its README says it builds with GCC/Clang and Make, but explicitly warns that its 64-bit build currently fails because structures do not use compatible data types. That is a serious blocker for Android arm64 and must be fixed and tested before any native build can be trusted.

Its repository includes the Half-Life 1 SDK license. The license text limits SDK use and distribution; it is not equivalent to a permissive MIT/BSD license. Treat it as a technical reference until legal compatibility with the intended app distribution is established.

## 6. Initial implementation decisions

| Area | Decision | Reason |
|---|---|---|
| Android UI | Kotlin + Android Views/Compose | Native lifecycle, storage access and touch interaction |
| Portable file core | C++17 or newer, no Qt dependency | Shared Android native code and host-side tests |
| Map authoring model | Independent MAP/brush/entity model | Avoid dependence on Windows/.NET editor types |
| BSP | Keep existing parser; expand typed lump readers after fixture coverage | BSP is compiled output, not the best authoring representation |
| Textures | Implement WAD3 reader and indexed/palette texture conversion | Required for both map editing and asset browsing |
| Model authoring | Independent triangle/group/material/skeleton/animation model | Supports MS3D/SMD/MDL without desktop UI coupling |
| MS3D | Implement parser/writer and golden tests | Directly targets MilkShape interchange |
| SMD | Implement GoldSrc-compatible parser and writer | MM3D's inspected SMD filter is write-only |
| MDL | Independent GoldSrc MDL reader first; compiler later | Safer to inspect assets before attempting rebuild |
| Rendering | OpenGL ES 3 renderer | Android-native 3D view without Qt/Veldrid |
| Compilation | Adapter interface; do not bundle restricted tool code by default | Allows future replaceable compiler backends |

## 7. Immediate next development milestone

The next coherent milestone should be the **MAP + WAD authoring foundation**, not more BSP lump scaffolding:

1. Parse and serialize Valve MAP text, including world/entity blocks, solids, faces, plane points and texture axes.
2. Represent brushes as face planes with stable IDs and material/UV parameters.
3. Add a WAD3 reader that enumerates texture entries and decodes miptex data/palette.
4. Add generated fixture tests and round-trip tests.
5. Connect the data model to the existing C++ core without importing desktop UI frameworks.

This gives the project an editable authoring format and texture source. BSP inspection remains useful for opening compiled maps, but MAP is the better basis for creating and editing brushes.

## 8. Additional implementation observations

- Hammertime's GoldSource project and the Sledge editor project both target Windows-specific .NET frameworks. The editor project directly references `System.Windows.Forms`, `System.Drawing` and other desktop APIs. This confirms that only isolated algorithms/data concepts are plausible candidates for porting; its UI and runtime stack are not.
- Hammertime's format adapter maps MAP face data into editor faces, including plane, winding, texture name, U/V axes, scale, shift and rotation. It reconstructs brush polygons from face planes using a polyhedron operation. This is a useful behavioral reference, but our MAP model should retain the original plane points and texture projection values so serialization does not depend on a lossy reconstruction.
- MM3D's MS3D reader uses the `MS3D000000` signature, accepts versions 3 and 4, reads vertices/triangles/groups/materials/joints/keyframes, validates triangle vertex indices and flips the T texture coordinate. The corresponding tests show round-trip behavior is an important quality bar.
- MM3D's SMD exporter writes nodes, skeleton frames and triangles, handles a default root joint for unrigged meshes, and explicitly handles GoldSrc's single-influence vertex convention. We should write a parser for SMD independently rather than treating this exporter as a bidirectional codec.

## 9. Audit limitations

This is a source-tree and targeted-file review, not a full build or line-by-line audit of every dependency. No external repository has been copied into GoldSrc Studio. No Android build or APK has been produced by this audit.
