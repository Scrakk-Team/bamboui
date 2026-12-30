---
title: "BamboUI vs GPUI"
group: benchmarks
order: 10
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

> 🌐 [Leer en español](../../../../es/benchmarks/vs/gpui/gpui.md)

# BamboUI vs GPUI

Real comparison between **BamboUI** (C++20, Dawn/WebGPU on Vulkan) and
**GPUI** (Rust, `wgpu`/Vulkan, Zed Industries standalone repo) running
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
| Time to visible window | **BamboUI** | 214.2 ms vs 512.4 ms (~2.39× faster) |
| Time to first render | **BamboUI** | 35.5 ms vs 371.4 ms (~10.46× faster) |
| Initialization CPU to visible | **BamboUI** | 0.12 s vs 0.46 s (~3.83× less) |
| Idle CPU | **Tie** | 0.2% vs 0.4% (both near zero) |
| CPU animating at 60 Hz | **GPUI** | 19.8–20.6% vs 23.4–26.8% (trace 20.0 vs 24.0%, ~1.20× less in GPUI) |
| Resident memory (RSS, animated) | **BamboUI** | 39.6 MiB vs 166.2 MiB (GPUI uses 4.20× BamboUI's) |
| Shared real memory (PSS, animated) | **BamboUI** | 26.8 MiB vs 100.6 MiB (GPUI uses 3.75× BamboUI's) |
| Anonymous / private dirty RAM | **BamboUI** | 10.4 vs 44.8 MiB anonymous (4.32×); 10.5 vs 44.8 MiB private dirty (4.26×) |
| Total virtual memory (`VmSize`) | **BamboUI** | 723.2 vs 1,419.3 MiB (GPUI 1.96×) |
| Disk size (app + library) | **BamboUI** | ~27.6 MiB vs ~163.1 MiB in GPUI (GPUI ~5.9× more; includes debug info) |
| Process threads | **BamboUI** | 8 vs 14 |

BamboUI starts much earlier, consumes considerably less initialization CPU,
and now uses much less RAM than GPUI (~4.2× less RSS, ~3.8× less PSS, and
~4.3× less anonymous memory); GPUI still sustains animation with slightly
less CPU in this scene (~20% vs ~24% median trace in BamboUI),
at the cost of more memory and a 163.1 MiB binary with debug info.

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
| RSS (`VmRSS`) | 132.0 MiB | **39.6 MiB** |
| PSS | 121.9 MiB | **26.8 MiB** |
| RssAnon / anonymous | 28.5 MiB | **10.4 MiB** |
| Private dirty | 28.6 MiB | **10.5 MiB** |
| `VmSize` | 1,034.9 MiB | **723.2 MiB** |
| First render (median) | 126.6 ms | **35.5 ms** |
| Visible window (median) | 435.1 ms | **214.2 ms** |

On this GPU only `libvulkan_intel_hasvk.so` (~3.5 MiB RSS) and
`libvulkan_intel.so` (~2.5 MiB) are mapped now, instead of the 9 installed ICDs.
The big saving is not loading foreign drivers; the full cause and mechanism
detail is in [BamboUI vs Rune](../rune/rune.md#vulkan-icd-selection-in-bamboui).

GPUI uses `wgpu` over the full Vulkan loader: on this machine it still preloads lavapipe/libLLVM and the NVIDIA stack (~90 MiB RSS), which explains much of its `RssFile` and the RSS/PSS difference versus BamboUI.

## Test environment

| Component | Detail |
| --- | --- |
| CPU | Intel Core i3-3240 @ 3.40 GHz (4 threads) |
| GPU | Intel HD Graphics 2500 (IVB GT1, Ivy Bridge, integrated) |
| Graphics driver | Mesa 25.2.8-0ubuntu0.24.04.4; Vulkan `hasvk` with warning `MESA-INTEL: warning: Ivy Bridge Vulkan support is incomplete` |
| System RAM | 15 GiB |
| Kernel | Linux 6.8.0-134-generic x86_64 |
| Session | X11 (`DISPLAY=:1`), desktop with Mutter, 1920×1080 |
| C++ compiler | GCC 13.3.0 (`-O3`, CMake `Release`) |
| Rust compiler | rustc 1.100.0 (0ef1bc386 2026-11-09) / cargo 1.100.0 (3acc79c0c 2026-11-05) |
| BamboUI build | CMake `Release`, target `bamboo_random_bench_example` (commit `404f626` + local Vulkan ICD selection change) |
| GPUI build | `cargo build --release -p gpui --example random_bench` (commit `edf25d5`) |
| Graphics backend | Vulkan via Dawn/WebGPU in BamboUI (loader restricted to Intel ICD); Vulkan via `wgpu` in GPUI |
| CPU affinity | No `taskset` in the reported run |
| Background load | `loadavg` 1.26/1.48/1.26 → 1.76/1.58/1.32 (1/5/15 min) |

The machine is an active desktop (Xorg, Mutter, and background apps).
Both apps were measured sequentially in the same session; the data
serve to compare **BamboUI against GPUI** under these conditions,
not as absolute values of an isolated machine.

GPUI was measured on the same hardware Vulkan adapter (Intel HD Graphics 2500)
as BamboUI. Absolute PSS is not mixed with pages measured in other sessions.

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
| GPUI | `crates/gpui/examples/random_bench.rs` | Rust release, `cargo build --release -p gpui --example random_bench` | 166,988 KB (163.1 MiB), statically linked (includes release-profile debug info) |

- **BamboUI** was measured on commit `404f626` with the local
  `examples/random_bench` example added and the local Vulkan ICD selection
  change. **GPUI** was measured on commit `edf25d5`, the same repo
  `https://github.com/zed-industries/gpui.git`; the example lives in
  `crates/gpui/examples/random_bench.rs`.
- **GPU and rasterization:** the GPU draws the same geometry and the same
  colors, but each engine uses its own text rasterizer and default
  font (BamboUI uses embedded Inter; GPUI uses the system font), so there can be small typography differences, not
  content or layout differences.
- **Backend:** both use hardware Vulkan; BamboUI via Dawn/WebGPU and GPUI via
  `wgpu`. GPUI's scene is reconstructed with its retained GPUI model and
  the same 60 Hz timer as the other apps.

## Methodology

1. **Startup (`BENCH_ANIM=0`):** 5 launches per app with warm
   shader/disk cache. Measured:
   - **Spawn → visible window:** wall-clock time from before `exec` until
     an `IsViewable` window with the expected title appears over X11.
     Includes dynamic loader, window creation, X11/WM, and first frame.
   - **First render (`FIRST_RENDER_US`):** mark each app prints when
     first entering its render/view-building function.
     In BamboUI it prints in view construction (`build`); in GPUI when entering
     its render/view-building function. It is not GPU `present`, but is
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
   app, ~1.04–1.05 s apart) to confirm both apps keep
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

| Metric | BamboUI | GPUI | Ratio |
| --- | ---: | ---: | ---: |
| Spawn → X window visible (median) | 214.2 ms | 512.4 ms | GPUI 2.39× |
| Range of 5 launches | 182.0–227.1 ms | 475.6–586.8 ms | — |
| First reported render (median) | 35.5 ms | 371.4 ms | GPUI 10.46× |
| First render range | 25.6–45.1 ms | 367.4–462.7 ms | — |
| CPU to visible window (median) | 0.12 s | 0.46 s | 3.83× |
| CPU to visible range | 0.11–0.13 s | 0.44–0.48 s | — |

### Individual samples

| Run | BamboUI visible | BamboUI first render | BamboUI CPU | GPUI visible | GPUI first render | GPUI CPU |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 201.1 ms | 25.6 ms | 0.11 s | 586.8 ms | 462.7 ms | 0.47 s |
| 2 | 214.2 ms | 36.5 ms | 0.12 s | 512.4 ms | 371.4 ms | 0.48 s |
| 3 | 227.1 ms | 35.5 ms | 0.12 s | 475.6 ms | 368.3 ms | 0.44 s |
| 4 | 182.0 ms | 32.0 ms | 0.12 s | 518.7 ms | 388.5 ms | 0.46 s |
| 5 | 223.2 ms | 45.1 ms | 0.13 s | 485.6 ms | 367.4 ms | 0.45 s |

In this scene and machine, BamboUI showed the visible window ~298 ms earlier
(~2.39×) and entered first render ~336 ms earlier (~10.46×), consuming ~3.83×
less CPU to visible (0.12 s versus 0.46 s). BamboUI also has less
spread in this sample (visible 182.0–227.1 ms versus GPUI's 475.6–586.8 ms,
and first render 25.6–45.1 ms versus 367.4–462.7 ms). In GPUI the extra cost
is split between loading the larger binary (163.1 MiB with debug
info), the Rust runtime, and `wgpu` renderer creation.

## CPU

| Mode | BamboUI | GPUI |
| --- | ---: | ---: |
| Idle, 5 s sample (run 1) | **0.2%** (0.01 s CPU) | **0.4%** (0.02 s CPU) |
| Idle, 5 s sample (run 2) | **0.2%** (0.01 s CPU) | **0.4%** (0.02 s CPU) |
| Total CPU since launch while idle (run 1 / 2) | 0.12 / 0.13 s | 0.51 / 0.54 s |
| 60 Hz animation, 5 s sample (run 1) | 26.8% (1.34 s CPU) | **20.6%** (1.03 s CPU) |
| 60 Hz animation, 5 s sample (run 2) | 23.4% (1.17 s CPU) | **19.8%** (0.99 s CPU) |
| Total CPU since launch while animating (run 1 / 2) | 2.26 / 2.03 s | 2.15 / 2.07 s |
| Process threads (idle / animation) | **8 / 8** | 14 / 14 |

### Continuous 12 s trace at 60 Hz

Values as % of one core, one sample per second:

- **BamboUI:** `25.00, 21.99, 25.99, 23.99, 23.99, 24.99, 23.99, 24.99, 23.99, 23.99, 25.99, 23.99`
  → range 22.0–26.0%, median 24.0%.
- **GPUI:** `20.00, 17.99, 20.99, 18.99, 19.99, 18.99, 19.99, 19.99, 19.99, 19.99, 17.99, 19.99`
  → range 18.0–21.0%, median 20.0%.

In this run GPUI consumed somewhat less sustained CPU than BamboUI:
trace median 20.0% vs 24.0% (~1.20× less), with 5 s samples
19.8–20.6% versus 23.4–26.8%. In the long trace BamboUI varied 22.0–26.0%
and GPUI 18.0–21.0%, with more spread between runs in BamboUI. BamboUI's higher
animation CPU is consistent with rebuilding the view tree
every tick; GPUI retains more state between frames. GPUI uses 14
threads versus BamboUI's 8.

At idle both stay at ~0%: in the 12-sample 1 s verification the median was 0.0% in both; GPUI had 4 positive samples out of 12 (max 2.0%) and BamboUI 2 (max 1.0%). Captures at the start and end of those 12 s were **byte-for-byte identical** in both apps (yes), confirming no periodic repaints in mode 0.

## Full RAM

All values are in **kB** and **MiB** (`kB / 1024`) for the animated app in
steady state (run 1). The ratio column is `GPUI / BamboUI`.

### `/proc/<pid>/status`

| Metric | BamboUI | GPUI | Ratio | What it measures |
| --- | ---: | ---: | ---: | --- |
| `VmPeak` | 735.9 MiB (753608 kB) | 1,428.8 MiB (1463088 kB) | 1.94× | Peak process virtual memory |
| `VmSize` | 723.2 MiB (740580 kB) | 1,419.3 MiB (1453324 kB) | 1.96× | Current virtual memory size |
| `VmLck` | 0 kB | 0 kB | — | Pages locked in RAM |
| `VmPin` | 0 kB | 0 kB | — | Pinned pages |
| `VmHWM` | 39.6 MiB (40548 kB) | 166.2 MiB (170196 kB) | 4.20× | Peak resident memory (high-water mark) |
| `VmRSS` | 39.6 MiB (40548 kB) | 166.2 MiB (170196 kB) | 4.20× | Current resident memory |
| `RssAnon` | 10.4 MiB (10632 kB) | 44.8 MiB (45896 kB) | 4.32× | Resident anonymous pages (heap/stack) |
| `RssFile` | 28.0 MiB (28656 kB) | 121.4 MiB (124296 kB) | 4.34× | Mapped file pages (code, libs, data) |
| `RssShmem` | 1.2 MiB (1260 kB) | 0.0 MiB (4 kB) | 0.00× | Shared memory pages (shmem) |
| `VmData` | 90.7 MiB (92916 kB) | 80.5 MiB (82416 kB) | 0.89× | Data + heap + virtual stack segment |
| `VmStk` | 0.1 MiB (132 kB) | 0.2 MiB (168 kB) | 1.27× | Mapped stack |
| `VmExe` | 12 kB | 16612 kB | ≈1384× | Binary executable text segment |
| `VmLib` | 42.0 MiB (42980 kB) | 303.0 MiB (310292 kB) | 7.22× | Mapped shared library code |
| `VmPTE` | 0.3 MiB (308 kB) | 1.0 MiB (988 kB) | 3.21× | Page table entries |
| `VmSwap` | 0 kB | 0 kB | — | Swapped memory |
| `HugetlbPages` | 0 kB | 0 kB | — | hugetlbfs huge pages |

### `/proc/<pid>/smaps_rollup`

| Metric | BamboUI | GPUI | Ratio | What it measures |
| --- | ---: | ---: | ---: | --- |
| `Rss` | 39.6 MiB (40548 kB) | 166.2 MiB (170196 kB) | 4.20× | Total resident |
| `Pss` | 26.8 MiB (27480 kB) | 100.6 MiB (103044 kB) | 3.75× | Proportional resident (shared real RAM) |
| `Pss_Dirty` | 10.6 MiB (10820 kB) | 44.8 MiB (45898 kB) | 4.24× | PSS of dirty pages |
| `Pss_Anon` | 10.4 MiB (10632 kB) | 44.8 MiB (45896 kB) | 4.32× | PSS of anonymous memory |
| `Pss_File` | 15.4 MiB (15800 kB) | 55.8 MiB (57146 kB) | 3.62× | PSS of file pages |
| `Pss_Shmem` | 1.0 MiB (1047 kB) | 0.0 MiB (2 kB) | 0.00× | PSS of shared memory |
| `Shared_Clean` | 15684 kB | 106796 kB | 6.81× | Clean shared pages |
| `Shared_Dirty` | 108 kB | 4 kB | 0.04× | Dirty shared pages |
| `Private_Clean` | 13980 kB | 17500 kB | 1.25× | Clean private pages |
| `Private_Dirty` | 10776 kB | 45896 kB | 4.26× | Dirty private pages |
| `Referenced` | 39.6 MiB (40548 kB) | 166.2 MiB (170196 kB) | 4.20× | Pages referenced by the MMU |
| `Anonymous` | 10.4 MiB (10632 kB) | 44.8 MiB (45896 kB) | 4.32× | Resident anonymous memory |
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

| Field | BamboUI | GPUI | Ratio | What it measures |
| --- | ---: | ---: | ---: | --- |
| `size` | 723.2 MiB (740580 kB) | 1,419.3 MiB (1453324 kB) | 1.96× | Total virtual size |
| `resident` | 39.6 MiB (40552 kB) | 166.2 MiB (170196 kB) | 4.20× | Resident |
| `shared` | 29.2 MiB (29916 kB) | 121.4 MiB (124300 kB) | 4.15× | Shared |
| `text` | 0.0 MiB (12 kB) | 16.2 MiB (16612 kB) | ≈1384× | Executable text |
| `lib` | 0 kB | 0 kB | — | Libraries |
| `data` | 90.9 MiB (93048 kB) | 80.6 MiB (82584 kB) | 0.89× | Data + stack |
| `dt` | 0 kB | 0 kB | — | Dirty pages |

**Variation between the two animated runs:** in run 2, BamboUI moved `VmRSS` -8 kB, `Pss` +2 kB, `RssAnon` +12 kB, and `Private_Dirty` +12 kB versus run 1; GPUI moved `VmRSS` +272 kB, `Pss` +69 kB, `RssAnon` +44 kB, and `Private_Dirty` +44 kB. Memory is stable between runs.

### Idle memory

Measurement with `BENCH_ANIM=0` after 3 s settle:

| Metric | BamboUI | GPUI |
| --- | ---: | ---: |
| `VmRSS` (run 1) | 36.2 MiB (37064 kB) | 166.8 MiB (170804 kB) |
| `Pss` (run 1) | 23.4 MiB (23999 kB) | 101.0 MiB (103450 kB) |
| `RssAnon` (run 1) | 7.0 MiB (7148 kB) | 44.9 MiB (45976 kB) |
| `Private_Dirty` (run 1) | 7.1 MiB (7296 kB) | 44.9 MiB (45976 kB) |
| Repeat `VmRSS` (run 2) | 36.2 MiB (37080 kB) | 166.6 MiB (170604 kB) |
| Repeat `Pss` (run 2) | 23.4 MiB (24000 kB) | 100.8 MiB (103233 kB) |
| Repeat `RssAnon` (run 2) | 7.0 MiB (7156 kB) | 44.9 MiB (45968 kB) |
| Repeat `Private_Dirty` (run 2) | 7.1 MiB (7304 kB) | 44.9 MiB (45968 kB) |
| Threads (idle) | 8 | 14 |

At idle GPUI uses 4.61× BamboUI's `VmRSS` (166.8 vs 36.2 MiB), 4.31× the `Pss` (101.0 vs 23.4 MiB), and 6.43× the anonymous memory (44.9 vs 7.0 MiB).

### Disk size and other data

| Data | BamboUI | GPUI |
| --- | ---: | ---: |
| App executable | 27.4 KB (0.0 MiB) | 166988 KB (163.1 MiB) |
| Main library | `libbamboo.so` 28278 KB (27.6 MiB) | Statically linked into the binary |
| App + main library | ~28306 KB (27.6 MiB) | 166988 KB (163.1 MiB) |
| Dynamic dependencies (`ldd`) | `libbamboo.so`, `libstdc++`, `libssl`, `libcrypto`, `libicuuc`, `libicudata`, `libc` | `libgcc_s`, `libm`, `libc` (Vulkan loaded from `wgpu`) |
| Vulkan ICDs mapped at runtime | `libvulkan_intel.so`, `libvulkan_intel_hasvk.so` (~6 MiB RSS) | Full Vulkan loader via `wgpu` (all ICDs, including libLLVM/lavapipe and NVIDIA: ~90 MiB RSS) |
| Threads (`Threads`) | 8 idle, 8 animating | 14 (incluye runtime/workers de renderer y fuentes) |

GPUI's 163.1 MiB binary includes debug info from the release profile; that
increases mapped file pages and can affect `RssFile`/`Private_Clean`.
A build without debug info would be smaller, but the default behavior was
measured.

## Reading the results

- **Initialization:** BamboUI opened the window ~2.39× earlier and reached first
  render ~10.46× earlier, with ~3.83× less startup CPU (0.12 s vs 0.46 s).
  In GPUI the extra cost is split between loading the larger binary
  (163.1 MiB with debug info), the Rust runtime, and `wgpu` renderer creation.
- **Idle:** both apps are event-driven when animation is
  off; both stayed at ~0% CPU in the verification trace
  (GPUI with isolated 1–2% ticks, median 0.0%; BamboUI with two 1% ticks).
  The 0.4% difference in GPUI's 5 s samples equals 0.02 s in a 5 s window.
  Captures 12 s apart were byte-for-byte identical in both cases.
- **60 Hz animation:** in this run GPUI consumed ~20% less CPU in the
  trace (median 20.0% vs 24.0%) and less in the 5 s samples
  (19.8–20.6% vs 23.4–26.8%). BamboUI's higher
  animation CPU is consistent with rebuilding the view tree every tick;
  GPUI retains more state between frames. GPUI uses 14 threads versus BamboUI's 8.
- **RAM:** BamboUI uses **~4.2× less RSS** (39.6 vs 166.2 MiB),
  **~3.8× less PSS** (26.8 vs 100.6 MiB), **~4.3× less anonymous memory**
  (10.4 vs 44.8 MiB), and **~4.3× less `Private_Dirty`** (10.5 vs 44.8 MiB).
  The sharpest difference is in anonymous/private dirty memory, the part
  truly attributable to each app's runtime. Mapped file memory
  is also much larger in GPUI (121.4 vs 28.0 MiB), influenced by
  a 163.1 MiB binary versus 27.4 KB + 27.6 MiB `libbamboo.so`.
- **Virtual memory:** GPUI reserved ~1.96× more `VmSize` (1,419.3 vs
  723.2 MiB) and ~1.94× more `VmPeak` (1,428.8 vs 735.9 MiB). BamboUI has
  less virtual `VmData` (90.7 vs 80.5 MiB) and much less `VmLib` (42.0 vs
  303.0 MiB); its total virtual size dropped by not mapping all ICDs.
- **Common points:** both ended with no swap, no hugepages, no locked pages,
  and 0 kB in KSM/LazyFree. The difference is in anonymous and private
  pages, not compression or swapping mechanisms.
- **Disk size:** BamboUI takes ~27.6 MiB versus GPUI's ~163.1 MiB
  (~5.9× less), although GPUI's binary includes debug info from the release profile;
  even so BamboUI also wins on RSS/PSS at runtime.
- **Threads:** BamboUI uses 8 threads; GPUI uses 14 (includes its runtime and
  renderer/font workers). CPU percentage includes all of them.

## Limitations and honesty about the measurement

- **Warm cache:** data is warm start; first cold run of each binary can be slower
  (initial shader compilation, loading libs from disk). In BamboUI the
  first manual open reached ~1.2 s of startup log; in GPUI the first
  manual open showed `FIRST_RENDER_US` of ~2.5 s. Tables use the
  5 startup runs and later warm-cache samples.
- **Background load and shared PSS:** the desktop ran Xorg, Mutter, and
  background apps; `loadavg` was 1.26/1.48/1.26 → 1.76/1.58/1.32. No isolated environment or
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
- **Typography:** BamboUI renders with embedded Inter and GPUI with the system
  font; the scene is identical in content, layout, and colors, but
  it is not a pixel-by-pixel comparison of the same text rasterizer.
- **GPUI release with debuginfo:** the 163.1 MiB binary includes debug info
  from the release profile; that increases mapped file pages and can
  affect `RssFile`/`Private_Clean`. Even so, anonymous memory (heap and
  runtime) remains ~4.3× larger in GPUI.
- **Peaks and variations:** memory and CPU are steady-state snapshots; the
  `VmHWM` peak is included in the table, but the workload did not include
  heavy effects (blur, glass, shadows) or external content.
- **Animation verification:** animated window captures were repeated
  (three per app, ~1.04–1.05 s apart) and both were checked to advance; the frame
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
- **Different renderers:** BamboUI and GPUI have different painting models,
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

# GPUI
git clone https://github.com/zed-industries/gpui.git
cd gpui
cargo build --release -p gpui --example random_bench
BENCH_ANIM=1 ./target/release/examples/random_bench
BENCH_ANIM=0 ./target/release/examples/random_bench
```

In this run GPUI was verified on commit `edf25d5`. If the distribution
does not provide the development symlink for `libxkbcommon-x11`, the `xkbcommon`
crate needs to link `libxkbcommon-x11.so` (for example, a local symlink
to `libxkbcommon-x11.so.0` and `RUSTFLAGS="-L native=<path>"`). All figures (this run and the previous
run with the full loader) were measured locally with a benchmark harness not
committed to this repository.

## See also

- [BamboUI benchmark guide](../../../guides/benchmarks.md) — startup phases,
  `BAMBOO_BENCH`, and how to interpret warm start.
- [BamboUI vs GPUI](gpui.md) — measured comparison with identical apps:
  startup, CPU, and full RAM.
- [BamboUI vs egui](../egui/egui.md) — measured comparison with identical apps:
  startup, CPU, and full RAM (wgpu/Vulkan hardware).
- [BamboUI vs iced](../iced/iced.md) — measured comparison with identical apps:
  startup, CPU, and full RAM (OpenGL backend documented).
- [BamboUI vs Rune](../rune/rune.md) — measured comparison with identical apps:
  startup, CPU, and full RAM (Vulkan hardware, documented ICD selection).
- [Architecture: Renderer](../../../architecture/renderer.md) — BamboUI GPU pipeline.
- GPUI repository: <https://github.com/zed-industries/gpui>.
- Examples used: `examples/random_bench/` (BamboUI) and `crates/gpui/examples/random_bench.rs` (GPUI).
