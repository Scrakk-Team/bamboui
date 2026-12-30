---
title: "Environment variables"
group: reference
order: 40
summary: "Every BAMBOO_* the runtime or CMake actually reads and in which file: diagnostics, benchmarks, devtools, icons, blur, and build options."
---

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

> 🌐 [Leer en español](../../es/reference/environment-variables.md)

# Environment variables

Two different families live under the same prefix and should not be mixed:
**process environment variables** (read by the binary with getenv at
runtime) and **CMake cache variables** (read by configuration at
build time). Both lists come from searching for the names in the tree.

## Runtime (getenv)

### Diagnostics and traces

| Variable | Where | What it does |
| --- | --- | --- |
| `BAMBOO_CLICK_TRACE` | `src/core/app.cpp`, `src/input/input.cpp` | Click forensics: every press/release is logged with the dispatch branch. |
| `BAMBOO_FRAME_LOG` | `src/core/app.cpp` | `[frame] t/dt/cpu/nodes/gen` line per frame and `[render] wall/cpu` per render; useful for scroll pacing and rebuilds. |
| `BAMBOO_FPS_LOG` | `src/core/app.cpp` | Every ~60 presented frames prints `[fps]`: sustained fps, mean ms, and averages of text/paint/blur/present/snap/draws/textcalls. |
| `BAMBOO_REBUILD_TRACE` | `src/core/app.cpp` | `[rebuild] gen/nodes/build/layout/scroll/mode/class/roots/dirty` line per tree reconstruction (`mode=skip/incremental/full`, `class=paint/layout/structural/global`). |
| `BAMBOO_UPDATE_TRACE` | `src/core/app.cpp` | `[update] bindings/resolve/damage/layout` line per retained-binding tick. |
| `BAMBOO_BINDING_TRACE` | `src/core/bindings.cpp` | Breakdown by type (apply/reduce, text/bounds/style) of binding evaluation. |
| `BAMBOO_DAMAGE_DEBUG` | `src/render/renderer.cpp` | Dumps per frame whether the render was partial/full, reason, damage rects, covered area, and `update=<mode>`. |
| `BAMBOO_RENDER_LOG` | `src/render/renderer.cpp` | Render timings per phase (snap/paint/encode/submit/total). |
| `BAMBOO_SCROLL_TRACE` | `src/core/app.cpp`, `src/gpu/dawn/context.cpp` | Wheel trace, smooth steps, and scroll frame summary (draw/paint/blur/draws). |
| `BAMBOO_SCROLL_DEBUG` | `src/core/embedded.cpp` | Scroll dump in embedded mode. |
| `BAMBOO_LAYOUT_DEBUG` | `src/layout/layout.cpp` | Flex overflow diagnostic: `0` turns it off, `1` warns `[overflow]` when real overflow remains after shrink, `2` adds per-item detail and overflows that shrink resolved. Without the variable: level `1` in debug builds (`!NDEBUG`) and `0` in release. Cached on first use. |
| `BAMBOO_INSPECT` | `src/core/embedded.cpp` | Dump of the laid-out tree in embedded mode. |
| `BAMBOO_ICON_DUMP` | `src/render/icon_atlas.cpp` | Dumps the icon atlas to disk for inspection. |

### Retained, layout, and partial rendering

| Variable | Where | What it does |
| --- | --- | --- |
| `BAMBOO_PAINT_AUDIT` | `src/core/app.cpp`, `src/core/embedded.cpp`, `src/core/retained.cpp` | `1` enables the debug audit of the manual escape hatch `Ui::set_paint_update`: warns `[paint-audit]` if the callback changes layout fields, structure, text metrics outside a restricted box, or geometry outside a compatible fixed box. Off, it costs nothing in steady state; see [decision guide](../guides/paint-only-guide.md). |
| `BAMBOO_PARTIAL` | `src/render/renderer.cpp` | `0` disables partial rendering and explicit damage: full redraw directly (A/B verification). |
| `BAMBOO_LAYOUT_INCREMENTAL` | `src/core/retained.cpp` | `0` disables incremental relayout of fixed boxes. |
| `BAMBOO_LAYOUT_REUSE` | `src/core/app.cpp` | `0` forces full layout on every rebuild even if the retained scene says skip/incremental. |

The frame update mode (`global`, `structural`, `layout-incremental`,
`paint(bindings)`, `manual`) is visible in devtools/inspector and in
`BAMBOO_DAMAGE_DEBUG`; it requires no new variable. The three benchmark
categories (automatic default, manual static paint-only, legacy rebuild) and
the safety checklist are in
[the decision guide](../guides/paint-only-guide.md).

### Benchmarks

| Variable | Where | What it does |
| --- | --- | --- |
| `BAMBOO_BENCH` | `src/core/bench.cpp` | Emits the first-frame startup JSON to stderr. |
| `BAMBOO_BENCH_OUT` | `src/core/bench.cpp` | File to which the same line is appended. |
| `BAMBOO_SPIRV` | `src/render/renderer.cpp` | Uses the baked SPIR-V shaders instead of compiling WGSL with Tint at startup. |

### GPU adapter and caches

| Variable | Where | What it does |
| --- | --- | --- |
| `BAMBOO_PIPELINE_CACHE` | `src/gpu/dawn/context.cpp` | `0`, `off` or `false` disables the Dawn disk pipeline cache. Enabled by default so warm launches reuse compiled pipelines. |
| `BAMBOO_PIPELINE_CACHE_DIR` | `src/gpu/dawn/context.cpp` | Directory for the per-pipeline cache entries (default: `$XDG_CACHE_HOME/bamboo/dawn-cache`, else `~/.cache/bamboo/dawn-cache` on Linux; `%LOCALAPPDATA%\bamboo\dawn-cache` on Windows). Each entry is written to a temporary file and atomically replaced. |
| `BAMBOO_VULKAN_ICD` | `src/gpu/dawn/vulkan_icd.cpp` | Linux only. Overrides the display-GPU Vulkan ICD scoping: `0`/`off` disables it, any other non-empty value is used as the manifest list (`:`-separated) for this launch. |
| `BAMBOO_GPU_ADAPTER` | `src/gpu/dawn/adapter_select.cpp` | Windows only. Case-insensitive substring of the DXGI adapter description to pin (for example `NVIDIA`, or `Basic Render` for WARP). An unmatched name fails instead of choosing another GPU. `WGPU_ADAPTER_NAME` is accepted as a fallback alias. |
| `BAMBOO_GPU_POWER` | `src/gpu/dawn/adapter_select.cpp` | Windows only. `high` (or `high-performance`) prefers the high-performance DXGI adapter, `low` (or `low-power`) the lowest-power one, and `none`/`auto` keeps automatic selection. Without an override, BamboUI takes the hardware GPU driving the primary display, then any hardware adapter, and falls back to WARP only when no hardware adapter exists; the chosen DXGI LUID is requested from Dawn so other adapters are not probed. `WGPU_POWER_PREF` is accepted as a fallback alias. |

### Devtools

| Variable | Where | What it does |
| --- | --- | --- |
| `BAMBOO_DEVTOOLS` | `src/devtools/devtools.cpp` | "1" opens the inspector when the app starts (read by App::run). |
| `BAMBOO_DEVTOOLS_BIN` | `src/devtools/devtools.cpp` | Explicit path to the bamboo_devtools binary (otherwise, next to the app executable). |
| `BAMBOO_DEVTOOLS_LAYOUT_OVERLAY` | `src/devtools/devtools.cpp` | Nonzero enables the layout-rect overlay and overflow highlight when devtools opens; it can then be toggled from the API or the protocol's `overlay` command (see [Devtools](../guides/devtools.md)). |

### IME (`bamboo::ime`)

| Variable | Where | What it does |
| --- | --- | --- |
| `BAMBOO_IME_CONFIG` | `src/ime/config.cpp` | Path to an IME configuration JSON (`{"ime": {...}}` or the object directly). Loaded before environment overrides. |
| `BAMBOO_IME` | `src/ime/config.cpp` | Master switch (`1/true/on/yes` vs `0/false/off/no`). `false` uses backend `none` and does not touch normal typing. |
| `BAMBOO_IME_BACKEND` | `src/ime/config.cpp` | Backend: `auto`, `ibus`, `xim`, `fake`, `none` (and `windows`/`macos` on their platform). |
| `BAMBOO_IME_AUTO_ORDER` | `src/ime/config.cpp` | Comma-separated/empty list of the auto-detection order (`auto_order`). |
| `BAMBOO_IME_IBUS_ADDRESS` | `src/ime/config.cpp` | Explicit D-Bus address of the private IBus bus. |
| `BAMBOO_IME_IBUS_SERVICE_NAME` / `BAMBOO_IME_IBUS_OBJECT_PATH` / `BAMBOO_IME_IBUS_CLIENT_NAME` | `src/ime/config.cpp` | Service name, root path, and `client_name` for `CreateInputContext`. |
| `BAMBOO_IME_IBUS_CONNECT_TIMEOUT_MS` / `BAMBOO_IME_IBUS_CALL_TIMEOUT_MS` | `src/ime/config.cpp` | D-Bus connection/call timeouts (1..10000). |
| `BAMBOO_IME_PREEDIT_VISIBLE` / `BAMBOO_IME_PREEDIT_UNDERLINE` | `src/ime/config.cpp` | Inline preedit visibility and underline. |
| `BAMBOO_IME_MAX_SURROUNDING_CHARS` | `src/ime/config.cpp` | Maximum size (characters) of surrounding text sent to the IME; `0` = no limit. |
| `BAMBOO_IME_TRACE` | `src/ime/ibus_backend.cpp` | Nonempty prints every received IBus signal at trace level (useful with `BAMBOO_IME_TRACE=1`). |
| `BAMBOO_IME_XIM_FORCE` | `src/ime/xim_backend.cpp` | Forces the XIM backend outside `auto`; requires `DISPLAY` and a host that calls `filter_x11_event`/`lookup_utf8` (GLFW does not hook it). |

IBus discovers its private bus by also reading `IBUS_ADDRESS` from the environment and the
files under `~/.config/ibus/bus/` (external toolkit variables). It prefers the file
for `WAYLAND_DISPLAY`, then the one for `DISPLAY`, and skips files whose daemon is
no longer running. Details in
[IME input](../guides/input-ime.md).

### Examples / apps

Read in `examples/effects_lab/main.cpp`: `BAMBOO_VSYNC` (`0`/any other value
disables or enables vsync; the app enables it by default), `BAMBOO_LAB_W` and
`BAMBOO_LAB_H` (logical window width/height, default 1600×1000).

### Icons

| Variable | Where | What it does |
| --- | --- | --- |
| `BAMBOO_NODE_MODULES` | `src/icons/icon_pack.cpp` | Alternative node_modules root for icon pack discovery. |

### App identity and desktop integration (XDG)

| Variable | Where | What it does |
| --- | --- | --- |
| `XDG_DATA_HOME` | `src/platform/desktop/icon_theme.cpp` | Root of the user integration (`applications/`, `icons/hicolor/`, `metainfo/`, state in `bamboo/desktop-integration/`); falls back to `~/.local/share` when missing or non-absolute. |
| `XDG_DATA_DIRS` | `src/platform/desktop/icon_theme.cpp` | Colon-separated data directory list; falls back to `/usr/local/share:/usr/share`. |
| `XDG_CONFIG_HOME` | `src/platform/desktop/icon_theme.cpp` | Exposed in `XdgPaths`; falls back to `~/.config`. |
| `XDG_CACHE_HOME` | `src/platform/desktop/icon_theme.cpp` | Exposed in `XdgPaths`; falls back to `~/.cache`. |
| `FLATPAK_ID` | `src/platform/desktop/icon_theme.cpp` | Detects Flatpak; `install_desktop_integration`/`remove_desktop_integration` do not write to `$HOME` (`skipped=true`) unless `allow_packaged`. |
| `SNAP` | `src/platform/desktop/icon_theme.cpp` | Detects Snap with the same no-op behavior toward `$HOME`. |
| `APPIMAGE` | `src/platform/desktop/icon_theme.cpp` | Detects AppImage running from a mounted AppDir. |

Details in [App identity and window icon](../guides/app-icon-identity.md).

### Blur (effects)

Read in `src/render/effects/blur/blur_effect.cpp` to tune the blur path
without recompiling: `BAMBOO_BLUR_BOX` (force box),
`BAMBOO_BLUR_BOX_GPU` (box on GPU), `BAMBOO_BLUR_CACHE` (scratch texture
cache size), and `BAMBOO_BLUR_DOWN` (downsample factor,
with its value as a number). These are backend diagnostic knobs, not
app configuration.

## Build (CMake cache, -D…)

| Variable | Default | Where | What it does |
| --- | --- | --- | --- |
| `BAMBOO_DAWN_MODE` | local | `cmake/Dependencies.cmake` | Dawn source: local / system / download (with tag and URL pinned in BAMBOO_DAWN_TAG / BAMBOO_DAWN_URL and root in BAMBOO_DAWN_ROOT). macOS downloads additionally require a matching SHA-256; `system` still requires a runnable host Tint. |
| `BAMBOO_DAWN_SHA256_*` | pinned for arm64/x86_64 | `cmake/Dependencies.cmake` | Architecture-specific SHA-256 for a macOS Dawn archive (arm64/x86_64 are pinned with the archive URLs; universal is empty and must be provided); URL-only macOS downloads are rejected. |
| `BAMBOO_DAWN_ROOT` | platform root | `cmake/Dependencies.cmake` | Dawn root; configure looks for `${BAMBOO_DAWN_ROOT}/bin/tint` before searching `tint` on `PATH`. |
| `BAMBOO_HOT` | ON | `cmake/BambooHot.cmake` | Builds the view as a reloadable module and watches sources. |
| `BAMBOO_HOT_REPL` | ON | `cmake/BambooHot.cmake` | Enables the in-process compiler via Clang (optional if its dev files are absent). |
| `BAMBOO_HOT_DEBOUNCE_MS` | 25 | `cmake/BambooHot.cmake` | Quiet period after the last edit before building. |
| `BAMBOO_CLANG_ROOT` | empty | `cmake/BambooHot.cmake` | Root of an LLVM/Clang installation for the REPL (or Clang's usual environment variable). |
| `BAMBOO_VENDOR_DEPS` | ON | `cmake/BambooVendored.cmake` | Builds GLFW and HarfBuzz into libbamboo.so instead of depending on system .so files. |
| `BAMBOO_IME_IBUS` | ON | `CMakeLists.txt` | Optional IBus backend via `pkg-config gio-2.0`; with `OFF` or without the lib the rest builds and `ibus` reports unavailable. |
| `BAMBOO_SHARED` | ON | `CMakeLists.txt` | Kept for compatibility: BamboUI always builds the shared library. |
| `BAMBOO_WISE_PAGE` | wise example path | `CMakeLists.txt` | Generated page for the F5 hot-reload port example; only affects that opt-in example. |

## Next steps

- [Benchmarks](../guides/benchmarks.md) — BAMBOO_BENCH in use.
- [Devtools](../guides/devtools.md) — BAMBOO_DEVTOOLS in use.
