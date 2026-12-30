<!--
  Copyright 2026 BamboUI Contributors

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0

  Unless required by applicable law or agreed to in writing, software
  distributed under the License is distributed on an "AS IS" BASIS,
  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
  See the License for the specific language governing permissions and
  limitations under the License.

  SPDX-License-Identifier: Apache-2.0
-->

<p align="center">
  <img src="assets/branding/bambooui.svg" alt="BamboUI logo" width="96" height="96">
</p>

<h1 align="center">BamboUI</h1>

<p align="center">
  A native, GPU-rendered C++20 UI framework with its own WebGPU renderer, layout engine, text shaping and component registry.
</p>

<p align="center">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-Apache--2.0-blue.svg" alt="License: Apache-2.0"></a>
  <a href="https://en.cppreference.com/w/cpp/20"><img src="https://img.shields.io/badge/C%2B%2B-20-00599C.svg" alt="C++20"></a>
  <a href="docs/en/architecture/renderer.md"><img src="https://img.shields.io/badge/renderer-WebGPU-2f5a2d.svg" alt="Renderer: WebGPU"></a>
  <a href="https://bamboui.art/docs"><img src="https://img.shields.io/badge/docs-bamboui.art%2Fdocs-0e361e.svg" alt="Documentation"></a>
</p>

## What is BamboUI?

BamboUI is a native UI library in **C++20** with a fluent, Tailwind-flavoured API and a 100% GPU renderer on **WebGPU** (Dawn). It has no Rust, no virtual DOM and no markup macros: you write C++, chain calls on by-value handles, and the core paints rounded rects, text, images and icons in one instanced pass.

One shared library contains the renderer, layout engine, text stack, animation runtime and component registry. Components are folders with data manifests, not core `switch` cases; adding one touches no core file.

```cpp
#include <bamboo/bamboo.hpp>

using namespace bamboo;

Element view(Ui& ui) {
    const Theme& t = ui.theme();
    Element surface = ui.components().create(
        "base", ui, Props{}.set("padding", 32.0).set("gap", 12.0));
    Element title = ui.components().create(
        "text", ui, Props{}.set("value", "Hola, **BamboUI**").set("size", 28.0));
    title.text_color(t.fg);
    surface.child(title);
    return surface;
}

int main() {
    WindowOptions options;
    options.title = "Hola, BamboUI";
    options.width = 800;
    options.height = 500;
    return App::run(options, Theme::dark(), view);
}
```

<p align="center">
  <img src="examples/gpu_showcase/screenshots/showcase-01-surfaces.png" alt="BamboUI GPU showcase: React Bits backgrounds, Canvas2D and Scene3D" width="49%">
  <img src="examples/anim_gallery/screenshots/01_overview.png" alt="BamboUI animation gallery with real component interactions" width="49%">
</p>

<p align="center"><sub>Examples from this repository: <code>examples/gpu_showcase</code> and <code>examples/anim_gallery</code>.</sub></p>

### Apps built with BamboUI

Real native apps running on BamboUI (captured from the showcase on the website):

<p align="center">
  <img src="assets/screenshots/apps/app-bambocord.png" alt="BamboCord: Discord-style desktop client built with BamboUI" width="49%">
  <img src="assets/screenshots/apps/app-scrakk-studio.png" alt="Scrakk Studio: native C++ code editor built with BamboUI" width="49%">
</p>
<p align="center">
  <sub><strong>BamboCord</strong> — Discord-style client on RustCord's backend · <strong>Scrakk Studio</strong> — native C++ editor</sub>
</p>
<p align="center">
  <img src="assets/screenshots/apps/app-luxurycam.png" alt="LuxuryCam: native screen recorder built with BamboUI" width="49%">
  <img src="assets/screenshots/apps/app-virbo.png" alt="Virbo Native: TTS and virtual microphone studio built with BamboUI" width="49%">
</p>
<p align="center">
  <sub><strong>LuxuryCam</strong> — 1080p60 screen recorder with VAAPI/x264 · <strong>Virbo Native</strong> — TTS and virtual microphone studio</sub>
</p>
<p align="center">
  <img src="assets/screenshots/apps/app-libertychat.png" alt="LibertyChatPersonal: social client built with BamboUI" width="49%">
</p>
<p align="center">
  <sub><strong>LibertyChatPersonal</strong> — friends, requests, presence and direct messages</sub>
</p>

## Design goals

- **Fast by construction.** A single WebGPU render pass draws instanced SDF rects, glyphs, images and triangles per layer, with analytic anti-aliasing and a persistent `PipelineCache`. Startup and frame counters are exposed through `BAMBOO_BENCH=1`.
- **Native C++20, familiar layout.** Flexbox with CSS-compatible shrink, grow/basis, wrap, min/max, aspect-ratio, auto margins, relative/absolute positioning, block and grid layouts — all written as C++ method calls that read like Tailwind classes.
- **Declarative views, explicit state.** `view(Ui&)` stays a pure function of UI + host state. State lives in `Ui::state()` or `Signal<T>` (and survives hot-reload); the retained scene classifies changes into paint-only, incremental layout and structural updates, and typed bindings update nodes in place.
- **Components are data, not core code.** A component is a `components/<id>/` folder with `data/component.json` (identity, version, prop schema, defaults) plus `api/`, `syntax/`, `logic/` and `ui/`. CMake discovers every folder, embeds its manifest and pairs it with one C entry point; `ComponentRegistry` applies defaults and distributes props.
- **One renderer, inspectable and embeddable.** Dawn targets Vulkan, D3D12, Metal and `emdawnwebgpu` from the same WGSL shaders. The same library can run standalone, embed offscreen in another renderer (including headless), or expose a pure C ABI.

## What's inside

| Area | What ships today | Docs |
| --- | --- | --- |
| **Window & app loop** | GLFW window with native or custom titlebar, DPI/input/clipboard, global shortcuts, drag-and-drop, scroll and focus handling. Linux X11/Wayland (Dawn/Vulkan) and native Windows MSVC (Dawn/D3D12, DXGI display-GPU selection, disk pipeline cache) builds are in the tree; an experimental first step toward macOS (GLFW Cocoa + Dawn Metal) is available but not yet fully stable, and the macOS app-identity backend is guarded. | [Quick start](docs/en/getting-started/quickstart.md) · [Events](docs/en/guides/events.md) |
| **WebGPU renderer** | Dawn/WebGPU, WGSL/SPIR-V shaders, instanced SDF rects with per-corner radius/border/shadow, FreeType + HarfBuzz + ICU text, image/glyph/triangle batches, blur passes, baked glyph atlas, analytic AA (no MSAA) and Linux Vulkan ICD selection. | [Renderer](docs/en/architecture/renderer.md) · [Architecture](docs/en/architecture/overview.md) |
| **Layout & retention** | Flex, block and grid; CSS-compatible shrink; `fit_content()`; retained scene with paint/layout/structural classification; incremental subtree relayout inside fixed boxes; `Element::bind_*` live bindings and explicit damage. | [Layout](docs/en/guides/layout.md) · [Retained updates](docs/en/guides/retained-updates.md) · [Paint-only guide](docs/en/guides/paint-only-guide.md) |
| **Components** | **39** component folders discovered from `data/component.json`: base, text, input, multilineinput, code editor, markdown, button, checkbox, switch, slider, select, colorpicker, containers, contextmenu, overlay, tooltip, titlebar, scroll, resize, drag-and-drop, dynamic image, GIF viewer, image container, icon, shapes, native surface, terminal, effects and more. | [Component index](docs/en/components/README.md) · [Creating a component](docs/en/components/creating-a-component.md) |
| **Animations** | **116** JSON clips embedded by CMake: 79 state/hover/press/click/entrance/loop clips plus 37 CSS schema v2 clips covering layout, auto sizes, scroll timelines, 3D transforms, filter chains, clip-path and animated gradients. | [Animations](docs/en/guides/animations.md) · [CSS animations](docs/en/guides/css-animations.md) · [Catalog](docs/en/guides/animations-catalog.md) |
| **GPU layer & effects** | Public `bamboo::gpu` wrapper (resources, WGSL diagnostics, `PipelineCache`, custom passes, offscreen targets, shared texture import), data-driven WGSL shader surfaces with multipass ping-pong state and pointer springs, native Canvas2D, Scene3D (depth, lights, materials, instancing), WGSL post-effect chains and `InstancedShapes` analytic AA. | [GPU layer](docs/en/guides/gpu-layer.md) · [Shader surfaces](docs/en/guides/shader-surfaces.md) · [Canvas2D](docs/en/guides/canvas-2d.md) · [Scene3D](docs/en/guides/scene-3d.md) |
| **Native surfaces & shared textures** | Embed external native plugins (`.so`/`.dll`/`.dylib`) as nodes: pure C ABI (`bamboo_native_plugin_query`), `NativeModule`/`NativeSurface`, PIXELS, DMA-BUF/EGLImage/DXGI/IOSurface shared textures, Canvas2D vector primitives, a C GPU command table and input/IME/focus forwarding. | [Native surfaces](docs/en/guides/native-surfaces.md) |
| **React Bits ports** | **8** 1:1 React Bits backgrounds (Aurora, Plasma, Orb, Galaxy, RippleGrid in WGSL; DotGrid, Particles, Waves in Canvas2D) and **5** ported components (Aurora, TiltedCard, ShinyText, CountUp, SpotlightCard), with sources, real defaults and limits documented per manifest. | [Porting React Bits](docs/en/guides/porting-reactbits.md) |
| **IME & text input** | Modular `bamboo::ime` service/backend contract, data-driven `ImeConfig`, real Linux IBus backend over D-Bus/GIO, inline theme-token preedit in input/multilineinput/code_editor, commit-only terminal, undo/redo and surrounding text. XIM/Windows/macOS are scaffolded; deterministic `fake` backend for tests. | [IME guide](docs/en/guides/input-ime.md) |
| **App identity & icons** | One `app.bamboo.json` manifest, embedded runtime identity and CMake `bamboo_iconpack` artifacts (`.desktop`, metainfo, hicolor, `.ico`, `.icns`, `.rc`, `Info.plist`), runtime backends for X11/Wayland/Win32/macOS and XDG user install/remove. IconProbe and LuxuryCam are pilots. | [App identity](docs/en/guides/app-icon-identity.md) · [Español](docs/es/guides/app-icon-identity.md) |
| **Tooling** | Hot-reload via module build-and-swap (in-process Clang/LLVM REPL on Linux, Ninja + mtime watch on native Windows); DevTools inspector in its own process with tree/picker/layout overlay/console; `bui` Porter CLI for HTML/CSS → C++; `bench.py` / `fairbench.sh`; headless `Embedded::offscreen`; pure C ABI in `bamboo/embedded_c.h`. | [Hot-reload](docs/en/guides/hot-reload.md) · [Devtools](docs/en/guides/devtools.md) · [Porter](docs/en/guides/porter.md) · [Embedding](docs/en/guides/embedding.md) |

## Status

BamboUI is **usable today for real applications**: it ships 39 components, animations, GPU effects, IME, app identity tooling, tests, benchmarks and documentation generated from the tree, and it already powers real apps. Development is active and releases follow the project changelog, so check the [changelog](docs/changelog/README.md) for what changed between versions.

**Known limits** (kept in the docs and code):

- Window and GPU backends in the tree: **Linux** (GLFW X11/Wayland + Dawn/Vulkan) and **Windows** (native MSVC + Dawn/D3D12, plus Linux-to-Windows cross-build), plus an **experimental macOS** Cocoa/Metal step (not yet fully stable); the published benchmarks were measured on Linux.
- No MSAA: anti-aliasing is analytic via SDF coverage.
- `clip()` is parsed but not enforced; draw order is rects-then-glyphs per frame.
- Incremental layout reuses fixed-box branches; structural changes outside fixed boxes fall back to full layout. Normal apps use retained bindings and the automatic update path; `request_paint()` remains an advanced escape hatch and legacy rebuild is the correctness fallback.
- Porter translates **UI**, not JavaScript behavior, and declares every CSS gap explicitly. React Bits ports document their exact mappings and limits.

See [docs/en/README.md](docs/en/README.md) for the full map, reading paths and honest limits.

## Quick start

Requirements: CMake ≥ 3.22, Ninja, a C++20 compiler, GLFW 3, HarfBuzz, FreeType, ICU and Dawn (downloaded automatically when missing). Python 3 is optional for benchmarks; Clang/LLVM enables the in-process hot-reload REPL.

```bash
git clone https://github.com/Scrakk-Team/bamboui.git
cd bamboui
./build.sh --linux
./build/bamboo_text_example
```

Manual CMake works too:

```bash
cmake -S . -B build -G Ninja
cmake --build build -j8
ctest --test-dir build --output-on-failure
```

The repository ships a platform driver for both host targets:

```bash
./build.sh --linux          # libbamboo.so -> build/
./build.sh --windows        # bamboo.dll (cross from Linux) -> build-win-msvc/
./build.sh --both --test    # both + headless test suites
```

On a Windows host, the native MSVC driver builds the DLL and all examples without pkg-config, xwin or Wine:

```powershell
.\build-windows.ps1              # bamboo.dll + examples -> build-win-msvc/
.\build-windows.ps1 -Clean
.\build-windows.ps1 -Tests       # run ctest
```

It needs Visual Studio 2022 C++ Build Tools, CMake, Ninja, Dawn for Windows in `third_party/dawn-win`, and vcpkg packages `icu glfw3 freetype "harfbuzz[freetype]" libwebp tiff` for the `x64-windows-static-md` triplet under `.win-deps/vcpkg`.

`--windows` (bash) cross-compiles from Linux with clang in MSVC mode and needs the toolchain in `.win-deps/` plus `third_party/dawn-win/`. Full steps for both Windows paths are in [installation](docs/en/getting-started/install.md). Dawn resolution is controlled by `BAMBOO_DAWN_MODE=local|download|system`; `libbamboo.so` bundles Dawn, GLFW, HarfBuzz, the glyph atlas and the default font so consumers link one library.

Explore the examples: `examples/gpu_showcase` (React Bits backgrounds, Canvas2D, Scene3D, effects), `examples/anim_gallery` (all animation clips), `examples/border_resize`, `examples/text`, `examples/snake`, `examples/effects_lab` and the benchmark apps.

## Embedding in another window or renderer

`Embedded::offscreen(theme, build)` renders into an offscreen Dawn texture and returns premultiplied RGBA you composite inside your own window with your own API — no GLFW ownership, no surface, works headless. `Embedded::overlay` and `Embedded::attach` cover floating and hosted-window modes; input is forwarded with `set_pointer`, `set_mouse_down` and `set_wheel`.

```cpp
#include <bamboo/core/embedded.hpp>

auto ui = bamboo::Embedded::offscreen(bamboo::Theme::dark(),
    [](bamboo::Ui& ui) { return view(ui); });

auto rgba = ui->render(800, 500);  // premultiplied RGBA, composite it yourself
```

A pure C ABI (`bamboo_embedded_create/render/pointer/mouse/destroy` in `<bamboo/embedded_c.h>`) lets any native host use `libbamboo` without C++ or GLFW. See [Embedding](docs/en/guides/embedding.md).

## Docs

- **[Documentation index](docs/en/README.md)** · **[Español](docs/es/README.md)** · **[Docs site](https://bamboui.art/docs)** · **[Website](https://bamboui.art)**
- **Get started:** [Installation](docs/en/getting-started/install.md) · [Quick start](docs/en/getting-started/quickstart.md) · [Your first app](docs/en/getting-started/your-first-app.md) · [Project structure](docs/en/getting-started/project-structure.md)
- **Reference:** [C++ API](docs/en/reference/cpp-api.md) · [Element API](docs/en/reference/element-api.md) · [Manifests](docs/en/reference/manifests.md) · [Environment variables](docs/en/reference/environment-variables.md)
- **Architecture:** [Overview](docs/en/architecture/overview.md) · [Renderer](docs/en/architecture/renderer.md) · [Layout and text](docs/en/architecture/layout-and-text.md) · [Component system](docs/en/architecture/component-system.md)
- **Contributing:** [Development setup](docs/en/contributing/setup.md) · [Architecture rules](docs/en/contributing/architecture-rules.md)

### Benchmarks

Measured comparisons with identical apps on the same Linux/X11 machine (Intel Core i3-3240, Intel HD Graphics 2500, Linux 6.8): the 25-card / 32-bar 60 Hz dashboard and the 383-element / depth-12 deep-tree scene.

- **Dashboard:** [BamboUI vs GPUI](docs/en/benchmarks/vs/gpui/gpui.md) · [vs egui](docs/en/benchmarks/vs/egui/egui.md) · [vs iced](docs/en/benchmarks/vs/iced/iced.md) · [vs Rune](docs/en/benchmarks/vs/rune/rune.md)
- **Deep tree:** [vs GPUI](docs/en/benchmarks/vs/gpui/gpui_03.md) · [vs egui](docs/en/benchmarks/vs/egui/egui_03.md) · [vs iced](docs/en/benchmarks/vs/iced/iced_03.md) · [vs Rune](docs/en/benchmarks/vs/rune/rune_03.md)
- **Methodology:** [Benchmarks guide](docs/en/guides/benchmarks.md) · [v4 modes and scenes](docs/en/benchmarks/v4-modos.md)

## Use it with your agent

Point your coding agent at this repository and the [documentation index](docs/en/README.md). Start from a small example ([`examples/text`](examples/text), [`examples/border_resize`](examples/border_resize) or [`examples/anim_gallery`](examples/anim_gallery)), keep the view a pure function of UI + state, and let it check its work headlessly with `Embedded::offscreen` or `BAMBOO_BENCH=1`; DevTools and the Porter CLI are there when it needs a picker or a web-to-C++ port.

> Build me a \<thing\> with BamboUI (github.com/Scrakk-Team/bamboui). Start from examples/text and docs/en/getting-started/quickstart.md, keep the view declarative, and verify it headlessly.

## Contributing

Bug reports, docs fixes, examples and pull requests are welcome. Read the [architecture rules](docs/en/contributing/architecture-rules.md) before changing the core: components live in `components/<id>/`, prop tables in `docs/en/components/<id>.md` mirror their `data/component.json`, and C++ examples should compile against the current tree.

```bash
./build.sh --linux --test
```

For new components, follow [Creating a component](docs/en/components/creating-a-component.md); for docs, keep every code example checked against the source.

## License

BamboUI is free and open source under **[Apache-2.0](LICENSE)**. Bundled third-party assets keep their own licenses: the React Bits 1:1 ports are MIT + Commons Clause v1.0 (© David Haz, cited in each manifest and docs page), bundled fonts ship with their OFL license texts in `assets/fonts/`, and Dawn is BSD-3-Clause.
