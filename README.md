<div align="center">

# Pickaxe

**A small, brush-first `.map` editor for Quake and GoldSource (Half-Life).**

![Platform](https://img.shields.io/badge/platform-Windows%2010%20%7C%2011-0078D6?style=flat-square&logo=windows&logoColor=white)
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square&logo=cplusplus&logoColor=white)
![UI](https://img.shields.io/badge/UI-Dear%20ImGui-ea6b6b?style=flat-square)
![Renderer](https://img.shields.io/badge/renderer-OpenGL%202.1-5586A4?style=flat-square&logo=opengl&logoColor=white)

</div>

![Pickaxe editor](docs/screenshot.png)

## Overview

Pickaxe is a small, brush-first map editor for Quake and GoldSource (Half-Life) `.map` files. It is built with Win32, Dear ImGui and a fixed-function OpenGL 2 renderer, so it has no heavyweight engine or shader dependencies.

The focus is deliberately narrow: draw boxes, apply textures and save clean Valve 220 `.map` files without digging through a wall of unrelated options.

## Table of contents

- [Features](#features)
- [Requirements](#requirements)
- [Build](#build)
- [Controls](#controls)
- [Map and texture notes](#map-and-texture-notes)
- [Project layout](#project-layout)
- [Tests and smoke checks](#tests-and-smoke-checks)
- [Known limitations](#known-limitations)
- [Third-party code](#third-party-code)

## Features

- **Brush creation**: pick the Box tool (`B`), drag a footprint in the Top view, and Pickaxe creates a six-sided brush at the configured base Z/height.
- **Selection and editing**: click a brush in the Top view, a face in the textured 3D view, a patch, or an entity marker. Move selections on the grid with the Select or Move tool, rotate them in place, duplicate them (`Ctrl+D`), delete them (`Delete`), or frame them (`F`). Concave and invalid brushes stay renderable and pickable using the faces that can still be reconstructed.
- **Undo and redo**: every geometry, texture, UV, entity, patch and displacement edit is reversible with `Ctrl+Z`, `Ctrl+Y` or `Ctrl+Shift+Z`. History is unlimited and stores compact before/after item deltas instead of full document snapshots.
- **Transform gizmos**: the Move tool (`M`) shows X/Y/Z arrows and an XY handle in the 3D view; the Rotate tool (`R`) shows axis rings. Both snap to the grid, and rotation uses 15-degree steps (`Shift` for finer control). Gizmos work on brushes, patches and entities; entity transforms move attached brush/patch geometry with the entity origin.
- **Texture workflow**: import images (`Ctrl+I`, `File > Import Textures`, or drag-and-drop), click a texture, then apply it to a selected face, brush or patch (`Ctrl+T`). Fit, reset UV, or make a selection bare.
- **Texture library**: images are copied into `<exe>/textures`, scanned recursively at startup and resolved case-insensitively by texture stem. PNG is the primary format; the loader also accepts JPG, TGA, BMP, GIF, PSD, HDR and PNM through `stb_image`.
- **Entity spawning and properties**: press `Ctrl+E` (or `Tools > Spawn Entity`) to spawn a point entity anywhere. Type any class name manually or pick a template from Half-Life 1, Quake or Half-Life 2. Entity markers are visible in both views and can be selected, dragged on the grid in the Top view, moved with the 3D gizmo, renamed or deleted. The right panel edits the class name, origin and arbitrary key/value properties (add, rename, edit, delete). Any selected world brush can be turned into a `func_wall` brush entity or moved back to worldspawn.
- **Patches and displacements**: Quake `patchDef2`/`patchDef3` Bezier patches are parsed, tessellated, rendered, pickable and saved; create a default 3x3 patch from the toolbar, apply/fit textures, duplicate, move, rotate or delete it. Valve-style `dispinfo` blocks on brush faces are parsed and saved, rendered as tessellated meshes, pickable, and editable from the face panel (create, raise/lower, scale, reset, remove). Unknown dispinfo rows are preserved.
- **Map I/O**: reads Valve 220 and classic Quake side syntax plus patches and displacements, and always writes Valve 220. Entities, key/value pairs, patches, displacements and unknown entity properties are preserved.
- **Dual viewport**: a quick Top (2D) view for geometry plus a textured 3D view with a fly camera. The splitter between them can be dragged.
- **Lean UI**: dark Hammer-inspired layout, English interface, keyboard-first workflow, status feedback and unsaved-change protection.

## Requirements

- Windows 10 or 11.
- A C++20 compiler and CMake 3.20+.
- OpenGL 2.1-capable graphics drivers (virtually all desktop GPUs).

The current build has been validated with MinGW-w64 (GCC 16.2), Ninja 1.13 and CMake 4.4. MSVC should also work.

## Build

Clone the repository and run the helper script:

```powershell
git clone https://github.com/deecoid-dev/pickaxe.git
cd pickaxe
.\build.ps1
```

The script configures a Release build with Ninja when available, builds Pickaxe and runs the core tests. Pass `-NoTests` to skip the test run.

Or build manually:

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Omit `-G Ninja` if you prefer another CMake generator.

The executable is written to `build/Pickaxe.exe`. Bundled textures and the example map are copied next to it automatically.

Run it with the demo map:

```powershell
.\build\Pickaxe.exe examples\demo.map
```

Or launch `build\Pickaxe.exe` directly to start with an empty editor.

## Controls

| Action | Shortcut |
| --- | --- |
| New / open / save map | `Ctrl+N`, `Ctrl+O`, `Ctrl+S` |
| Save as | `Ctrl+Shift+S` |
| Undo / redo | `Ctrl+Z`, `Ctrl+Y` or `Ctrl+Shift+Z` |
| Import textures | `Ctrl+I` |
| Apply active texture | `Ctrl+T` |
| Spawn entity by class name | `Ctrl+E` |
| Duplicate brush, patch or entity / delete selection | `Ctrl+D`, `Delete` |
| Select / Box / Move / Rotate tool | `V`, `B`, `M`, `R` |
| Frame selection / frame all | `F`, `Home` |
| Cancel drag or deselect | `Esc` |

### Top view

- Middle-drag, right-drag or `Alt`+left-drag pans.
- Mouse wheel zooms around the cursor.
- With the Box tool, left-drag creates a brush.
- With the Select or Move tool, left-drag moves a brush, patch or entity on the grid.
- With the Rotate tool, drag around a brush to rotate it around Z in 15-degree steps (`Shift` uses 1-degree steps).

### 3D view

- Hold the right mouse button and move to look around.
- `W/A/S/D` flies, `Q/E` moves down/up, `Shift` flies faster.
- Mouse wheel dollies forward/back.
- Left click selects the brush face under the cursor.
- With the Move tool, drag an X/Y/Z arrow or the center XY handle.
- With the Rotate tool, drag one of the axis rings.

The full cheat sheet is available in `Help > Controls`.

## Map and texture notes

- Brush faces use the standard texture axis syntax. Both Valve 220 (`[ uaxis ] [ vaxis ] rotation uScale vScale`) and classic Quake sides are parsed; files are always saved as Valve 220.
- Patches (`patchDef2`/`patchDef3`) are tessellated with Bezier subdivision and rendered as textured triangle meshes. Displacements are stored on brush faces as `dispinfo` blocks and rendered from a power-sized vertex grid; the editor rebuilds their meshes from the face plane and displacement offsets.
- Brush geometry is reconstructed by half-space clipping rather than requiring a clean convex triple-plane intersection. Faces that cannot form a polygon fall back to their three defining points, so invalid brushes still show what could be built.
- Texture names are resolved by file stem, case-insensitively. `brick01.png` satisfies a face that references `brick01`, `BRICK01` or `textures/brick01`.
- Unknown face textures display the built-in magenta **Missing** texture. The **Bare** texture is used for untextured faces.
- Point entities are stored as normal `.map` entities with `classname` and `origin` properties. Templates only fill the class name field; any class name can be entered by hand.
- The texture library lives next to the executable (`textures/`), so the editor can be moved as a folder together with its assets.

## Project layout

| Path | Contents |
| --- | --- |
| `src/` | Editor, Win32 platform layer, renderer, map and texture core |
| `tests/` | Map parser/writer and geometry regression tests |
| `assets/` | Bundled sample textures and their generator script |
| `examples/` | `demo.map`, used for smoke testing and screenshots |
| `tools/` | Demo-map generator and PowerShell UI smoke tests |
| `vendor/` | Dear ImGui and `stb_image` |
| `docs/` | Screenshot used in this README |

## Tests and smoke checks

Run the core tests with CTest:

```powershell
ctest --test-dir build --output-on-failure
```

Or run the test executable directly:

```powershell
.\build\pickaxe_tests.exe
```

The `tools/` folder contains Windows-only PowerShell helpers used during development:

| Script | Purpose |
| --- | --- |
| `screenshot.ps1` | Opens the editor with a map and captures the client area |
| `interact_test.ps1` | Draws a brush and applies a texture with real mouse and keyboard input |
| `save_test.ps1` | Edits a temporary copy of the demo map, saves it and checks the resulting `.map` |
| `modal_test.ps1` | Verifies the unsaved-changes confirmation flow |
| `transform_test.ps1` | Moves and rotates a brush with the 3D gizmos, then verifies undo/redo by comparing saved `.map` snapshots |
| `history_test.ps1` | Creates, textures and deletes a brush, then checks undo, redo and Escape cancellation against saved `.map` snapshots |
| `hero_shot.ps1` | Regenerates `docs/screenshot.png` |

## Known limitations

- Undo history is unlimited, but still grows with the number of edits. Each entry stores only the changed items, so memory use depends on how much geometry each edit touches rather than on the whole map size.
- Patch editing is intentionally basic: you can create a default 3x3 patch, apply/fit textures, duplicate, move, rotate and delete it, but control points are not draggable in the viewport yet. Patch `patchDef3` explicit subdivisions are parsed and saved, while newly created patches use the default subdivision.
- Displacement editing works on the whole selected face (power 1-4, uniform raise/lower, scale and reset). Per-vertex sculpting, alpha blending visuals and automatic sewing of adjacent displacements are not implemented; stored alpha/triangle-tag data is preserved on save.
- Brush reconstruction handles concave polygons via ear-clipping triangulation and keeps invalid brushes renderable/pickable, but malformed geometry is not validated against a BSP compiler; what you see is the best polygon set that could be built from the planes.
- Entity support covers point entities, arbitrary key/value editing, and assigning/creating brush entities (`func_wall`) with attached brushes/patches. There is no entity class browser or per-class property validation.

## Third-party code

| Library | License |
| --- | --- |
| [Dear ImGui](https://github.com/ocornut/imgui) | MIT |
| [stb_image](https://github.com/nothings/stb) | Public domain / MIT |
