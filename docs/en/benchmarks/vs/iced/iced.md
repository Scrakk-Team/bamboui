---
title: "BamboUI vs iced"
group: benchmarks
order: 30
summary: "Measured comparison with two identical apps (same scene, same seed, same layout): initialization, idle and 60 Hz CPU, RSS/PSS, and full RAM type breakdown on Linux X11, after BamboUI restricted the Vulkan loader to the compositor GPU's ICDs."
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

> 🌐 [Leer en español](../../../../es/benchmarks/vs/iced/iced.md)

# BamboUI vs iced

Real comparison between **BamboUI** (C++20, Dawn/WebGPU on Vulkan) and
**iced** (Rust, Elm runtime with `iced_wgpu`; official `iced-rs/iced` repo)
running **the same desktop app** on the same machine and X11 session.

It is not an isolated renderer microbenchmark: it measures the cost of opening and
keeping alive a dashboard scene with cards, text, bars, and continuous
60 Hz animation, which is what the user perceives.

> Run date: December 19, 2026. Figures are relative to
> this specific environment; they must not be extrapolated as universal values.
> This run repeats the comparison after BamboUI restricted on Linux
> the Vulkan loader to the ICDs corresponding to the GPU driving the screen
> (see [Vulkan ICD selection in BamboUI](#vulkan-icd-selection-in-bamboui)).
> Data before that change is in the document history.

## Executive summary

| Aspect | Winner | Observed magnitude |
| --- | --- | --- |
| Time to visible window | **BamboUI** | 196.4 ms vs 243.7 ms (~1.24× faster) |
| Time to first render | **BamboUI** | 31.0 ms vs 159.5 ms (~5.15× faster) |
| Initialization CPU to visible | **BamboUI** | 0.12 s vs 0.18 s (~1.50× less) |
| Idle CPU | **Tie** | 0,2–0,4 % vs 0,0 % (ambos casi nulos) |
| CPU animating at 60 Hz | **iced** | 19.2–22.2% vs 22.2–24.0% (trace 18.0 vs 24.0%, ~1.33× less in iced) |
| Resident memory (RSS, animated) | **BamboUI** | 39.6 MiB vs 127.8 MiB (iced uses 3.23× BamboUI's) |
| Shared real memory (PSS, animated) | **BamboUI** | 26.8 MiB vs 73.3 MiB (iced uses 2.73× BamboUI's) |
| Anonymous / private dirty RAM | **BamboUI** | 10.4 vs 33.1 MiB anonymous (3.18×); 10.5 vs 33.1 MiB private dirty (3.14×) |
| Total virtual memory (`VmSize`) | **BamboUI** | 723.1 vs 1,154.6 MiB (iced 1.60×) |
| Disk size (app + library) | **iced** | ~23.4 MiB vs ~27.6 MiB in BamboUI (~15% less in iced) |
| Process threads | **BamboUI** | 8 vs 12 en iced |

BamboUI opens the window earlier, reaches first render much earlier, spends
less startup CPU, and now uses considerably less RAM (~3.2× less RSS, ~2.7×
less PSS, ~3.2× less anonymous). Under sustained animation iced consumes less
CPU than BamboUI in this run (trace 18.0% vs 24.0%), although BamboUI
has slightly less variation in the 5 s samples; iced's binary
(23.4 MiB) weighs a bit less than
`libbamboo.so` + app (27.6 MiB).

## Vulkan ICD selection in BamboUI

The previous run attributed the RAM difference to Rust apps being
lighter static binaries and BamboUI carrying `libbamboo.so`, `libicu`,
`libssl`, and system libraries. The breakdown by `/proc/<pid>/smaps` mappings
showed another main cause: when creating the Vulkan instance, the loader preloaded **all**
installed ICDs even though the app ends up rendering on the Intel HD 2500.
On this machine that included `libLLVM.so.20.1` (~45 MiB RSS, lavapipe/llvmpipe dependency),
the NVIDIA stack (~35 MiB), and other Vulkan ICDs (~15 MiB).

Rune avoided that cost by loading directly only the compositor GPU's Vulkan
driver. BamboUI now incorporates the same behavior
(`src/gpu/dawn/vulkan_icd.{hpp,cpp}`) using the standard loader:

- Detects DRM cards with any `connected` connector in
  `/sys/class/drm` and resolves their kernel driver (`i915`, `xe`, `amdgpu`,
  `nvidia`, `nouveau`, `msm`, `panfrost`, `v3d`, `asahi`, `virtio_gpu`, …).
- Finds ICD manifests whose name matches that driver in standard Vulkan
  directories (including NixOS and Flatpak) and temporarily sets
  `VK_DRIVER_FILES` and `VK_ICD_FILENAMES` to only them during
  Dawn instance creation and adapter request.
- Restores the environment afterward and verifies the adapter really is
  Vulkan; if not, destroys the restricted instance and retries with the
  full loader.
- Respects any standard user override (`VK_DRIVER_FILES`,
  `VK_ICD_FILENAMES`, `VK_ADD_DRIVER_FILES`, `VK_LOADER_DRIVERS_SELECT`,
  `VK_LOADER_DRIVERS_DISABLE`, `VK_INSTANCE_LAYERS`, etc.), offers
  `BAMBOO_VULKAN_ICD=0` to disable selection, and allows forcing an explicit
  list with `BAMBOO_VULKAN_ICD=/path/icd.json[:...]`.
- If there are no connected connectors, the driver is unknown, the
  manifest is missing, or the restricted adapter fails, it falls back to the previous full loader.

| Metric (animated BamboUI) | Before (full loader) | Now (compositor GPU ICD) |
| --- | ---: | ---: |
| RSS (`VmRSS`) | 132.7 MiB | **39.6 MiB** |
| PSS | 68.8 MiB | **26.8 MiB** |
| RssAnon / anonymous | 28.5 MiB | **10.4 MiB** |
| Private dirty | 29.1 MiB | **10.5 MiB** |
| `VmSize` | 1,034.9 MiB | **723.1 MiB** |
| First render (median) | 91.7 ms | **31.0 ms** |
| Visible window (median) | 301.4 ms | **196.4 ms** |

On this GPU only `libvulkan_intel_hasvk.so` (~3.5 MiB RSS) and
`libvulkan_intel.so` (~2.5 MiB) are mapped now, instead of the 9 installed ICDs.
The big saving is not loading foreign drivers; the full cause and mechanism
detail is in [BamboUI vs Rune](../rune/rune.md#vulkan-icd-selection-in-bamboui).

iced uses the OpenGL backend, so it does not compete for Vulkan ICDs; the system GL/EGL/Mesa stack is what remains mapped in its `RssFile`.

## Test environment

| Component | Detail |
| --- | --- |
| CPU | Intel Core i3-3240 @ 3.40 GHz (4 threads) |
| GPU | Intel HD Graphics 2500 (IVB GT1, Ivy Bridge, integrated) |
| Graphics driver | Mesa 25.2.8-0ubuntu0.24.04.4; Vulkan `hasvk` (no conforme) en BamboUI; OpenGL 4.2 Core Profile en iced |
| System RAM | 15 GiB |
| Kernel | Linux 6.8.0-134-generic x86_64 |
| Session | X11 (`DISPLAY=:1`), desktop with Mutter, 1920×1080, 96 DPI |
| C++ compiler | GCC 13.3.0 (`-O3`, CMake `Release`) |
| Rust compiler | rustc 1.97.0 (2d8144b78 2026-07-07) / cargo 1.97.0 (c980f4866 2026-06-30) |
| BamboUI build | CMake `Release`, target `bamboo_random_bench_example` (commit `404f626` + local Vulkan ICD selection change) |
| iced build | `cargo build --release -p iced_random_bench` (default release profile, `opt-level = 3`, no LTO) (commit `1778a67`) |
| Graphics backend | Vulkan via Dawn/WebGPU in BamboUI (loader restricted to Intel ICD); `iced_wgpu` 0.15.0-dev (wgpu 30.0.1) with `Backend::Hardware(Api::OpenGL)` in iced |
| CPU affinity | No `taskset` in the reported run |
| Background load | `loadavg` 1.70/1.56/1.25 → 1.65/1.58/1.28 (1/5/15 min) |

The machine is an active desktop (Xorg, Mutter, and background apps).
Both apps were measured sequentially in the same session; the data
serve to compare **BamboUI against iced** under these conditions,
not as absolute values of an isolated machine.

> **PSS warning:** in this session PSS splits file pages among
> all processes mapping them; the valid comparison is BamboUI
> versus iced measured back-to-back in this same session. Do not mix absolute PSS
> with pages of egui/GPUI/Rune measured in other sessions.

## Compared apps

Both apps render the **same deterministic scene**:

- **1080×760** window.
- Seed `0x5EED1234`.
- **25 cards** (5×5) generated with the same xorshift32 in C++ and Rust:
  value `000..999`, progress `000..100`, code `1000..9999`, and a color from an
  8-shade palette.
- **32 bars** in the footer with heights computed by the same integer
  formula from the frame.
- Same colors, radii, gaps, paddings, texts, and flex layout.
- Animation at **60 Hz** (`BENCH_ANIM=1`, default); `BENCH_ANIM=0`
  disables the timer/subscription to measure idle and startup.
- One-time print of `FIRST_RENDER_US <microseconds>` when entering the first
  frame/render.

| App | Code | Build | Binary / library |
| --- | --- | --- | --- |
| BamboUI | `examples/random_bench/{main.cpp,view.cpp,view.hpp}` | C++20, CMake `Release`, target `bamboo_random_bench_example` | 27.4 KB + `libbamboo.so` 28278 KB (27.6 MiB) |
| iced | `iced/examples/random_bench/{Cargo.toml,src/main.rs,README.md}` (new crate, core untouched) | Rust release, `cargo build --release -p iced_random_bench` | 23,916 KB (23.4 MiB), statically linked (except `libgcc_s`, `libm`, `libc`) |

- **BamboUI** was measured on commit `404f626` with the local
  `examples/random_bench` example added and the local Vulkan ICD selection
  change. **iced** was measured on commit `1778a675` (December 11,
  2026) of branch `main`, version **0.15.0-dev** (the latest published tag is
  0.14.0); the benchmark crate lives in
  `/home/julian/Documentos/Proyectos/iced/examples/random_bench`.
- **Backend chosen in iced:** `iced_wgpu` builds the `wgpu`
  30 instance with `InstanceFlags::empty()` in `wgpu/src/window/compositor.rs` and does not
  expose a public setting for `ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER`. On
  this GPU, Mesa `hasvk` declares `conformanceVersion 0.0.0.0` and `wgpu` hides
  the hardware Vulkan adapter; forcing Vulkan would only leave `llvmpipe`
  (CPU software rasterizer), which would not be comparable. To avoid
  comparing Vulkan hardware against software, the app selects
  `Backend::Hardware(Api::OpenGL)`, which uses the **Intel HD Graphics
  2500 hardware over OpenGL 4.2** (iced_wgpu log: `Selected: AdapterInfo { name:
  "Mesa Intel(R) HD Graphics 2500 (IVB GT1)", driver_info: "4.2 (Core
  Profile) Mesa 25.2.8", backend: Gl }`). **Important limitation:** BamboUI
  uses Dawn/WebGPU on Vulkan and iced uses `wgpu` on OpenGL; it is not the same
  API or the same driver, and iced keeps MSAAx4 active by default while
  BamboUI uses analytic SDF anti-aliasing. iced core was not modified.
- **Default fonts:** BamboUI uses **embedded Inter** with real weights.
  iced uses the **system sans-serif font** via cosmic-text/fontconfig
  (`Font::DEFAULT`, no embedded Inter), with real
  `Medium`/`Semibold`/`Bold` weights (the app requests those weights; the specific resolved font
  depends on the fonts installed on the system). The scene
  matches in content, data, colors, and geometry, but it is not a
  pixel-by-pixel comparison of the text rasterizer.
- **iced implementation:** the scene is drawn with `canvas::Program` and
  `canvas::Path`/`canvas::Frame`/`canvas::Text` primitives (text metrics
  precomputed once with `graphics::text::Paragraph`). Each `draw` re-emits
  the whole scene (static cards are not cached with
  `canvas::Cache`), keeping the same full-render-per-tick semantics as the other apps. It uses the iced
  features `advanced`, `canvas`, and `tokio` (for `time::every(16.667 ms)`), in addition to the defaults
  (`wgpu`, `vello-cpu`, `crisp`, `thread-pool`, `x11`, `wayland`, etc.).

## Methodology

1. **Startup (`BENCH_ANIM=0`):** 5 launches per app with warm
   shader/disk cache. Measured:
   - **Spawn → visible window:** wall-clock time from before `exec` until
     an `IsViewable` window with the expected title appears over X11.
     Includes dynamic loader, window creation, X11/WM, and first frame.
   - **First render (`FIRST_RENDER_US`):** mark each app prints when
     first entering its render/view-building function.
     In BamboUI it prints in view construction (`build`); in iced when entering
     `draw` of `canvas::Program` for the first time. It is not GPU `present`, but is
     comparable as a render-entry mark.
   - **CPU to visible:** process ticks (`utime + stime`) consumed
     until the window appears.
2. **Idle (`BENCH_ANIM=0`):** after 3 s settle, a 5 s sample without
   animation, two runs per app. The app schedules no periodic repaints.
   A 12-sample trace of 1 s and start/end window captures were also taken
   to check that content did not change.
3. **Animation (`BENCH_ANIM=1`):** 60 ticks per second; 3 s settle,
   two 5 s CPU samples per app, and a continuous 12-sample trace of
   1 s. The animated capture verification was repeated (three captures per
   app, ~1.05–1.05 s apart) to confirm both apps keep
   advancing.
4. **Memory:** reads `/proc/<pid>/status`, `/proc/<pid>/smaps_rollup`,
   and `/proc/<pid>/statm` with the app animated in steady state (after 3 s
   settle + 5 s sample). `MiB = kB / 1024`. The full table uses run 1;
   variation from run 2 is documented. Idle memory (`BENCH_ANIM=0`) was also
   measured. PSS splits shared memory between processes and depends on how many
   processes share each page at that moment.
5. **CPU:** percent of **one core** computed from `/proc/<pid>/stat` ticks
   over the exact sample interval. Includes all process threads (render, driver,
   worker, runtime, timer, etc.).
6. **Dedicated VRAM:** there is no per-process measurement on this integrated
   GPU; driver memory appearing in mapped buffers is included in
   RSS/PSS/RssFile, but dedicated VRAM cannot be isolated.

## Initialization

### Summary

| Metric | BamboUI | iced | Ratio |
| --- | ---: | ---: | ---: |
| Spawn → X window visible (median) | 196.4 ms | 243.7 ms | iced 1.24× |
| Range of 5 launches | 184.9–207.7 ms | 231.7–265.6 ms | — |
| First reported render (median) | 31.0 ms | 159.5 ms | iced 5.15× |
| First render range | 25.5–36.4 ms | 141.0–169.8 ms | — |
| CPU to visible window (median) | 0.12 s | 0.18 s | 1.50× |
| CPU to visible range | 0.11–0.12 s | 0.15–0.20 s | — |

### Individual samples

| Run | BamboUI visible | BamboUI first render | BamboUI CPU | iced visible | iced first render | iced CPU |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 187.1 ms | 25.5 ms | 0.12 s | 232.6 ms | 169.8 ms | 0.15 s |
| 2 | 196.4 ms | 31.1 ms | 0.12 s | 265.6 ms | 159.5 ms | 0.20 s |
| 3 | 199.0 ms | 36.4 ms | 0.12 s | 243.7 ms | 163.2 ms | 0.18 s |
| 4 | 184.9 ms | 31.0 ms | 0.11 s | 259.7 ms | 141.0 ms | 0.19 s |
| 5 | 207.7 ms | 29.7 ms | 0.12 s | 231.7 ms | 144.9 ms | 0.18 s |

In this scene and machine, BamboUI showed the visible window ~47 ms earlier
(~1.24×) and entered first render ~128 ms earlier (~5.15×), also consuming
less CPU to visible (0.12 s versus 0.18 s, ~1.50× less; iced 0.15–0.20 s
versus BamboUI's 0.11–0.12 s). BamboUI also has less spread
(first render 25.5–36.4 ms versus iced's 141.0–169.8 ms). BamboUI prints
`FIRST_RENDER_US` when building the view and iced when entering the first `draw`
of the canvas; iced also initializes cosmic-text/system fonts and the GL
pipeline on that path. Total CPU since launch measured later while
idle is also higher in iced (0.49 s versus 0.14 s in BamboUI), signaling that
its initialization spreads more CPU work outside the visible window.

## CPU

| Mode | BamboUI | iced |
| --- | ---: | ---: |
| Idle, 5 s sample (run 1) | **0.4%** (0.02 s CPU) | **0.0%** (0.00 s CPU) |
| Idle, 5 s sample (run 2) | **0.2%** (0.01 s CPU) | **0.0%** (0.00 s CPU) |
| Total CPU since launch while idle (run 1 / 2) | 0.14 / 0.14 s | 0.49 / 0.49 s |
| 60 Hz animation, 5 s sample (run 1) | 22.2% (1.11 s CPU) | **22.2%** (1.11 s CPU) |
| 60 Hz animation, 5 s sample (run 2) | 24.0% (1.20 s CPU) | **19.2%** (0.96 s CPU) |
| Total CPU since launch while animating (run 1 / 2) | 1.97 / 2.07 s | 2.20 / 1.98 s |
| Process threads (idle / animation) | **8 / 8** | 12 / 12 |

### Continuous 12 s trace at 60 Hz

Values as % of one core, one sample per second:

- **BamboUI:** `26.00, 22.99, 24.99, 23.99, 23.99, 22.99, 23.99, 22.99, 24.99, 25.99, 22.99, 23.99`
  → range 23.0–26.0%, median 24.0%.
- **iced:** `17.00, 16.00, 16.99, 17.99, 17.99, 18.99, 17.99, 18.99, 17.99, 16.99, 17.99, 17.99`
  → range 16.0–19.0%, median 18.0%.

In this run iced consumed less sustained CPU than BamboUI: trace median
18.0% vs 24.0% (~1.33× less) and 5 s samples 19.2–22.2% versus
22.2–24.0%. In the 12 s trace BamboUI varied 23.0–26.0% and iced 16.0–19.0%,
so both are reasonably stable, with iced somewhat lower in all
samples. iced uses 12 threads (includes async/tokio runtime and
`iced_wgpu`/GL workers) versus BamboUI's 8. This is consistent with iced using OpenGL +
MSAAx4 and retessellating the full scene on every `draw` (without caching
cards), while BamboUI rebuilds its view and paints with Dawn/WebGPU and
analytic anti-aliasing.

At idle both stay at ~0%: in the 12-sample 1 s verification the median was 0.0% in both; iced had 0 positive samples out of 12 (max 0.0%) and BamboUI 2 (max 1.0%). Captures at the start and end of those 12 s were **byte-for-byte identical** in both apps (yes), confirming no periodic repaints in mode 0.

## Full RAM

All values are in **kB** and **MiB** (`kB / 1024`) for the animated app in
steady state (run 1). The ratio column is `iced / BamboUI`.

### `/proc/<pid>/status`

| Metric | BamboUI | iced | Ratio | What it measures |
| --- | ---: | ---: | ---: | --- |
| `VmPeak` | 761.5 MiB (779732 kB) | 1,164.7 MiB (1192676 kB) | 1.53× | Peak process virtual memory |
| `VmSize` | 723.1 MiB (740488 kB) | 1,154.6 MiB (1182284 kB) | 1.60× | Current virtual memory size |
| `VmLck` | 0 kB | 0 kB | — | Pages locked in RAM |
| `VmPin` | 0 kB | 0 kB | — | Pinned pages |
| `VmHWM` | 39.6 MiB (40556 kB) | 127.8 MiB (130896 kB) | 3.23× | Peak resident memory (high-water mark) |
| `VmRSS` | 39.6 MiB (40556 kB) | 127.8 MiB (130896 kB) | 3.23× | Current resident memory |
| `RssAnon` | 10.4 MiB (10636 kB) | 33.1 MiB (33864 kB) | 3.18× | Resident anonymous pages (heap/stack) |
| `RssFile` | 28.0 MiB (28660 kB) | 94.8 MiB (97024 kB) | 3.39× | Mapped file pages (code, libs, data) |
| `RssShmem` | 1.2 MiB (1260 kB) | 0.0 MiB (8 kB) | 0.01× | Shared memory pages (shmem) |
| `VmData` | 90.7 MiB (92860 kB) | 62.9 MiB (64416 kB) | 0.69× | Data + heap + virtual stack segment |
| `VmStk` | 0.1 MiB (132 kB) | 0.1 MiB (132 kB) | 1.00× | Mapped stack |
| `VmExe` | 12 kB | 12112 kB | ≈1009× | Binary executable text segment |
| `VmLib` | 42.0 MiB (42980 kB) | 226.1 MiB (231568 kB) | 5.39× | Mapped shared library code |
| `VmPTE` | 0.3 MiB (316 kB) | 0.8 MiB (772 kB) | 2.44× | Page table entries |
| `VmSwap` | 0 kB | 0 kB | — | Swapped memory |
| `HugetlbPages` | 0 kB | 0 kB | — | hugetlbfs huge pages |

### `/proc/<pid>/smaps_rollup`

| Metric | BamboUI | iced | Ratio | What it measures |
| --- | ---: | ---: | ---: | --- |
| `Rss` | 39.6 MiB (40556 kB) | 127.8 MiB (130896 kB) | 3.23× | Total resident |
| `Pss` | 26.8 MiB (27484 kB) | 73.3 MiB (75105 kB) | 2.73× | Proportional resident (shared real RAM) |
| `Pss_Dirty` | 10.6 MiB (10824 kB) | 33.1 MiB (33868 kB) | 3.13× | PSS of dirty pages |
| `Pss_Anon` | 10.4 MiB (10636 kB) | 33.1 MiB (33864 kB) | 3.18× | PSS of anonymous memory |
| `Pss_File` | 15.4 MiB (15800 kB) | 40.3 MiB (41237 kB) | 2.61× | PSS of file pages |
| `Pss_Shmem` | 1.0 MiB (1047 kB) | 0.0 MiB (4 kB) | 0.00× | PSS of shared memory |
| `Shared_Clean` | 15688 kB | 84252 kB | 5.37× | Clean shared pages |
| `Shared_Dirty` | 108 kB | 8 kB | 0.07× | Dirty shared pages |
| `Private_Clean` | 13980 kB | 12772 kB | 0.91× | Clean private pages |
| `Private_Dirty` | 10780 kB | 33864 kB | 3.14× | Dirty private pages |
| `Referenced` | 39.6 MiB (40556 kB) | 127.8 MiB (130896 kB) | 3.23× | Pages referenced by the MMU |
| `Anonymous` | 10.4 MiB (10636 kB) | 33.1 MiB (33864 kB) | 3.18× | Resident anonymous memory |
| `KSM` | 0 kB | 0 kB | — | Pages deduplicated by KSM |
| `LazyFree` | 0 kB | 0 kB | — | Pages marked for lazy freeing |
| `AnonHugePages` | 0 kB | 0 kB | — | Anonymous hugepages (THP) |
| `ShmemPmdMapped` | 0 kB | 0 kB | — | Mapped shmem PMDs |
| `FilePmdMapped` | 0 kB | 0 kB | — | Mapped file PMDs |
| `Shared_Hugetlb` | 0 kB | 0 kB | — | Shared hugepages (hugetlbfs) |
| `Private_Hugetlb` | 0 kB | 0 kB | — | Private hugepages (hugetlbfs) |
| `Swap` | 0 kB | 0 kB | — | Swapped memory |
| `SwapPss` | 0 kB | 0 kB | — | PSS of swapped pages |
| `Locked` | 0 kB | 0 kB | — | Locked pages (mlock) |

### `/proc/<pid>/statm`

| Field | BamboUI | iced | Ratio | What it measures |
| --- | ---: | ---: | ---: | --- |
| `size` | 723.1 MiB (740488 kB) | 1,154.6 MiB (1182284 kB) | 1.60× | Total virtual size |
| `resident` | 39.6 MiB (40560 kB) | 127.8 MiB (130896 kB) | 3.23× | Resident |
| `shared` | 29.2 MiB (29920 kB) | 94.8 MiB (97032 kB) | 3.24× | Shared |
| `text` | 0.0 MiB (12 kB) | 11.8 MiB (12112 kB) | ≈1009× | Executable text |
| `lib` | 0 kB | 0 kB | — | Libraries |
| `data` | 90.8 MiB (92992 kB) | 63.0 MiB (64548 kB) | 0.69× | Data + stack |
| `dt` | 0 kB | 0 kB | — | Dirty pages |

**Variation between the two animated runs:** in run 2, BamboUI moved `VmRSS` +24 kB, `Pss` +24 kB, `RssAnon` +24 kB, and `Private_Dirty` +24 kB versus run 1; iced moved `VmRSS` -164 kB, `Pss` -210 kB, `RssAnon` +36 kB, and `Private_Dirty` +36 kB. Memory is stable between runs.

### Idle memory

Measurement with `BENCH_ANIM=0` after 3 s settle:

| Metric | BamboUI | iced |
| --- | ---: | ---: |
| `VmRSS` (run 1) | 36.2 MiB (37092 kB) | 127.8 MiB (130888 kB) |
| `Pss` (run 1) | 23.4 MiB (24003 kB) | 73.3 MiB (75011 kB) |
| `RssAnon` (run 1) | 7.0 MiB (7156 kB) | 33.1 MiB (33908 kB) |
| `Private_Dirty` (run 1) | 7.1 MiB (7304 kB) | 33.1 MiB (33908 kB) |
| Repeat `VmRSS` (run 2) | 36.2 MiB (37076 kB) | 127.9 MiB (130956 kB) |
| Repeat `Pss` (run 2) | 23.4 MiB (24008 kB) | 73.3 MiB (75009 kB) |
| Repeat `RssAnon` (run 2) | 7.0 MiB (7156 kB) | 33.0 MiB (33828 kB) |
| Repeat `Private_Dirty` (run 2) | 7.1 MiB (7304 kB) | 33.0 MiB (33828 kB) |
| Threads (idle) | 8 | 12 |

At idle iced uses 3.53× BamboUI's `VmRSS` (127.8 vs 36.2 MiB), 3.13× the `Pss` (73.3 vs 23.4 MiB), and 4.74× the anonymous memory (33.1 vs 7.0 MiB).

### Disk size and other data

| Data | BamboUI | iced |
| --- | ---: | ---: |
| App executable | 27.4 KB (0.0 MiB) | 23916 KB (23.4 MiB) |
| Main library | `libbamboo.so` 28278 KB (27.6 MiB) | Statically linked into the binary |
| App + main library | ~28306 KB (27.6 MiB) | 23916 KB (23.4 MiB) |
| Dynamic dependencies (`ldd`) | `libbamboo.so`, `libstdc++`, `libssl`, `libcrypto`, `libicuuc`, `libicudata`, `libc` | `libgcc_s`, `libm`, `libc` (GL/Vulkan se cargan desde `wgpu`) |
| Vulkan ICDs mapped at runtime | `libvulkan_intel.so`, `libvulkan_intel_hasvk.so` (~6 MiB RSS) | Does not use Vulkan (OpenGL backend); system GL/EGL/Mesa stack (includes libLLVM and NVIDIA libraries; ~75 MiB RSS) |
| Threads (`Threads`) | 8 idle, 8 animating | 12 (incluye runtime async/tokio y workers de `iced_wgpu`/GL) |

iced's standard binary in `target/release` is not stripped (keeps
symbols) and includes the `wgpu` renderer and the `vello-cpu` fallback compiled in
by default features. Built with the repo's `release-opt` profile
(LTO + strip) it would be smaller; the measurement uses `cargo build --release`.

## Reading the results

- **Initialization:** BamboUI opened the window ~1.24× earlier (196.4 vs 243.7 ms),
  entered first render ~5.15× earlier (31.0 vs 159.5 ms), and consumed ~1.50×
  less CPU to visible (0.12 vs 0.18 s), with narrower ranges. Total CPU
  since launch while idle is higher in iced (0.49 vs 0.14 s),
  because it initializes the font system, GL pipeline, and runtime in that span. First-render
  marks are render-function entry marks, not GPU `present`.
- **Idle:** both apps are event-driven when animation is off;
  both stayed at ~0% CPU in the 5 s samples and the 12 s trace
  (BamboUI had two isolated 1% ticks in the verification trace; iced
  0.0% in all 12 samples). Captures 12 s apart were byte-for-byte identical
  in both cases: no periodic repaints.
- **60 Hz animation:** in this run iced consumed ~1.33× less CPU in the
  trace (18.0% vs 24.0%) and in the 5 s samples it was 19.2–22.2% versus
  22.2–24.0% (tie in run 1, 1.25× advantage in run 2). This is consistent with iced using OpenGL + MSAAx4
  and retessellating the full scene on every `draw` (without caching
  cards), while BamboUI rebuilds its view and paints with Dawn/WebGPU and
  analytic anti-aliasing. iced uses 12 threads versus BamboUI's 8.
- **RAM:** BamboUI uses **~3.2× less RSS** (39.6 vs 127.8 MiB),
  **~2.7× less PSS** (26.8 vs 73.3 MiB), **~3.2× less anonymous memory**
  (10.4 vs 33.1 MiB), and **~3.1× less `Private_Dirty`** (10.5 vs 33.1 MiB).
  The remaining difference is mostly in `RssFile` (94.8 vs 28.0 MiB) and
  `RssAnon` (33.1 vs 10.4 MiB): iced has a bigger heap and more `VmExe`
  due to its static binary, while BamboUI keeps the minimal Vulkan/Intel stack.
- **Virtual memory:** BamboUI has less `VmSize` (723.1 vs 1,154.6 MiB,
  0.63×) and `VmPeak` (761.5 vs 1,164.7 MiB, 0.65×) because it does not map all ICDs
  and their dependencies. iced has less virtual `VmData` (62.9 vs 90.7 MiB)
  but more `VmLib` (226.1 vs 42.0 MiB); its `VmExe` is 11.8 MiB due to the
  static binary versus BamboUI's 12 kB. It is virtual memory, not
  resident.
- **Common points:** both ended with no swap, no hugepages, no locked/pinned pages,
  and 0 kB in KSM/LazyFree. BamboUI has more
  `RssShmem` (1.2 MiB vs 8 kB) and `Pss_Shmem` (1.0 MiB vs 4 kB); iced
  practically does not use shmem.
- **Disk size:** iced (23.4 MiB) weighs ~15% less than BamboUI's set
  (27.4 KB + 27.6 MiB `libbamboo.so`), although in resident memory
  BamboUI is now much lighter (~3.2× less RSS).
- **Threads:** BamboUI uses 8 threads; iced uses 12 (tokio runtime,
  `iced_wgpu`/GL workers, and font/async threads). CPU percentage
  includes all of them.

## Limitations and honesty about the measurement

- **Warm cache:** data is warm start; first cold open of each binary can be slower
  (initial shader compilation/GL cache, loading libraries, scanning
  system fonts with cosmic-text). Tables use the
  5 startup runs and later warm-cache samples.
- **Background load and shared PSS:** the desktop ran Xorg, Mutter, and
  background apps; `loadavg` was 1.70/1.56/1.25 → 1.65/1.58/1.28. No isolated environment or
  `taskset` was used. Do not compare absolute PSS across pages measured in different
  sessions; within this session the relative comparison is valid.
- **Vulkan ICD selection:** BamboUI's heuristic uses the DRM driver of
  cards with a `connected` connector. On hybrid laptops that can
  restrict Vulkan to the compositor GPU (usually integrated) even if the
  app requests `HighPerformance`; to force the dGPU the user can set
  `VK_DRIVER_FILES`/`VK_ICD_FILENAMES` or `BAMBOO_VULKAN_ICD`. If there are no
  connected connectors, the driver is unknown, or the manifest is missing,
  the full loader is used (previous behavior). Environment mutation is
  brief, serialized with a mutex, and restored after requesting the adapter.
- **Different backend in iced (OpenGL vs Vulkan):** `iced_wgpu` creates the
  instance with `InstanceFlags::empty()` and does not allow enabling
  `ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER`; with non-conformant Mesa `hasvk`,
  Vulkan would fall back to `llvmpipe` (CPU) and would be an unfair comparison. It
  forced `Backend::Hardware(Api::OpenGL)` on the Intel HD Graphics
  2500 hardware (Mesa 25.2.8, GL 4.2 Core Profile). BamboUI uses Dawn/WebGPU/Vulkan.
  Therefore CPU/RAM differences also include a different graphics API,
  different driver, and **MSAAx4** in iced versus BamboUI's analytic
  anti-aliasing; not everything can be attributed to the UI framework. iced
  core was not modified.
- **iced version:** branch `main` of the official repo at commit
  `1778a675` (Dec 11, 2026), version **0.15.0-dev**; the latest published tag
  is 0.14.0. Results may vary in the stable release.
- **Typography:** BamboUI uses embedded Inter with real weights; iced uses the
  system sans-serif font via cosmic-text/fontconfig (no embedded
  Inter) with real Medium/Semibold/Bold weights. The scene is identical in
  content, data, colors, layout, and formulas, but text width and glyph
  rasterization differ slightly (in iced the progress track width is measured
  with iced's own `Paragraph`).
- **iced app implementation:** draws the full scene with
  `canvas::Program` on every `draw`, without `canvas::Cache` for static
  parts; text metrics are computed once. A design with cached static
  geometry could reduce iced CPU. BamboUI also
  rebuilds the view every tick, but the CPU/GPU cost split is not identical.
- **Animation verification:** animated window captures were repeated
  (three per app, ~1.05–1.05 s apart) and both were checked to advance; the frame
  counter was not manually re-read in this run.
  Animation CPU figures are stable in both 5 s samples and
  in the 12 s trace.
- **Instantaneous memory and CPU:** figures are steady-state samples; two
  animated runs and two idle runs are included, with small variation (kB
  in RAM; tenths of a percentage point in animation CPU). Each card's `code`
  field is generated with the same xorshift32 but is not drawn, same
  as in the other apps. There is no user interaction or external content.
- **VRAM:** dedicated GPU memory per process was not measured; on this
  integrated Intel machine there is no `nvidia-smi`-style metric. Driver cost
  living in mapped buffers is inside RSS/PSS (part may be outside those metrics in the GL driver).
- **Different renderers:** BamboUI and iced have different painting models,
  rasterizers, and runtimes; this comparison measures the **cost of the
  same app** in each engine, not a claim about which is universally better.

## Reproduce

```bash
# BamboUI
cd /home/julian/Documentos/Proyectos/BamboUI
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target bamboo_random_bench_example -j"$(nproc)"
BENCH_ANIM=1 ./build/bamboo_random_bench_example
BENCH_ANIM=0 ./build/bamboo_random_bench_example

# Ver el efecto de un ICD manualmente (equivale a la selección automática)
BAMBOO_VULKAN_ICD=/usr/share/vulkan/icd.d/intel_hasvk_icd.json \
BENCH_ANIM=1 ./build/bamboo_random_bench_example
# Desactivar la selección automática y usar el loader completo
BAMBOO_VULKAN_ICD=0 BENCH_ANIM=1 ./build/bamboo_random_bench_example

# iced (repo oficial; commit medido 1778a675, rama main 0.15.0-dev)
cd /home/julian/Documentos/Proyectos/iced
cargo build --release -p iced_random_bench
BENCH_ANIM=1 ./target/release/iced_random_bench
BENCH_ANIM=0 ./target/release/iced_random_bench
```

The iced crate lives in `examples/random_bench/` inside the repo
`https://github.com/iced-rs/iced.git` (does not touch iced core). It uses
default features plus `advanced`, `canvas`, and `tokio`. The hardware GL
backend (`Backend::Hardware(Api::OpenGL)`) is configured in
`examples/random_bench/src/main.rs`. All figures (this run and the previous
run with the full loader) were measured locally with a benchmark harness not
committed to this repository.

## See also

- [BamboUI benchmark guide](../../../guides/benchmarks.md) — startup phases,
  `BAMBOO_BENCH`, and how to interpret warm start.
- [BamboUI vs GPUI](../gpui/gpui.md) — measured comparison with identical apps:
  startup, CPU, and full RAM.
- [BamboUI vs egui](../egui/egui.md) — measured comparison with identical apps:
  startup, CPU, and full RAM (wgpu/Vulkan hardware).
- [BamboUI vs iced](iced.md) — measured comparison with identical apps:
  startup, CPU, and full RAM (OpenGL backend documented).
- [BamboUI vs Rune](../rune/rune.md) — measured comparison with identical apps:
  startup, CPU, and full RAM (Vulkan hardware, documented ICD selection).
- [Architecture: Renderer](../../../architecture/renderer.md) — BamboUI GPU pipeline.
- iced repository: <https://github.com/iced-rs/iced>.
- Examples used: `examples/random_bench/` (BamboUI) and `examples/random_bench/` (iced repo).
