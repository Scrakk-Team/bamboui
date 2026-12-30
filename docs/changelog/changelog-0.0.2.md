# 0.0.2 — Reliable builds and an experimental step toward macOS

## Summary of changes
- Builds are more reliable across platforms: CMake 4 configures again, native Windows/MSVC builds bootstrap their own dependencies, and the Linux library no longer exports fake C++ runtime symbols.
- Fixed IBus failing to start on Wayland, a heap-buffer-overflow in CSS grid auto-placement (with swapped grid margins), and quadratic overlap scans in long sibling lists.
- Reduced per-node memory: a node's hover style is now allocated on first use instead of stored inline, shrinking Node from 7,592 to 5,024 bytes.
- Added an experimental first step toward macOS compatibility: native Cocoa/Metal window support (GLFW Cocoa, CAMetalLayer + Dawn Metal surface, arm64/x86_64 build scaffolding); not fully stable yet (no macOS IME, CI job or release pipeline).

## Bugs fixed / PRs accepted
- Made the native Windows/MSVC build self-contained: build-windows.ps1 now bootstraps vcpkg and the required static-md packages, ignores stale glfw3_DIR values, and links GLFW into the demo apps and slider tests. ([#5](https://github.com/Scrakk-Team/bamboui/pull/5); thanks [fireapache](https://github.com/fireapache))
- Fixed IBus on Wayland picking the bus file from a dead daemon (or matching display :1 against :10) instead of the live display's bus file. ([#6](https://github.com/Scrakk-Team/bamboui/pull/6); thanks [Lothnic](https://github.com/Lothnic))
- Fixed CMake 4 configuration by updating the vendored FreeType from 2.13.2 to 2.13.3. ([#7](https://github.com/Scrakk-Team/bamboui/pull/7); thanks [Lothnic](https://github.com/Lothnic))
- Fixed libbamboo.so exporting a fake __dynamic_cast and other no-op runtime stubs that shadowed the real C++ runtime process-wide on Linux, by only compiling the MSVC-ABI shim for the cross build. ([#8](https://github.com/Scrakk-Team/bamboui/pull/8); thanks [Lothnic](https://github.com/Lothnic))
- Fixed CSS grid auto-placement writing out of bounds when an item's span did not fit the current row, and horizontal/vertical grid margins being swapped. ([#10](https://github.com/Scrakk-Team/bamboui/pull/10); thanks [GodJeam](https://github.com/GodJeam))
- Fixed long sibling lists slowing down layout by scanning every earlier sibling for overlap checks on each placement; placed boxes are now skipped via a running maximum of their ends. ([#11](https://github.com/Scrakk-Team/bamboui/pull/11); thanks [Lothnic](https://github.com/Lothnic))
- Reduced the inline footprint of Node by allocating its hover style on first use (7,592 → 5,024 bytes) instead of storing two full Style blocks per node; Element::hover_style() is unchanged, but direct Node field access now goes through the optional pointer and apps using Node directly need a recompile. ([#12](https://github.com/Scrakk-Team/bamboui/pull/12); thanks [Lothnic](https://github.com/Lothnic))
- Added an experimental first step toward macOS compatibility: Cocoa/Metal windowing, CAMetalLayer ownership handling, pinned arm64/x86_64 Dawn archives and macOS surface ownership/smoke tests; not fully stable yet. ([#15](https://github.com/Scrakk-Team/bamboui/pull/15); thanks [9LEsko9](https://github.com/9LEsko9))

<!-- extended -->
## Extended version

### Build system and Windows
- Updated vendored FreeType 2.13.2 to 2.13.3 (FetchContent URL VER-2-13-3) because 2.13.2 declares cmake_minimum_required(VERSION 3.0), which CMake 4 no longer accepts; verified to configure on CMake 4.2, 3.28 and 3.24 with glyph bitmaps and metrics byte-identical to 2.13.2. ([#7](https://github.com/Scrakk-Team/bamboui/pull/7); thanks [Lothnic](https://github.com/Lothnic))
- Native Windows: vcvars64.bat is now invoked from a temporary batch file instead of a quoted cmd /c one-liner (avoiding input-line-too-long failures), vcpkg is auto-cloned into .win-deps/vcpkg and the required x64-windows-static-md packages are auto-installed when missing, a stale glfw3_DIR environment variable and mismatched CMake cache entry are cleared so the static-md GLFW config is used, and PkgConfig::GLFW3 is linked into the demonstration apps and slider tests that include GLFW headers directly; the Windows install docs now describe the automatic bootstrap. ([#5](https://github.com/Scrakk-Team/bamboui/pull/5); thanks [fireapache](https://github.com/fireapache))

### Core runtime on Linux
- sse_intrinsics_shim.c is no longer part of the default core sources: it is only appended when CMAKE_CXX_SIMULATE_ID is MSVC and BAMBOO_NATIVE_WINDOWS is off (the MSVC-ABI cross build), which removes its 45 fake symbols (__dynamic_cast returning null, no-op _Unwind_Resume and __cxa_throw_bad_array_new_length) from the Linux library so they no longer interpose the real C++ runtime for the whole process; adds a UNIX-only runtime_symbols test that fails without the fix. ([#8](https://github.com/Scrakk-Team/bamboui/pull/8); thanks [Lothnic](https://github.com/Lothnic))

### IME on Wayland
- IBus discovery now matches the exact display name, tries WAYLAND_DISPLAY and then DISPLAY, and skips bus files whose daemon is gone, instead of looking for a never-matching wayland-wayland-0 name and taking the first stale file found (which also stopped X11 display :1 from matching :10); the environment-variables reference docs (EN/ES) were updated and regression tests were added. ([#6](https://github.com/Scrakk-Team/bamboui/pull/6); thanks [Lothnic](https://github.com/Lothnic))

### Layout / CSS grid
- place_grid_items() now wraps when col + col_span > columns and fits() is bounds-checked (previously a 1-column item followed by a grid_span(2, 1) item in a 2-column grid read occupied[2] out of bounds), grid_span_size() is clamped/guarded against producing a negative gap for explicit grid_column >= columns, and measure_grid()/arrange_grid() use split margin_x()/margin_y() helpers instead of swapped horizontal/vertical cross margins; regression tests pass under _GLIBCXX_ASSERTIONS and ASan/UBSan. ([#10](https://github.com/Scrakk-Team/bamboui/pull/10); thanks [GodJeam](https://github.com/GodJeam))
- Overlap avoidance in arrange() and arrange_wrapped() now keeps a running maximum of placed ends on the relevant axis (main axis, or cross axis for wrapped layouts) and binary-searches the first candidate that can still overlap, instead of scanning every earlier sibling for every child; this keeps long lists near-linear (16,000 simple rows: 131 ms to 19 ms in the author's benchmark) with bit-identical rects under fuzzing, and adds test_overlap_avoidance covering the running-maximum invariant. ([#11](https://github.com/Scrakk-Team/bamboui/pull/11); thanks [Lothnic](https://github.com/Lothnic))

### Core runtime and Node footprint
- Node::hover_style is now a std::unique_ptr<Style> allocated on first use and valid only while has_hover_style is set; recycled slots keep the allocation (like ime_state) so rebuilding hoverable nodes allocates nothing, with perf_pacing guarding alloc-free rebuilds, recycled-slot drops, and sizeof(Node) < 5100. Breaking change for code reading Node::hover_style directly: use -> after checking has_hover_style, and recompile against the new Node size. ([#12](https://github.com/Scrakk-Team/bamboui/pull/12); thanks [Lothnic](https://github.com/Lothnic))

### macOS (experimental)
- Added src/gpu/dawn/macos_surface.{hpp,mm}: installs a CAMetalLayer on the GLFW Cocoa NSView (refusing host-owned layers), keeps Retina content scale/drawable size in sync, handles zero-sized/minimized windows and restores the previous wantsLayer state on shutdown; Dawn surfaces are created through SurfaceSourceMetalLayer. ([#15](https://github.com/Scrakk-Team/bamboui/pull/15); thanks [9LEsko9](https://github.com/9LEsko9))
- Kept the existing background device/surface/renderer initialization for Linux and Windows (parallel with GLFW/window setup and first-frame build); only macOS serializes device join and surface/renderer work on the UI thread. Added macOS surface ownership and first-frame smoke tests, and Embedded/SignalHook global-state ownership cleanup shared across platforms. ([#15](https://github.com/Scrakk-Team/bamboui/pull/15); thanks [9LEsko9](https://github.com/9LEsko9))
- CMake on macOS: OBJCXX with deployment target 11.0, Cocoa/Metal/QuartzCore frameworks, vendored GLFW Cocoa/FreeType/HarfBuzz and Homebrew ICU, auto-detected CMAKE_OSX_ARCHITECTURES, and arm64/x86_64 Dawn prebuilt archives pinned with verified SHA-256 hashes. macOS remains an experimental first step toward compatibility and is not yet fully stable: no macOS IME, CI job or universal release pipeline, and Embedded::attach rejects host views that already own a layer. ([#15](https://github.com/Scrakk-Team/bamboui/pull/15); thanks [9LEsko9](https://github.com/9LEsko9))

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
