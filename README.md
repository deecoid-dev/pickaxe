# Pickaxe

Pickaxe is a small, brush-first map editor for Quake and GoldSource (Half-Life)
`.map` files. It is built with Win32, Dear ImGui and a fixed-function OpenGL 2
renderer, so it has no heavyweight engine or shader dependencies.

The focus is deliberately narrow: draw boxes, apply textures and save clean
Valve 220 `.map` files without digging through a wall of unrelated options.

![Pickaxe editor](docs/screenshot.png)

## Features

- **Brush creation** - pick the Box tool (`B`), drag a footprint in the Top
  view, and Pickaxe creates a six-sided brush at the configured base Z/height.
- **Selection and editing** - click a brush in the Top view or a face in the
  textured 3D view. Move brushes on the grid, duplicate (`Ctrl+D`), delete
  (`Delete`), or frame them (`F`).
- **Texture workflow** - import images (`Ctrl+I`, `File > Import Textures`, or
  drag-and-drop), click a texture, then apply it to a selected face or the
  whole brush (`Ctrl+T`). Fit, reset UV, or make a selection bare.
- **Texture library** - images are copied into `<exe>/textures`, scanned
  recursively at startup, and resolved case-insensitively by texture stem.
  PNG is the primary format; the loader also accepts JPG, TGA, BMP, GIF, PSD,
  HDR and PNM through stb_image.
- **Map I/O** - reads Valve 220 and classic Quake side syntax and always writes
  Valve 220. Entities and key/value pairs are preserved.
- **Dual viewport** - a quick Top (2D) view for geometry plus a textured 3D
  view with a fly camera. The splitter between them can be dragged.
- **Lean UI** - dark Hammer-inspired layout, English interface, keyboard-first
  workflow, status feedback and unsaved-change protection.

## Requirements

- Windows 10 or 11. (Windows 7 is not supported!!)
- A C++20 compiler and CMake 3.20+.
- OpenGL 2.1-capable graphics drivers (virtually all desktop GPUs).
- MinGW-w64 (tested with GCC 16.2), Ninja 1.13 and CMake 4.4 are what the
  current build has been validated with. MSVC should also work.

## Build

Using the helper script:

```powershell
.\build.ps1
```

Or manually:

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

The executable is written to `build/Pickaxe.exe`. Bundled textures and the
example map are copied next to it automatically.

Run it with the demo map:

```powershell
.\build\Pickaxe.exe examples\demo.map
```

## Controls

| Action | Shortcut |
| --- | --- |
| New / open / save map | `Ctrl+N`, `Ctrl+O`, `Ctrl+S` |
| Save as | `Ctrl+Shift+S` |
| Import textures | `Ctrl+I` |
| Apply active texture | `Ctrl+T` |
| Duplicate / delete brush | `Ctrl+D`, `Delete` |
| Select / Box tool | `V`, `B` |
| Frame selection / frame all | `F`, `Home` |
| Cancel drag or deselect | `Esc` |

Top view:

- Middle-drag, right-drag or `Alt`+left-drag pans.
- Mouse wheel zooms around the cursor.
- With the Box tool, left-drag creates a brush.
- With the Select tool, left-drag moves a brush on the grid.

3D view:

- Hold the right mouse button and move to look around.
- `W/A/S/D` flies, `Q/E` moves down/up, `Shift` flies faster.
- Mouse wheel dollies forward/back.
- Left click selects the brush face under the cursor.

The full cheat sheet is available in `Help > Controls`.

## Map and texture notes

- Brush faces use the standard texture axis syntax. Both Valve 220
  (`[ uaxis ] [ vaxis ] rotation uScale vScale`) and classic Quake sides are
  parsed; files are always saved as Valve 220.
- Patches, displacements and other non-brush geometry are intentionally out of
  scope. Pickaxe is a brush editor, not a full TrenchBroom replacement.
- Texture names are resolved by file stem, case-insensitively. `brick01.png`
  satisfies a face that references `brick01`, `BRICK01`, or
  `textures/brick01`.
- Unknown face textures display the built-in magenta **Missing** texture. The
  **Bare** texture is used for untextured faces.
- The texture library lives next to the executable (`textures/`), so the editor
  can be moved as a folder together with its assets.

## Project layout

```
src/        editor, Win32 platform layer, renderer, map and texture core
tests/      map parser/writer and geometry regression tests
assets/     bundled sample textures and their generator script
examples/   demo.map used for smoke testing and screenshots
tools/      demo-map generator and PowerShell UI smoke tests
vendor/     Dear ImGui and stb_image
```

## Tests and smoke checks

Run the core tests:

```powershell
ctest --test-dir build --output-on-failure
```

or directly:

```powershell
.\build\pickaxe_tests.exe
```

The `tools` folder contains Windows-only PowerShell helpers used during
development:

- `screenshot.ps1` opens the editor with a map and captures the client area.
- `interact_test.ps1` draws a brush and applies a texture with real mouse and
  keyboard input.
- `save_test.ps1` edits a temporary copy of the demo map, saves it, and checks
  the resulting `.map`.
- `modal_test.ps1` verifies the unsaved-changes confirmation flow.

## Known limitations

- No undo/redo yet.
- Entity creation/editing is not exposed in the UI; existing entities and their
  key/value pairs are preserved on load/save.
- Convex brush geometry is assumed. Invalid brushes are ignored by picking and
  rendering.
- Patches and displacements are not supported.

## Third-party code

- [Dear ImGui](https://github.com/ocornut/imgui) (MIT)
- [stb_image](https://github.com/nothings/stb) (public domain / MIT)
