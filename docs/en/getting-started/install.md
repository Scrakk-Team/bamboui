---
title: "Installation"
group: start
order: 10
summary: "Real build requirements, Dawn modes, how to build the examples, and how to install libbamboo to link it from another app."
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

> 🌐 [Leer en español](../../es/getting-started/install.md)

# Installation

BamboUI builds with CMake and produces **one** shared library: `libbamboo.so`. Everything it needs (Dawn, GLFW, HarfBuzz, the baked glyph atlas, and the Inter font) is inside it, so a consuming app only links against that library. This is how it is declared in `CMakeLists.txt`.

## Requirements

| Piece | Why |
| --- | --- |
| CMake ≥ 3.22 | `cmake_minimum_required(VERSION 3.22)` in `CMakeLists.txt`. |
| Ninja (recommended) | The repo README uses it; any generator works, but hot-reload directly invokes the generator's tool. |
| C++20 compiler | `CMAKE_CXX_STANDARD 20` with `CXX_STANDARD_REQUIRED ON`. |
| GLFW 3 | Window. It may be vendored/found at build time (see `cmake/Dependencies.cmake`). |
| HarfBuzz + FreeType | Text shaping and rasterization. |
| ICU (`icu-uc`, `icu-i18n`) | Unicode segmentation, line breaks, and bidi. |
| Dawn (WebGPU) | The renderer. See "Dawn" below. |
| Python 3 (optional) | Only for the `bench` target (`tools/bench.py`). |

Optional dependencies, silently detected if present (see `cmake/Dependencies.cmake`):

- **libwebp / libtiff** — extra decoders unless vendoring is forced. PNG/JPEG/SVG work with the built-in decoders.
- **Development Clang/LLVM** — enables the in-process hot-reload REPL (`BAMBOO_HOT_REPL`). Without it, hot-reload still works through the slow path (module build + swap).

## Building

The repo driver selects the platform and avoids repeating CMake flags:

```bash
./build.sh --linux          # libbamboo.so nativo      -> build/
./build.sh --windows        # bamboo.dll cross-MSVC    -> build-win-msvc/
./build.sh --both           # las dos
./build.sh --linux --test   # compila y corre las suites headless
./build.sh --windows --test # compila y corre bamboo_tests.exe en Wine
```

Manual mode is still available:

```bash
cmake -S . -B build -G Ninja
cmake --build build -j8
```

This leaves the following in `build/`, among others:

| Binary | What it is |
| --- | --- |
| `bamboo_text_example` | The component gallery from `examples/text/` (one card per component). |
| `bamboo_discord_example` | Discord replica in `examples/discord_example/`. |
| `bamboo_border_resize_example` | The border between panels turned into a resize handle (`examples/border_resize/`). |
| `bamboo_layout_system_example` | Conditional target: CMake only adds it if `examples/layout_system/app/main.cpp` exists (guarded with `if(EXISTS…)`); that folder is **not in this tree**, so a clean build does not produce it (a previous binary may be left at the repo root). |
| `bamboo_devtools` | The inspector: just another BamboUI app (`apps/devtools/`). |
| `libbamboo.so` | The library. |

Each example copies `assets/` next to its executable in a `POST_BUILD` step, because sample images are referenced by relative path. Your app may not need assets on disk: the font and atlas are embedded in the library.

### Windows native (MSVC on Windows)

`build-windows.ps1` builds the same tree natively on Windows with MSVC and
Ninja, using vcpkg for dependencies (no pkg-config, xwin or Wine). Prerequisites:

- **Visual Studio 2022 Build Tools** with the C++ workload
  (`Microsoft.VisualStudio.Workload.VCTools`).
- **CMake ≥ 3.22** and **Ninja** in `PATH`.
- **vcpkg**: `build-windows.ps1` clones and bootstraps vcpkg into
  `.win-deps/vcpkg` (or uses `BAMBOO_VCPKG_ROOT`) and installs the required
  `x64-windows-static-md` packages (`icu glfw3 freetype "harfbuzz[freetype]"
  libwebp tiff`) automatically. A `glfw3_DIR` environment variable pointing at
  another triplet is ignored; delete a stale `glfw3_DIR` CMake cache entry if
  building manually.

- **Dawn for Windows**: the `…-windows-latest-Release.tar.gz` asset for
  `BAMBOO_DAWN_TAG`, extracted into `third_party/dawn-win` (or
  `BAMBOO_DAWN_ROOT`).
- **tree-sitter** runtime and C++ grammar under `third_party/tree-sitter` and
  `third_party/tree-sitter-cpp` (or `BAMBOO_TREESITTER_ROOT`); if absent, CMake
  downloads the pinned v0.25.10 / v0.23.4 archives into the build tree.
- **VC++ runtime** (`VCRUNTIME140.dll`, `MSVCP140.dll`) on the machine that runs
  the binaries, or staged next to the `.exe`.

```powershell
.\build-windows.ps1                 # bamboo.dll + all examples -> build-win-msvc/
.\build-windows.ps1 -Clean
.\build-windows.ps1 -Target bamboo_text_example bamboo_gpu_showcase_example
.\build-windows.ps1 -Tests          # run ctest
```

All dependencies align to **`/MD`** (`MultiThreadedDLL`), matching the prebuilt
Windows Dawn archive. Dawn's D3D12 backend loads `dxcompiler.dll`, `dxil.dll`
and `d3dcompiler_47.dll` at runtime; the build copies them from the installed
Windows SDK next to `bamboo.dll` when available, so keep them beside the
executables (or on `PATH`) when deploying elsewhere. Fonts and the baked atlas
are embedded as Win32 `RT_RCDATA` resources instead of GNU `.s/.incbin` blobs;
the public DLL surface is exported automatically by CMake. Hot reload on native
Windows uses the system build engine (Ninja) and watches files by mtime
polling; the in-process Clang REPL remains Linux-only.

The D3D12 backend picks its adapter through DXGI with the same display-GPU
policy as Linux: it prefers the hardware GPU driving the primary display,
requests its LUID from Dawn without probing unrelated adapters, and falls back
to WARP only when no hardware adapter exists (see `BAMBOO_GPU_ADAPTER` /
`BAMBOO_GPU_POWER` in
[environment variables](../reference/environment-variables.md)). The Dawn disk
pipeline cache is enabled by default at `%LOCALAPPDATA%\bamboo\dawn-cache`
(`BAMBOO_PIPELINE_CACHE=0` disables it, `BAMBOO_PIPELINE_CACHE_DIR` overrides
the directory).

### Windows from Linux

`--windows` uses the MSVC cross toolchain (`clang --target=x86_64-windows-msvc`
+ xwin SDK). It requires:

- `.win-deps/toolchain/LLVM-23.1.7-Linux-X64/bin/clang` and `clang++`, plus the
  xwin SDK in `.win-deps/` (machine dependencies, not versioned).
- Static Dawn for Windows in `third_party/dawn-win/`.
- FreeType/zlib/ICU MSVC in `.win-deps/deps-msvc/`.

The artifacts land in `build-win-msvc/bamboo.dll`, `bamboo.lib`, and
`bamboo_treesitter.lib`. The script fails with an explicit message if the
toolchain or Dawn for Windows is missing.

## macOS (experimental standalone window)

> **Experimental:** macOS support is a first step toward compatibility and is **not yet fully stable**. The Linux and Windows targets remain the primary supported platforms; macOS has no CI job, no release/universal pipeline and no IME implementation yet.

The macOS path uses GLFW Cocoa and Dawn Metal. It is an Objective-C++ build; no X11, Wayland or `pkg-config` is required for the window/backend layer. `Embedded::attach` refuses a host view that already has a layer rather than replacing host-owned state; use `Embedded::overlay` or `Embedded::offscreen` for a host that owns its rendering surface. Bundle ICU with Homebrew (it is keg-only, so point CMake at it) and let CMake pick the pinned, SHA-256-verified Dawn macOS archive for the host architecture:

```bash
brew install icu
cmake -S . -B build-macos -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="$(brew --prefix icu)"
cmake --build build-macos --parallel
BAMBOO_MACOS_WINDOW_SMOKE=1 ctest --test-dir build-macos -R macos_window_smoke --output-on-failure
```

`CMAKE_OSX_ARCHITECTURES` defaults to the host CPU (`arm64` on Apple Silicon, `x86_64` on Intel); pass it explicitly to cross-build or build a universal binary (`arm64;x86_64`). Dawn archives are pinned with SHA-256 for arm64 and x86_64 (`BAMBOO_DAWN_MODE=download` is used automatically when no local Dawn is present; override with `BAMBOO_DAWN_URL_ARM64`/`BAMBOO_DAWN_SHA256_ARM64`, `_X86_64`, or use `-DBAMBOO_DAWN_MODE=system` with `BAMBOO_DAWN_ROOT`). URL-only downloads are rejected. For a universal build there is no pinned universal archive: provide `BAMBOO_DAWN_ROOT` or explicit universal URL and SHA-256. Universal binaries are not generated automatically: build and validate both slices, then create the release artifact with an explicit `lipo`/XCFramework pipeline after confirming that the selected Dawn, GLFW and ICU libraries contain both architectures. The macOS IME backend remains absent; this port does not claim production IME parity. Use `BAMBOO_IME_BACKEND=none` for a deterministic standalone smoke run if text composition is not required.

## Dawn: where WebGPU comes from

The cache variable `BAMBOO_DAWN_MODE` decides the source, in this order (`cmake/Dependencies.cmake`):

- `local` (default) — `third_party/dawn` on Linux, `third_party/dawn-win` on native Windows, or the selected `third_party/dawn-arm64` / `third_party/dawn-x86_64` root on macOS. When absent, CMake downloads the pinned archive (also on macOS arm64/x86_64); macOS never selects a Linux artifact.
- `download` — downloads the pinned prebuilt on Linux/Windows and macOS arm64/x86_64 (SHA-256 verified). On macOS, `BAMBOO_DAWN_URL_ARM64`/`BAMBOO_DAWN_SHA256_ARM64`, `BAMBOO_DAWN_URL_X86_64`/`BAMBOO_DAWN_SHA256_X86_64`, or the `_UNIVERSAL` pair override the defaults; URL-only downloads are rejected.
- `system` — system `find_package(Dawn)`. Configure also requires a runnable host `tint`: CMake checks `${BAMBOO_DAWN_ROOT}/bin/tint`, then `tint` on `PATH`. A system Dawn package without Tint fails at configure time; set `BAMBOO_DAWN_ROOT` to the Dawn root containing `bin/tint` or install the matching host Tint separately.

```bash
cmake -S . -B build -DBAMBOO_DAWN_MODE=system
cmake -S . -B build -DBAMBOO_DAWN_MODE=download
```

Dawn targets Vulkan, D3D12, Metal, and browser according to the README; in this tree the tested and present path is Linux + Vulkan.

### macOS CI status

The `macos_surface_ownership` CTest contract covers host-layer rejection and standalone layer/state restoration; it runs only on macOS. A macOS CI job is not enabled yet, so the arm64/x86_64 builds and `macos_window_smoke` are validated manually for now. The Dawn macOS archives are pinned with verified SHA-256 values (see above); the remaining CI work is to add separate arm64 and x86_64 compile jobs that run `macos_window_smoke` with them.

## Installing to link from another app

```bash
cmake --install build --prefix /ruta/bambo
# tu app compila con: -I/ruta/bambo/include -L/ruta/bambo/lib -lbamboo
```

This leaves exactly the headers + `libbamboo.so` (+ the `.pc` generated from `cmake/bamboo.pc.in`). There are no assets to copy: the Inter font and glyph atlas are baked into the library (see [Renderer](../architecture/renderer.md)).

If your app does not use CMake, link the library and add `include/` (and the build's generated directory, if you compile against the tree without installing).

### App metadata and desktop integration

An app with its own identity declares `assets/app.bamboo.json` and calls
`bamboo_app_metadata(<target> MANIFEST ... EMBED_RUNTIME_IDENTITY)` after
`include(cmake/BambooAppMetadata.cmake)`. That generates and, with
`cmake --install`, installs `.desktop`, hicolor icons, and metainfo into the
standard prefix; for rootless development, `install-user` writes into
`$XDG_DATA_HOME` (`~/.local/share`). The `build/bamboo_iconpack` CLI supports
`validate`, `generate`, `install-user`, and `remove-user`. See
[App identity and window icon](../guides/app-icon-identity.md).

```bash
cmake --build build --target bamboo_icon_probe_example
cmake --build build --target install-user   # $XDG_DATA_HOME, no root
./build/bamboo_icon_probe_example --install-desktop
desktop-file-validate "$HOME/.local/share/applications/dev.bamboui.IconProbe.desktop"
```

## Limits

- The reference platform is **Linux** (X11/Wayland). Native Windows (MSVC +
  Ninja + vcpkg, Dawn D3D12) also builds and runs the examples. The in-process
  Clang REPL, devtools loopback transport, and XDG desktop-integration suites
  remain Linux-oriented.

## Windows (cross-compile from Linux)

BamboUI builds and links `bamboo.dll` on Windows with the **MSVC ABI** target
(clang in MSVC mode + `lld-link`), which is the same one consumed by an app
built with Visual Studio. MinGW/GCC does **not** work for this path: the
prebuilt Dawn for Windows is an MSVC static library, and its ABI (mangling
+ SEH) does not mix with GCC.

Pieces required on disk (outside the tree, under `.win-deps/`):

- **Windows Dawn**: same tag as the Linux one
  (`BAMBOO_DAWN_TAG`, see `cmake/Dependencies.cmake`), asset
  `…-windows-latest-Release.tar.gz`, extracted into `third_party/dawn-win/`.
  It ships `lib/webgpu_dawn.lib` (static, `/MD` runtime).
- **Windows SDK + CRT**: [xwin](https://github.com/Jake-Shadle/xwin) splat
  (`xwin-sdk/`). Headers are consumed through a case-insensitive mirror
  (`xwin-sdk-ci/`): the SDK uses canonical uppercase names (`Windows.h`) and
  Linux hosts are case-sensitive, so a lowercase variant symlinked for each
  header is needed.
- **FreeType and zlib MSVC** in `.win-deps/deps-msvc/` (same ABI and runtime).
- **ICU MSVC**: built with its `configure` pointing at the MSVC toolchain
  (`--host=x86_64-windows-msvc --with-cross-build=<host-build>`),
  with static data. It lands in `.win-deps/deps-msvc/`.
- **LLVM ≥ 19** (current STL headers require Clang 19+ for MSVC mode; the
  official 23.1.7 tarball was used in `.win-deps/toolchain/`).

Everything is aligned to **`/MD`** (`MultiThreadedDLL`), which is the runtime
of the prebuilt Dawn: mixing `/MT` with `/MD` breaks linking with
`/failifmismatch: RuntimeLibrary`.

Commands (from the repo root):

```bash
CL=$PWD/.win-deps/toolchain/LLVM-23.1.7-Linux-X64/bin
export PATH=$CL:$PATH
export PKG_CONFIG_LIBDIR=$PWD/.win-deps/deps-msvc/lib/pkgconfig:$HOME/vcpkg/installed/x64-mingw-static/lib/pkgconfig
cmake -S . -B build-win-msvc \
    -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/windows-msvc.cmake \
    -DCMAKE_C_COMPILER=$CL/clang -DCMAKE_CXX_COMPILER=$CL/clang++ \
    -DBAMBOO_DAWN_ROOT=$PWD/third_party/dawn-win -DBAMBOO_DAWN_MODE=local \
    -DPKG_CONFIG_EXECUTABLE=/usr/bin/pkg-config
cmake --build build-win-msvc -j4 --target bamboo bamboo_tests
WINEPREFIX=/tmp/winepref wine build-win-msvc/bamboo_tests.exe
```

Platform notes:

- The DLL **exports everything** via `bamboo_exports_msvc.def` (generated
  from object `T` symbols). There are no `dllexport` annotations in the
  code; when a Windows DLL is published, a public curated `.def` must be
  provided instead of the automatic one. The native Windows build
  (`build-windows.ps1`, CI and release jobs) instead sets
  `WINDOWS_EXPORT_ALL_SYMBOLS` and installs `bin/bamboo.dll`, `lib/bamboo.lib`,
  headers and `lib/pkgconfig/bamboo.pc` via the `bamboo-sdk` install component
  (`cmake --install <build> --prefix <dir> --component bamboo-sdk`).
- When cross-compiling from Linux, CMake uses a host Linux `tint` from
  `third_party/dawn/bin` (when present) to generate the SPIR-V headers because
  the Windows `tint.exe` cannot run on the Linux host.
- `BAMBOO_HOT_REPL` is OFF by default in the MSVC cross build (no linked
  clang); hot-reload works via the system build path.
- Custom titlebar window icons come from the OS font
  (**Segoe MDL2 Assets**: minimize E921, maximize E922, restore
  E923, close E8BB), with no hardcoded SVGs — just like Electron/DWM.
  On Linux that same component still uses the system theme icons
  (`find_system_icon`) and SVGs only as a last-resort fallback.
- Runtime required when running: `MSVCP140.dll`/`VCRUNTIME140.dll` +
  family (on a Windows without the redistributable they must be deployed next
  to the exe, as the scrakk package does).

Verified: `bamboo_tests.exe` passes under Wine, and `scrakk-studio-n.exe`
built against this DLL starts on the host's Windows 11 IoT LTSC VM
(in QEMU, `~/VMs/win11-iot`).

## Next steps

- [Quick start](quickstart.md) — the first window.
- [Development setup](../contributing/setup.md) — tests and benchmarks.
