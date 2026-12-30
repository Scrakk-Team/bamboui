---
title: "BamboUI vs egui"
group: benchmarks
order: 20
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

> 🌐 [Leer en español](../../../../es/benchmarks/vs/egui/egui_02.md)

# BamboUI vs egui

Real comparison between **BamboUI** (C++20, Dawn/WebGPU on Vulkan) and
**egui/eframe** (Rust, `wgpu` on Vulkan, emilk's official repo) running
**the same desktop app** on the same machine and X11 session.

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
| Time to visible window | **BamboUI** | 272.4 ms vs 444.8 ms (~1.63× faster) |
| Time to first render | **BamboUI** | 58.5 ms vs 178.3 ms (~3.05× faster) |
| Initialization CPU to visible | **BamboUI** | 0.14 s vs 0.34 s (~2.43× less) |
| Idle CPU | **Tie** | 0.0–0.2% vs 0.0% (both near zero) |
| CPU animating at 60 Hz | **BamboUI** | 13.0% vs 14.8–16.0% (trace 13.0 vs 15.5%, ~1.19× less in BamboUI) |
| Resident memory (RSS, animated) | **BamboUI** | 39.5 MiB vs 139.1 MiB (egui uses 3.52× BamboUI's) |
| Shared real memory (PSS, animated) | **BamboUI** | 26.7 MiB vs 80.3 MiB (egui uses 3.00× BamboUI's) |
| Anonymous / private dirty RAM | **BamboUI** | 10.5 vs 29.4 MiB anonymous (2.81×); 10.6 vs 29.6 MiB private dirty (2.79×) |
| Total virtual memory (`VmSize`) | **BamboUI** | 723.1 vs 1,266.2 MiB (egui 1.75×) |
| Disk size (app + library) | **egui** | ~20.8 MiB vs ~27.7 MiB in BamboUI (~25% less in egui) |
| Process threads | **BamboUI** | 8 vs 9 idle / 10 animating in egui |

BamboUI starts earlier, consumes less initialization CPU, and now also
consumes less CPU than egui during animation (~13% vs ~15.5% of
one core in the trace); egui still has a smaller binary on disk
(~20.8 MiB), at the cost of much more resident RAM (~3.5× RSS and ~3.0× PSS).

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
| RSS (`VmRSS`) | 132.5 MiB | **39.5 MiB** |
| PSS | 122.9 MiB | **26.7 MiB** |
| RssAnon / anonymous | 28.5 MiB | **10.5 MiB** |
| Private dirty | 29.1 MiB | **10.6 MiB** |
| `VmSize` | 1,034.8 MiB | **723.1 MiB** |
| First render (median) | 65.6 ms | **58.5 ms** |
| Visible window (median) | 248.9 ms | **272.4 ms** |

On this GPU only `libvulkan_intel_hasvk.so` (~3.5 MiB RSS) and
`libvulkan_intel.so` (~2.5 MiB) are mapped now, instead of the 9 installed ICDs.
The big saving is not loading foreign drivers; the full cause and mechanism
detail is in [BamboUI vs Rune](../rune/rune.md#vulkan-icd-selection-in-bamboui).

egui uses `wgpu` over the full Vulkan loader: on this machine it still preloads lavapipe/libLLVM and the NVIDIA stack (~90 MiB RSS), which explains much of its `RssFile` and the RSS/PSS difference versus BamboUI.

## Test environment

| Component | Detail |
| --- | --- |
| CPU | Intel Core i3-3240 @ 3.40 GHz (4 threads) |
| GPU | Intel HD Graphics 2500 (IVB GT1, Ivy Bridge, integrated) |
| Graphics driver | Mesa 25.2.8-0ubuntu0.24.04.4; Vulkan `hasvk` with warning `MESA-INTEL: warning: Ivy Bridge Vulkan support is incomplete` |
| System RAM | 15 GiB |
| Kernel | Linux 6.8.0-134-generic x86_64 |
| Session | X11 (`DISPLAY=:1`), desktop with Mutter, 1920×1080, 96 DPI |
| C++ compiler | GCC 13.3.0 (`-O3`, CMake `Release`) |
| Rust compiler | rustc 1.95.0 (59807616e 2026-04-14) / cargo 1.95.0 (f2d3ce0bd 2026-03-21) |
| BamboUI build | CMake `Release`, target `bamboo_random_bench_example` (commit `a9c1119` + Vulkan ICD selection and paint-only) |
| egui build | `cargo build --release -p egui_random_bench` (egui release profile, `opt-level = 2`) (commit `74e4dac`) |
| Graphics backend | Vulkan via Dawn/WebGPU in BamboUI (loader restricted to Intel ICD); Vulkan via `wgpu` 30.0.0 in egui (eframe 0.38.1) |
| CPU affinity | No `taskset` in the reported run |
| Background load | `loadavg` 6.45 at start and 2.99 at end (1/5/15 min: 6.45/4.58/3.31 → 2.99/3.92/3.20) |

The machine is an active desktop (Xorg, Mutter, and background apps).
Both apps were measured sequentially in the same session; the data
serve to compare **BamboUI against egui** under these conditions,
not as absolute values of an isolated machine.

Both apps used the same hardware Vulkan adapter (Intel HD Graphics 2500);
egui's startup log shows `BENCH_BACKEND AdapterInfo { ... backend: Vulkan, name: "Intel(R) HD Graphics 2500 (IVB GT1)" }`.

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
| BamboUI | `examples/random_bench/{main.cpp,view.cpp,view.hpp}` | C++20, CMake `Release`, target `bamboo_random_bench_example` | 36.6 KB + `libbamboo.so` 28,288.2 KB (27.6 MiB) |
| egui | `egui/examples/random_bench/{Cargo.toml,src/main.rs}` (new crate, core untouched) | Rust release, `cargo build --release -p egui_random_bench` | 21,285.6 KB (20.8 MiB), statically linked |

- **BamboUI** was measured on commit `a9c1119` with the local
  `examples/random_bench` example added and the Vulkan ICD selection and
  paint-only improvements. **egui** was measured on commit `74e4dac` (egui 0.38.1). The benchmark
  crate lives in
  `/home/julian/Documentos/Proyectos/egui/examples/random_bench`.
- **Backend chosen in egui:** `eframe` with the default `wgpu` renderer.
  On this GPU, `wgpu` hides Ivy Bridge's Vulkan adapter because Mesa
  `hasvk` declares `conformanceVersion 0.0.0.0`; without extra configuration
  it would fall back to OpenGL or llvmpipe (software Vulkan). The app forces
  `Backends::VULKAN` and `InstanceFlags::ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER`
  in `src/main.rs` to use the same Vulkan hardware as BamboUI
  (Intel HD Graphics 2500, Mesa 25.2.8).
- **Default fonts:** BamboUI uses **embedded Inter** with real weights
  (regular/medium/semibold/bold). egui uses its default embedded proportional font
  (**Ubuntu-Light**) plus Hack/NotoEmoji/icons and system font fallback; in egui 0.38 `FontId` has no weight axis, so medium/semibold/bold weights are approximated with a second offset pass
  (0.3–0.8 px). The scene matches in content, data, colors, and geometry,
  but it is not a pixel-by-pixel rasterizer comparison.

## Methodology

1. **Startup (`BENCH_ANIM=0`):** 5 launches per app with warm
   shader/disk cache. Measured:
   - **Spawn → visible window:** wall-clock time from before `exec` until
     an `IsViewable` window with the expected title appears over X11.
     Includes dynamic loader, window creation, X11/WM, and first frame.
   - **First render (`FIRST_RENDER_US`):** mark each app prints when
     first entering its render/view-building function.
     In BamboUI it prints in view construction (`build`); in egui when entering
     its render function for the first time. It is not GPU `present`, but is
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
   app, ~1.05–1.06 s apart) to confirm both apps keep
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

| Metric | BamboUI | egui | Ratio |
| --- | ---: | ---: | ---: |
| Spawn → X window visible (median) | 272.4 ms | 444.8 ms | egui 1.63× |
| Range of 5 launches | 229.7–310.7 ms | 428.6–455.2 ms | — |
| First reported render (median) | 58.5 ms | 178.3 ms | egui 3.05× |
| First render range | 44.6–61.4 ms | 155.4–196.8 ms | — |
| CPU to visible window (median) | 0.14 s | 0.34 s | 2.43× |
| CPU to visible range | 0.13–0.15 s | 0.32–0.37 s | — |

### Individual samples

| Run | BamboUI visible | BamboUI first render | BamboUI CPU | egui visible | egui first render | egui CPU |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 272.4 ms | 46.6 ms | 0.14 s | 448.6 ms | 178.3 ms | 0.32 s |
| 2 | 298.7 ms | 61.4 ms | 0.14 s | 428.6 ms | 173.7 ms | 0.34 s |
| 3 | 310.7 ms | 60.5 ms | 0.15 s | 444.6 ms | 188.5 ms | 0.34 s |
| 4 | 229.7 ms | 58.5 ms | 0.13 s | 444.8 ms | 155.4 ms | 0.37 s |
| 5 | 248.8 ms | 44.6 ms | 0.14 s | 455.2 ms | 196.8 ms | 0.34 s |

In this scene and machine, BamboUI showed the visible window ~172.4 ms earlier
(~1.63×) and entered first render ~119.7 ms earlier (~3.05×),
consuming ~2.43× less CPU to visible (0.14 s versus 0.34 s). BamboUI also has less spread in this
sample (visible 229.7–310.7 ms versus egui's 428.6–455.2 ms,
and first render 44.6–61.4 ms versus 155.4–196.8 ms). In egui the extra cost is split between the 20.8 MiB static binary, the Rust/eframe runtime, and `winit` + `wgpu` initialization (adapter, device, and Vulkan surface).

## CPU

| Mode | BamboUI | egui |
| --- | ---: | ---: |
| Idle, 5 s sample (run 1) | **0.2% (0.01 s CPU)** | **0.0% (0.00 s CPU)** |
| Idle, 5 s sample (run 2) | **0.0% (0.00 s CPU)** | **0.0% (0.00 s CPU)** |
| Total CPU since launch while idle (run 1 / 2) | 0.16 s / 0.16 s | 0.34 s / 0.32 s |
| 60 Hz animation, 5 s sample (run 1) | **13.0% (0.65 s CPU)** | 14.8% (0.74 s CPU) |
| 60 Hz animation, 5 s sample (run 2) | **13.0% (0.65 s CPU)** | 16.0% (0.80 s CPU) |
| Total CPU since launch while animating (run 1 / 2) | 1.22 s / 1.23 s | 1.56 s / 1.62 s |
| Process threads (idle / animation) | **8 / 8** | 9 / 10 |

### Continuous 12 s trace at 60 Hz

Values as % of one core, one sample per second:

- **BamboUI:** `14.00, 13.00, 12.99, 14.99, 14.00, 12.00, 14.00, 12.99, 13.99, 13.00, 12.99, 13.00`
  → range 12.0–15.0%, median 13.0%.
- **egui:** `16.00, 15.00, 15.99, 14.99, 14.99, 15.99, 15.00, 15.99, 15.00, 14.99, 16.00, 16.00`
  → range 15.0–16.0%, median 15.5%.

BamboUI consumed **~1.19× less CPU** than egui in the trace
(median 13.0% vs 15.5%) and 13.0% versus 14.8–16.0% in the two
5 s samples. egui records its immediate paint commands and submits them with `wgpu`; BamboUI updates the 32 bars and two frame labels paint-only over an already-built tree and redraws the frame. The measurement measures each app's real cost in this scene, not just the isolated renderer.

At idle both stay at ~0%: in the 12-sample 1 s verification the
median was 0.0% in both; egui had 0 positive sample(s) out of 12
(max 0.0%) and BamboUI 1 (max 1.0%). Captures at the
start and end of those 12 s were **byte-for-byte identical** in both apps,
confirming no periodic repaints in mode 0.

## Full RAM

All values are in **kB** and **MiB** (`kB / 1024`) for the animated app in
steady state (run 1). The ratio column is `egui / BamboUI`.

### `/proc/<pid>/status`

| Metric | BamboUI | egui | Ratio | What it measures |
| --- | ---: | ---: | ---: | --- |
| `VmPeak` | 735.5 MiB (753164 kB) | 1,266.2 MiB (1296564 kB) | 1.72× | Peak process virtual memory |
| `VmSize` | 723.1 MiB (740472 kB) | 1,266.2 MiB (1296564 kB) | 1.75× | Current virtual memory size |
| `VmLck` | 0 kB | 0 kB | — | Pages locked in RAM |
| `VmPin` | 0 kB | 0 kB | — | Pinned pages |
| `VmHWM` | 39.5 MiB (40400 kB) | 139.1 MiB (142404 kB) | 3.52× | Peak resident memory (high-water mark) |
| `VmRSS` | 39.5 MiB (40400 kB) | 139.1 MiB (142404 kB) | 3.52× | Current resident memory |
| `RssAnon` | 10.5 MiB (10716 kB) | 29.4 MiB (30072 kB) | 2.81× | Resident anonymous pages (heap/stack) |
| `RssFile` | 27.8 MiB (28424 kB) | 107.0 MiB (109532 kB) | 3.85× | Mapped file pages (code, libs, data) |
| `RssShmem` | 1.2 MiB (1260 kB) | 2.7 MiB (2800 kB) | 2.22× | Shared memory pages (shmem) |
| `VmData` | 90.7 MiB (92860 kB) | 77.3 MiB (79136 kB) | 0.85× | Data + heap + virtual stack segment |
| `VmStk` | 0.1 MiB (132 kB) | 0.1 MiB (136 kB) | 1.03× | Mapped stack |
| `VmExe` | 16 kB | 12076 kB | ≈755× | Binary executable text segment |
| `VmLib` | 42.0 MiB (42988 kB) | 266.0 MiB (272336 kB) | 6.34× | Mapped shared library code |
| `VmPTE` | 0.3 MiB (312 kB) | 0.9 MiB (904 kB) | 2.90× | Page table entries |
| `VmSwap` | 0 kB | 0 kB | — | Swapped memory |
| `HugetlbPages` | 0 kB | 0 kB | — | hugetlbfs huge pages |

### `/proc/<pid>/smaps_rollup`

| Metric | BamboUI | egui | Ratio | What it measures |
| --- | ---: | ---: | ---: | --- |
| `Rss` | 39.5 MiB (40400 kB) | 139.1 MiB (142404 kB) | 3.52× | Total resident |
| `Pss` | 26.7 MiB (27366 kB) | 80.3 MiB (82214 kB) | 3.00× | Proportional resident (shared real RAM) |
| `Pss_Dirty` | 10.6 MiB (10904 kB) | 29.6 MiB (30323 kB) | 2.78× | PSS of dirty pages |
| `Pss_Anon` | 10.5 MiB (10716 kB) | 29.4 MiB (30072 kB) | 2.81× | PSS of anonymous memory |
| `Pss_File` | 15.2 MiB (15602 kB) | 49.1 MiB (50324 kB) | 3.23× | PSS of file pages |
| `Pss_Shmem` | 1.0 MiB (1047 kB) | 1.8 MiB (1817 kB) | 1.74× | PSS of shared memory |
| `Shared_Clean` | 15612 kB | 95004 kB | 6.09× | Clean shared pages |
| `Shared_Dirty` | 108 kB | 180 kB | 1.67× | Dirty shared pages |
| `Private_Clean` | 13820 kB | 16952 kB | 1.23× | Clean private pages |
| `Private_Dirty` | 10860 kB | 30268 kB | 2.79× | Dirty private pages |
| `Referenced` | 39.5 MiB (40400 kB) | 139.1 MiB (142404 kB) | 3.52× | Pages referenced by the MMU |
| `Anonymous` | 10.5 MiB (10716 kB) | 29.4 MiB (30072 kB) | 2.81× | Resident anonymous memory |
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

| Field | BamboUI | egui | Ratio | What it measures |
| --- | ---: | ---: | ---: | --- |
| `size` | 723.1 MiB (740472 kB) | 1,266.2 MiB (1296564 kB) | 1.75× | Total virtual size |
| `resident` | 39.5 MiB (40400 kB) | 139.1 MiB (142404 kB) | 3.52× | Resident |
| `shared` | 29.0 MiB (29684 kB) | 109.7 MiB (112332 kB) | 3.78× | Shared |
| `text` | 0.0 MiB (16 kB) | 11.8 MiB (12076 kB) | ≈755× | Executable text |
| `lib` | 0 kB | 0 kB | — | Libraries |
| `data` | 90.8 MiB (92992 kB) | 77.4 MiB (79272 kB) | 0.85× | Data + stack |
| `dt` | 0 kB | 0 kB | — | Dirty pages |

**Variation between the two animated runs:** in run 2, BamboUI moved `VmRSS` +24 kB, `Pss` +32 kB, `RssAnon` +24 kB, `Private_Dirty` +32 kB; egui moved `VmRSS` -196 kB, `Pss` -164 kB, `RssAnon` +12 kB, `Private_Dirty` +12 kB. Memory is stable between runs.

### Idle memory

Measurement with `BENCH_ANIM=0` after 3 s settle:

| Metric | BamboUI | egui |
| --- | ---: | ---: |
| `VmRSS` (run 1) | 35.9 MiB (36756 kB) | 137.8 MiB (141072 kB) |
| `Pss` (run 1) | 23.2 MiB (23711 kB) | 79.0 MiB (80874 kB) |
| `RssAnon` (run 1) | 6.9 MiB (7116 kB) | **10,5 MiB** |
| `Private_Dirty` (run 1) | 19.6 MiB (20028 kB) | **10,6 MiB** |
| Repeat `VmRSS` (run 2) | 35.9 MiB (36740 kB) | 138.0 MiB (141280 kB) |
| Repeat `Pss` (run 2) | 23.2 MiB (23716 kB) | 79.2 MiB (81121 kB) |
| Repeat `RssAnon` (run 2) | 6.9 MiB (7116 kB) | 28.4 MiB (29128 kB) |
| Repeat `Private_Dirty` (run 2) | 7.1 MiB (7292 kB) | **10,6 MiB** |
| Threads (idle) | 8 | 9 |

At idle egui uses 3.84× BamboUI's `VmRSS` (137.8 vs 35.9 MiB), 3.41× the `Pss` (79.0 vs 23.2 MiB), and 4.09× the anonymous memory (28.5 vs 6.9 MiB).

### Disk size and other data

| Data | BamboUI | egui |
| --- | ---: | ---: |
| App executable | 36.6 KB (0.0 MiB) | 21,285.6 KB (20.8 MiB) |
| Main library | `libbamboo.so` 28,288.2 KB (27.6 MiB) | Statically linked into the binary |
| App + main library | ~28,324.8 KB (27.7 MiB) | 21,285.6 KB (20.8 MiB) |
| Dynamic dependencies (`ldd`) | `libbamboo.so`, `libstdc++`, `libssl`, `libcrypto`, `libicuuc`, `libicudata`, `libc` | `libgcc_s`, `libm`, `libc` (Vulkan loaded from `wgpu`) |
| Vulkan ICDs mapped at runtime | `libvulkan_intel.so`, `libvulkan_intel_hasvk.so` (~6 MiB RSS) | Full Vulkan loader via `wgpu` (all ICDs, including libLLVM/lavapipe and NVIDIA: ~90 MiB RSS) |
| Threads (`Threads`) | 8 idle, 8 animating | 9 idle / 10 animating (includes the app timer thread) |

egui's binary is static and does not carry `libicu`/`libssl`; even so,
BamboUI has less RSS after restricting the Vulkan loader to the compositor GPU.

## Reading the results

- **Initialization:** BamboUI opened the window ~1.63× earlier and reached first
  render ~3.05× earlier, with ~2.43× less startup CPU
  (0.14 s vs 0.34 s). In egui the extra cost is split between the 20.8 MiB static binary, the Rust/eframe runtime, and `winit` + `wgpu` initialization (adapter, device, and Vulkan surface).
- **Idle:** both apps are event-driven when animation is off;
  both stayed at ~0% CPU in the verification trace (egui with
  0 positive sample(s) out of 12, max 0.0%; BamboUI with 1,
  max 1.0%). Captures 12 s apart were byte-for-byte identical in both
  cases: no periodic repaints.
- **60 Hz animation:** BamboUI consumed ~1.19× less CPU in the trace
  (median 13.0% vs 15.5%) and 13.0% versus 14.8–16.0% in the
  5 s samples. egui records its immediate paint commands and submits them with `wgpu`; BamboUI updates the 32 bars and two frame labels paint-only over an already-built tree and redraws the frame. The measurement measures each app's real cost in this scene, not just the isolated renderer.
- **RAM:** BamboUI uses **~3.52× less RSS** (39.5 vs 139.1 MiB),
  **~3.00× less PSS** (26.7 vs 80.3 MiB), **~2.81× less anonymous memory**
  (10.5 vs 29.4 MiB), and **~2.79× less `Private_Dirty`**
  (10.6 vs 29.6 MiB). egui's excess is split between file pages, anonymous memory, and shmem (see tables). BamboUI's private memory is far lower after stopping preloading foreign ICDs and avoiding per-frame rebuild; egui keeps a heavier heap and static binary.
- **Virtual memory:** BamboUI has less `VmSize` (723.1 vs 1,266.2 MiB,
  0.57×) and `VmPeak` (735.5 vs 1,266.2 MiB, 0.58×) because it does not map
  all ICDs and their dependencies. BamboUI has more virtual `VmData` (90.7 vs 77.3 MiB)
  and less `VmLib` (42.0 vs 266.0 MiB); egui has `VmExe` of 11.8 MiB
  versus BamboUI's 16 kB. It is virtual memory, not resident.
- **Common points:** both ended with no swap, no hugepages, no locked/pinned pages,
  and 0 kB in KSM/LazyFree. `RssShmem` measures 1.2 MiB in
  BamboUI versus 2.7 MiB in egui (`Pss_Shmem` 1.0 vs 1.8 MiB), a small fraction of the total.
- **Disk size:** egui's binary (20.8 MiB) weighs ~25% less than BamboUI's whole set (~27.7 MiB), although in resident memory BamboUI is now much lighter (~3.5× less RSS). egui's larger executable explains its `VmExe` and part of its private file pages.
- **Threads:** BamboUI uses 8 threads; egui uses 9 idle and 10 animating (includes the app timer thread). CPU percentage includes all of them.

## Limitations and honesty about the measurement

- **Warm cache:** data is warm start; first cold open of each binary can be slower
  (initial shader compilation, loading libraries from disk, `fontconfig`/Mesa
  caches). Tables use the
  5 startup runs and later warm-cache samples.
- **Background load and shared PSS:** the desktop ran Xorg, Mutter, and
  background apps; `loadavg` was 6.45 at start and 2.99 at end (1/5/15 min: 6.45/4.58/3.31 → 2.99/3.92/3.20). No isolated environment or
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
- **Non-conformant Vulkan backend:** the Ivy Bridge GPU declares `conformanceVersion
  0.0.0.0` in Mesa `hasvk`; `wgpu` hides it by default. Vulkan +
  `ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER` was explicitly forced so
  egui uses the same hardware GPU as BamboUI, instead of falling back to OpenGL or
  llvmpipe. Even so, BamboUI uses Dawn/WebGPU and egui uses `wgpu`, two
  different Vulkan implementations with different initialization and submission
  costs; the incomplete Ivy Bridge support warning applies to both.
- **Typography:** BamboUI renders with embedded Inter and real weights; egui
  uses embedded Ubuntu-Light (plus system fallback) and approximates weights
  with a double pass, because its `FontId` has no weight axis. The scene is
  identical in content, data, colors, layout, and formulas, but text width
  and glyph rasterization differ slightly (for example, the progress bar width
  depends on the `%` text).
- **Animation verification:** animated window captures were repeated
  (three per app, ~1.05–1.06 s apart) and both were checked to advance; the frame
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
  living in mapped buffers is inside RSS/PSS.
- **Different renderers:** BamboUI and egui have different painting models,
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

# egui (repo oficial; commit medido 74e4dac, egui 0.38.1)
cd /home/julian/Documentos/Proyectos/egui
cargo build --release -p egui_random_bench
BENCH_ANIM=1 ./target/release/egui_random_bench
BENCH_ANIM=0 ./target/release/egui_random_bench
```

The egui crate lives in `examples/random_bench/` inside the repo
`https://github.com/emilk/egui.git` (does not touch its core). It uses the repo's `rust-toolchain`
(1.95.0) and `eframe` with default features; the app configures
`wgpu` with Vulkan backend and `ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER` in
`examples/random_bench/src/main.rs` for this GPU. All figures (this run and the previous
run with the full loader) were measured locally with a benchmark harness not
committed to this repository.

## See also

- [BamboUI benchmark guide](../../../guides/benchmarks.md) — startup phases,
  `BAMBOO_BENCH`, and how to interpret warm start.
- [BamboUI vs GPUI](../gpui/gpui.md) — measured comparison with identical apps:
  startup, CPU, and full RAM.
- [BamboUI vs egui](../egui/egui.md) — measured comparison with identical apps:
  startup, CPU, and full RAM (wgpu/Vulkan hardware).
- [BamboUI vs iced](../iced/iced.md) — measured comparison with identical apps:
  startup, CPU, and full RAM (OpenGL backend documented).
- [BamboUI vs Rune](../rune/rune.md) — measured comparison with identical apps:
  startup, CPU, and full RAM (Vulkan hardware, documented ICD selection).
- [Architecture: Renderer](../../../architecture/renderer.md) — BamboUI GPU pipeline.
- egui repository: <https://github.com/emilk/egui>.
- Examples used: `examples/random_bench/` (BamboUI) and `examples/random_bench/` (egui repo).
