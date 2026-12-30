# 0.0.2 — Reliable builds and an experimental step toward macOS

## Summary of changes
- Builds are more reliable across platforms: CMake 4 configures again, native Windows/MSVC builds bootstrap their own dependencies, and the Linux library no longer exports fake C++ runtime symbols.
- Fixed IBus failing to start on Wayland, a heap-buffer-overflow in CSS grid auto-placement (with swapped grid margins), and quadratic overlap scans in long sibling lists.
- Reduced per-node memory: a node's hover style is now allocated on first use instead of stored inline, shrinking Node from 7,592 to 5,024 bytes.
- Added an experimental first step toward macOS compatibility: native Cocoa/Metal window support (GLFW Cocoa, CAMetalLayer + Dawn Metal surface, arm64/x86_64 build scaffolding); not fully stable yet (no macOS IME, CI job or release pipeline).
- Fixed a use-after-free in Markdown frontmatter parsing that corrupted long property values, and aligned the Windows test suite with MSVC layout and Windows shell/path behavior.
- Implemented the Linux open-file dialog through the XDG Desktop Portal over D-Bus/GIO (no GTK), restoring Ui::pick_file() on Linux with optional GIO support.

## Bugs fixed / PRs accepted
- Made the native Windows/MSVC build self-contained: build-windows.ps1 now bootstraps vcpkg and the required static-md packages, ignores stale glfw3_DIR values, and links GLFW into the demo apps and slider tests. ([#5](https://github.com/Scrakk-Team/bamboui/pull/5); thanks [fireapache](https://github.com/fireapache))
- Fixed IBus on Wayland picking the bus file from a dead daemon (or matching display :1 against :10) instead of the live display's bus file. ([#6](https://github.com/Scrakk-Team/bamboui/pull/6); thanks [Lothnic](https://github.com/Lothnic))
- Fixed CMake 4 configuration by updating the vendored FreeType from 2.13.2 to 2.13.3. ([#7](https://github.com/Scrakk-Team/bamboui/pull/7); thanks [Lothnic](https://github.com/Lothnic))
- Fixed libbamboo.so exporting a fake __dynamic_cast and other no-op runtime stubs that shadowed the real C++ runtime process-wide on Linux, by only compiling the MSVC-ABI shim for the cross build. ([#8](https://github.com/Scrakk-Team/bamboui/pull/8); thanks [Lothnic](https://github.com/Lothnic))
- Fixed CSS grid auto-placement writing out of bounds when an item's span did not fit the current row, and horizontal/vertical grid margins being swapped. ([#10](https://github.com/Scrakk-Team/bamboui/pull/10); thanks [GodJeam](https://github.com/GodJeam))
- Fixed long sibling lists slowing down layout by scanning every earlier sibling for overlap checks on each placement; placed boxes are now skipped via a running maximum of their ends. ([#11](https://github.com/Scrakk-Team/bamboui/pull/11); thanks [Lothnic](https://github.com/Lothnic))
- Reduced the inline footprint of Node by allocating its hover style on first use (7,592 → 5,024 bytes) instead of storing two full Style blocks per node; Element::hover_style() is unchanged, but direct Node field access now goes through the optional pointer and apps using Node directly need a recompile. ([#12](https://github.com/Scrakk-Team/bamboui/pull/12); thanks [Lothnic](https://github.com/Lothnic))
- Adjusted the perf_pacing Node size guard to fit MSVC's larger object layout (5,900 bytes vs 5,024 on libstdc++) while still catching an extra inline Style. ([#14](https://github.com/Scrakk-Team/bamboui/pull/14); thanks [Lothnic](https://github.com/Lothnic))
- Added an experimental first step toward macOS compatibility: Cocoa/Metal windowing, CAMetalLayer ownership handling, pinned arm64/x86_64 Dawn archives and macOS surface ownership/smoke tests; not fully stable yet. ([#15](https://github.com/Scrakk-Team/bamboui/pull/15); thanks [9LEsko9](https://github.com/9LEsko9))
- Fixed Markdown frontmatter values longer than the small-string buffer reading freed memory (long quoted titles, inline lists/maps and nested lists/maps now parse correctly); added long-value regression coverage. ([#16](https://github.com/Scrakk-Team/bamboui/pull/16); thanks [Lothnic](https://github.com/Lothnic))
- Made the app_identity test pass on Windows: Windows-safe quoting for tool CLI invocations, path-aware XDG fallback comparisons, and skipping the POSIX-only XDG_DATA_DIRS split check on Windows. ([#17](https://github.com/Scrakk-Team/bamboui/pull/17); thanks [Lothnic](https://github.com/Lothnic))
- Implemented Ui::pick_file() on Linux using the XDG Desktop Portal (GDBus/GIO, no GTK), with correct OpenFile/Response subscription, URI decoding and unit tests; based on the XDG Desktop Portal initiative and idea from [#18](https://github.com/Scrakk-Team/bamboui/pull/18). ([#21](https://github.com/Scrakk-Team/bamboui/pull/21); thanks [MSedgeMC](https://github.com/MSedgeMC))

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
- Raised the perf_pacing sizeof(Node) guard from 5,100 to 5,900 bytes so MSVC's larger std::function/container layout (5,792 bytes vs 5,024 on libstdc++) passes while a new inline Style still fails the bound. ([#14](https://github.com/Scrakk-Team/bamboui/pull/14); thanks [Lothnic](https://github.com/Lothnic))

### Markdown frontmatter
- Added trim_view() (returning a view over the source text) and used it in strip_quotes(), split_inline_list() and the nested block reader in parse_yaml(); previously those kept std::string_view into the temporary string returned by trim_copy(), a stack-use-after-scope that corrupted long frontmatter values (long quoted titles, inline lists/maps, nested lists/maps), especially on Windows. Added long-value coverage in markdown_extended; verified clean under AddressSanitizer and clang -Wdangling. ([#16](https://github.com/Scrakk-Team/bamboui/pull/16); thanks [Lothnic](https://github.com/Lothnic))

### Windows test stability
- app_identity test now quotes tool CLI commands for cmd /c, compares XDG fallback paths as std::filesystem::path (Windows uses backslashes), and skips the POSIX-only XDG_DATA_DIRS colon-split case on Windows; no production code changed. ([#17](https://github.com/Scrakk-Team/bamboui/pull/17); thanks [Lothnic](https://github.com/Lothnic))

### Linux file dialog (XDG Desktop Portal)
- Ui::pick_file() now uses org.freedesktop.portal.FileChooser.OpenFile over GDBus (gio-2.0, optional and Linux-only) without GTK: predicts the request path from handle_token and subscribes to org.freedesktop.portal.Request::Response before the call, converts returned file:// URIs with g_filename_from_uri, returns nullopt on cancel/error/unavailable/timeout, and stays independent of BAMBOO_IME_IBUS. Adds unit tests for sender/path escaping, options variant layout, URI decoding and Response parsing; based on the initiative and idea contributed in #18 by MSedgeMC. ([#21](https://github.com/Scrakk-Team/bamboui/pull/21); thanks [MSedgeMC](https://github.com/MSedgeMC))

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
