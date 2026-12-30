---
title: "BamboUI vs iced — deep tree"
group: benchmarks
order: 31
summary: "Measured comparison with two identical deep-tree apps (12-level recursive tree and 383 elements, dynamic layout per tick at 60 Hz): initialization, idle/animation CPU, real FPS, RSS/PSS, and full RAM breakdown on Linux X11."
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

> 🌐 [Leer en español](../../../../es/benchmarks/vs/iced/iced_03.md)

# BamboUI vs iced — deep tree

Real comparison between **BamboUI** (C++20, Dawn/WebGPU on Vulkan) and **iced**
running **the same deep-tree app** on the same machine and X11 session.
This page is the v3 continuation of [BamboUI vs iced](iced.md): instead
of the flat 25-card dashboard, it measures a recursive flex tree of
**depth 12** with **255 internal containers** and **32 animated leaves**
(**383 tree elements**), with gaps, flex weights, texts, and progress bars
that change on every tick at 60 Hz and force real rebuild/layout.

> Run date: December 19, 2026. Figures are relative to
> this specific environment; they must not be extrapolated as universal values.
> Measurements were taken locally in this session with a benchmark harness.

## Executive summary

| Aspect | Winner | Observed magnitude |
| --- | --- | --- |
| Time to visible window | **BamboUI** | 309.8 ms vs 644.0 ms (iced uses 2.08× BamboUI's time) |
| Time to first render | **BamboUI** | 44.2 ms vs 155.9 ms (iced/BamboUI = 3.53×) |
| Initialization CPU to visible | **BamboUI** | 0.13 s vs 0.44 s (iced/BamboUI = 3.38×) |
| Idle CPU (verification) | Tie | 0.0% vs 0.0% (medians of 12 samples; both near zero) |
| CPU animating at 60 Hz (trace) | **iced** | 27.5% vs 12.0% (12 s trace; ratio 0.44×) |
| FPS animating (verification) | Tie | 59.7 fps vs 60.0 fps (median of steady-state samples) |
| Resident memory (RSS, animated) | **BamboUI** | 53.6 MiB vs 127.3 MiB (iced uses 2.38× BamboUI's RSS) |
| Shared real memory (PSS, animated) | **BamboUI** | 44.8 MiB vs 72.4 MiB (iced uses 1.62× BamboUI's PSS) |
| Anonymous / private dirty RAM | **BamboUI** | 25.1 vs 32.5 MiB anonymous (1.29×); 25.3 vs 32.5 MiB private dirty (1.28×) |
| Total virtual memory (`VmSize`) | **BamboUI** | 737.8 vs 1,069.9 MiB (iced uses 1.45×) |
| Disk size (app + library) | **iced** | ~27.7 MiB vs ~23.4 MiB (iced/BamboUI = 0.85×) |
| Process threads | **BamboUI** | 8/8 vs 12/11 (idle/animation) |

In this deep-tree scene (383 elements and per-tick dynamic layout), **BamboUI** and **iced** are compared with the same formulas and session conditions. The table above summarizes the real winners; each metric's detail is in the following sections, and backend, typography, and implementation differences are detailed in [Limitations and honesty about the measurement](#limitations-and-honesty-about-the-measurement).

## Test environment

| Component | Detail |
| --- | --- |
| CPU | Intel Core i3-3240 @ 3.40 GHz (4 threads) |
| GPU | Intel HD Graphics 2500 (IVB GT1, Ivy Bridge, integrated) |
| Graphics driver | Mesa 25.2.8-0ubuntu0.24.04.5; Vulkan `hasvk` with warning `MESA-INTEL: warning: Ivy Bridge Vulkan support is incomplete`; OpenGL 4.2 Core Profile in iced |
| System RAM | 15 GiB |
| Kernel | Linux 6.8.0-134-generic x86_64 |
| Session | X11 (`DISPLAY=:1`), desktop with Mutter, 1920×1080, 96 DPI |
| C++ compiler | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 (`-O3`, CMake `Release`) |
| Rust compiler | rustc 1.97.0 (2d8144b78 2026-07-07) / cargo 1.97.0 (c980f4866 2026-06-30) |
| BamboUI build | CMake `Release`, target `bamboo_deep_tree_bench_example` (branch `bench/deep-tree`, commit `27b6659`) |
| iced build | `cargo build --release -p iced_deep_tree_bench` (commit `1778a67`) |
| Graphics backend | OpenGL 4.2 hardware (Mesa 25.2.8, Intel HD Graphics 2500) via `iced_wgpu` 0.15.0-dev with `Backend::Hardware(Api::OpenGL)`; MSAAx4 active; BamboUI uses Dawn/WebGPU on Vulkan |
| CPU affinity | No `taskset` |
| Background load | `loadavg` 1.97, 4.82, 6.50 at start and 1.59, 3.85, 5.97 at end (1/5/15 min: 1.97/4.82/6.50 → 1.59/3.85/5.97) |

The machine is an active desktop (Xorg, Mutter, and background applications).
Both apps were measured sequentially in the same session; the data
serve to compare **BamboUI against iced** under these conditions, not as
absolute values of an isolated machine.

## Compared apps

Both apps render the **same deterministic deep-tree scene**:

- **1080×760** window and title `"BamboUI Deep Tree Benchmark"` /
  `"iced Deep Tree Benchmark"`.
- Seed `0x5EED1234` with the same xorshift32 in C++ and Rust. For each leaf
  `i` (0..31), `value = rand()%1000`, `progress = rand()%101`, and
  `accent = rand()%8` are generated.
- **Recursive tree of 12 edges (13 levels):** the first 5 levels
  branch binary (31 containers) and the lower 7 levels are a unary
  chain per branch (224 containers), giving **255 internal flex
  containers** and **32 leaves** in an 8×4 grid. Each container alternates row
  (even depth) and column (odd), with `padding = 1 px`, `gap =
  2 + ((frame + depth) % 3) px` (2–4 px), and two children with `grow =
  5 + ((frame + depth + j) % 2)` (5 or 6; 1 on unary). Every sixth
  level (depth 0 and 6) paints a 1 px `#1E2C3B` border and 4 px radius
  **without fill**; the rest are transparent containers with padding/gap.
- **Leaves (32 cards):** flex column with `#111A24` background, 1 px border of
  accent color, 4 px radius, 1 px padding, 1 px gap; text
  `format!("L{:03} {:03}", idx, value)` at 8.5 px bold `#E8F1FA`;
  progress bar 3 px high with `#1C2836` track and
  rectangular accent-colored fill with width `progress%`.
- **Per-tick animation (60 Hz, `BENCH_ANIM=1`):** each tick activates 4 leaves
  (`i % 8 == frame % 8`) and advances their `value = (value + 1 + i%7) % 1000`;
  all 32 leaves recompute `progress = (base_progress + frame *
  (1 + i%5)) % 101` (bar width), and each binary container changes gap and
  `grow` weights 5↔6, so the whole tree layout is
  recomputed on every frame. In BamboUI the full tree is rebuilt and laid out with
  `request_repaint()` (the normal path, **without** `request_paint` or
  paint-only); in the others the tree/state is also updated idiomatically per tick.
- **Header (7 nodes):** title `"Deep Tree Benchmark"` (20 px bold),
  subtitle `"seed 0x5EED1234 · depth 12 · 383 nodes · 32 leaves"` (10 px), and
  pill `"FRAME nnnn"` (11 px semibold, `#121B26` with `#243446` border and
  8 px radius).
- `BENCH_ANIM=0` disables the timer/subscription (event-driven idle);
  `BENCH_ANIM=1` is the animated mode. One-time print of
  `FIRST_RENDER_US <microseconds>` when entering the first build/render.
  `BENCH_FPS=1` (optional) prints `BENCH_FPS <fps>` once per second.

| App | Code | Build | Binary / library | Nodes / depth / FPS |
| --- | --- | --- | --- | --- |
| BamboUI | `examples/deep_tree_bench/{main.cpp,view.cpp,view.hpp}` | C++20, CMake `Release`, target `bamboo_deep_tree_bench_example` | 28.0 KB + `libbamboo.so` 28,288.2 KB (27.6 MiB) | 383 tree elements (391 BamboUI nodes) · 13 levels · **59.7 fps** (median) |
| iced | `iced/examples/deep_tree_bench/{Cargo.toml,src/main.rs}` (new example, core untouched) | Rust release, `cargo build --release -p iced_deep_tree_bench` | 23,936.3 KB (23.4 MiB), statically linked | 383 tree elements · 13 levels · **60.0 fps** (median) |

- **iced implementation:** unlike the previous flat example, this app uses a real widget tree built recursively with `Container`/`Row`/`Column`/`Text`/`ProgressBar`, `container::Style` styles (border/radius/background), and `Length::FillPortion` weights. It does not use a `canvas`. Every tick rebuilds the full 383-element `Element` and iced applies its diff/retained layout to the tree.

- **Backend chosen in iced:** `iced_wgpu` builds the `wgpu` 30 instance with `InstanceFlags::empty()` in `wgpu/src/window/compositor.rs` and does not expose a public setting for `ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER`. On this GPU, Mesa `hasvk` declares `conformanceVersion 0.0.0.0` and `wgpu` hides the hardware Vulkan adapter; forcing Vulkan would only leave `llvmpipe` (CPU software rasterizer). To avoid comparing Vulkan hardware against software, the app selects `Backend::Hardware(Api::OpenGL)`, which uses the Intel HD Graphics 2500 hardware over OpenGL 4.2. iced_wgpu logs show `Selected: AdapterInfo { name: "Mesa Intel(R) HD Graphics 2500 (IVB GT1)", driver_info: "4.2 (Core Profile) Mesa 25.2.8", backend: Gl }`.

- **Fonts:** BamboUI uses embedded Inter with real weights. iced uses the system sans-serif font via cosmic-text/fontconfig (`Font::DEFAULT`), with real `Bold`/`Semibold`/`Medium` weights. The scene matches in content, data, colors, and geometry, but it is not a pixel-by-pixel comparison of the text rasterizer.

## Methodology

1. **Startup (`BENCH_ANIM=0`):** 5 launches per app with warm
   shader/disk cache. Measured:
   - **Spawn → visible window:** wall-clock time from before `exec` until
     an `IsViewable` window with the expected title appears over X11
     (includes dynamic loader, window creation, X11/WM, and first frame).
   - **First render (`FIRST_RENDER_US`):** mark each app prints when
     first entering its render/view-building function
     (in BamboUI in `build`). It is not GPU `present`.
   - **CPU to visible:** process ticks (`utime + stime`) consumed
     until the window appears.
2. **Idle (`BENCH_ANIM=0`):** after 3 s settle, a 5 s sample without
   animation, two runs per app. The app schedules no periodic repaints.
   A 12-sample trace of 1 s and start/end window captures were also taken
   to check that content did not change.
3. **Animation (`BENCH_ANIM=1`):** 60 ticks per second; 3 s settle,
   two 5 s CPU samples per app, and a continuous 12-sample trace of
   1 s. Three animated captures per app ~1.05 s apart were verified
   to confirm both advance.
4. **Real FPS:** additional 6 s run with `BENCH_ANIM=1 BENCH_FPS=1`
   after settle; each app counts its own frames/render calls and
   emits `BENCH_FPS` every ~1 s. The first sample (warm-up) is discarded
   and median and range of the remaining samples are reported.
5. **Memory:** reads `/proc/<pid>/status`, `/proc/<pid>/smaps_rollup`,
   and `/proc/<pid>/statm` with the app animated in steady state (3 s
   settle + 5 s sample). `MiB = kB / 1024`. The full table uses run 1;
   variation from run 2 is documented. Idle memory (`BENCH_ANIM=0`) was also
   measured. PSS splits shared memory between processes and depends on how many
   processes share pages at that moment.
6. **CPU:** percent of **one core** computed from `/proc/<pid>/stat` ticks
   over the exact sample interval. Includes all process threads (render, driver,
   worker, runtime, timer, etc.).
7. **Dedicated VRAM:** there is no per-process measurement on this integrated
   GPU; driver memory that appears in mapped buffers is included in
   RSS/PSS/RssFile, but dedicated VRAM cannot be isolated.

## Initialization

### Summary

| Metric | BamboUI | iced | Ratio (iced/BamboUI) |
| --- | ---: | ---: | ---: |
| Spawn → X window visible (median) | 309.8 ms | 644.0 ms | 2.08× |
| Range of 5 launches | 284.2–395.7 ms | 618.8–682.2 ms | — |
| First reported render (median) | 44.2 ms | 155.9 ms | 3.53× |
| First render range | 32.1–51.5 ms | 152.2–161.5 ms | — |
| CPU to visible window (median) | 0.13 s | 0.44 s | 3.38× |
| CPU to visible range | 0.12–0.14 s | 0.44–0.46 s | — |

### Individual samples

| Run | BamboUI visible | BamboUI first render | BamboUI CPU | iced visible | iced first render | iced CPU |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 395.7 ms | 32.1 ms | 0.12 s | 644.0 ms | 161.5 ms | 0.44 s |
| 2 | 319.8 ms | 48.4 ms | 0.12 s | 618.8 ms | 155.9 ms | 0.44 s |
| 3 | 300.3 ms | 44.2 ms | 0.13 s | 636.9 ms | 152.2 ms | 0.46 s |
| 4 | 309.8 ms | 43.2 ms | 0.13 s | 682.2 ms | 156.6 ms | 0.46 s |
| 5 | 284.2 ms | 51.5 ms | 0.14 s | 662.1 ms | 152.7 ms | 0.44 s |

In this scene and machine, BamboUI showed the visible window at a median of 309.8 ms versus iced's 644.0 ms (iced/BamboUI ratio = 2.08×); first render marked 44.2 ms versus 155.9 ms (ratio 3.53×), and CPU to visible was 0.13 s versus 0.44 s (ratio 3.38×). Ranges of 5 launches are in the table; startup is warm start.

## CPU

| Mode | BamboUI | iced |
| --- | ---: | ---: |
| Idle, 5 s sample (run 1) | 0.0% (0.00 s CPU) | 0.0% (0.00 s CPU) |
| Idle, 5 s sample (run 2) | 0.2% (0.01 s CPU) | 0.0% (0.00 s CPU) |
| Total CPU since launch while idle (run 1 / 2) | 0.15 s / 0.17 s | 0.52 s / 0.44 s |
| 60 Hz animation, 5 s sample (run 1) | 28.6% (1.43 s CPU) | 13.6% (0.68 s CPU) |
| 60 Hz animation, 5 s sample (run 2) | 27.6% (1.38 s CPU) | 13.0% (0.65 s CPU) |
| Total CPU since launch while animating (run 1 / 2) | 2.50 s / 2.43 s | 1.55 s / 1.55 s |
| Process threads (idle / animation) | 8 / 8 | 12 / 11 |

### Continuous 12 s trace at 60 Hz

Values as % of one core, one sample per second:

- **BamboUI:** `29.0, 29.0, 26.0, 26.0, 29.0, 26.0, 27.0, 32.0, 28.0, 27.0, 30.0, 27.0` → range 26.0–32.0%, median 27.5%.
- **iced:** `11.0, 13.0, 11.0, 12.0, 11.0, 12.0, 12.0, 12.0, 12.0, 11.0, 12.0, 12.0` → range 11.0–13.0%, median 12.0%.

In the 12 s trace, iced's median CPU was 12.0% versus BamboUI's 27.5% (iced/BamboUI ratio = 0.44×). The 5 s samples gave 27.6–28.6% in BamboUI and 13.0–13.6% in iced. While idle, the 12-sample 1 s verification gave a median of 0.0% in BamboUI and 0.0% in iced; captures at the start and end of those 12 s were byte-for-byte identical in both apps (BamboUI: `True`, iced: `True`).

### Verified FPS (60 Hz animation)

The FPS verification with `BENCH_ANIM=1 BENCH_FPS=1` (6 s, discarding the first warm-up sample) gave in BamboUI a median of 59.7 fps (range 59.6–59.8; steady-state samples: `59.7, 59.7, 59.8, 59.6, 59.8`) and in iced a median of 60.0 fps (range 60.0–60.1; steady-state samples: `60.0, 60.0, 60.1, 60.0, 60.0`). The scene goal was ~60 fps with 383 elements; real values are in this table.

## Full RAM

All values are in **kB** and **MiB** (`kB / 1024`) for the animated app in
steady state (run 1). The ratio column is `iced / BamboUI`.

### `/proc/<pid>/status`

| Metric | BamboUI | iced | Ratio | What it measures |
| --- | ---: | ---: | ---: | --- |
| `VmPeak` | 737.8 MiB (755548 kB) | 1,100.0 MiB (1126428 kB) | 1.49× | Peak process virtual memory |
| `VmSize` | 737.8 MiB (755548 kB) | 1,069.9 MiB (1095564 kB) | 1.45× | Current virtual memory size |
| `VmLck` | 0 kB | 0 kB | — | Pages locked in RAM |
| `VmPin` | 0 kB | 0 kB | — | Pinned pages |
| `VmHWM` | 53.6 MiB (54868 kB) | 127.3 MiB (130332 kB) | 2.38× | Peak resident memory (high-water mark) |
| `VmRSS` | 53.6 MiB (54868 kB) | 127.3 MiB (130332 kB) | 2.38× | Current resident memory |
| `RssAnon` | 25.1 MiB (25716 kB) | 32.5 MiB (33284 kB) | 1.29× | Resident anonymous pages (heap/stack) |
| `RssFile` | 27.2 MiB (27892 kB) | 94.8 MiB (97040 kB) | 3.48× | Mapped file pages (code, libs, data) |
| `RssShmem` | 1.2 MiB (1260 kB) | 8 kB | 0.01× | Shared memory pages (shmem) |
| `VmData` | 105.0 MiB (107548 kB) | 60.3 MiB (61780 kB) | 0.57× | Data + heap + virtual stack segment |
| `VmStk` | 132 kB | 132 kB | 1.00× | Mapped stack |
| `VmExe` | 12 kB | 11.8 MiB (12084 kB) | 1,007.00× | Binary executable text segment |
| `VmLib` | 42.0 MiB (42988 kB) | 226.3 MiB (231696 kB) | 5.39× | Mapped shared library code |
| `VmPTE` | 336 kB | 728 kB | 2.17× | Page table entries |
| `VmSwap` | 0 kB | 0 kB | — | Swapped memory |
| `HugetlbPages` | 0 kB | 0 kB | — | hugetlbfs huge pages |

### `/proc/<pid>/smaps_rollup`

| Metric | BamboUI | iced | Ratio | What it measures |
| --- | ---: | ---: | ---: | --- |
| `Rss` | 53.6 MiB (54868 kB) | 127.3 MiB (130332 kB) | 2.38× | Total resident |
| `Pss` | 44.8 MiB (45889 kB) | 72.4 MiB (74185 kB) | 1.62× | Proportional resident (shared real RAM) |
| `Pss_Dirty` | 25.4 MiB (25984 kB) | 32.5 MiB (33288 kB) | 1.28× | PSS of dirty pages |
| `Pss_Anon` | 25.1 MiB (25716 kB) | 32.5 MiB (33284 kB) | 1.29× | PSS of anonymous memory |
| `Pss_File` | 18.7 MiB (19125 kB) | 39.9 MiB (40897 kB) | 2.14× | PSS of file pages |
| `Pss_Shmem` | 1.0 MiB (1047 kB) | 4 kB | 0.00× | PSS of shared memory |
| `Shared_Clean` | 9.4 MiB (9576 kB) | 75.3 MiB (77104 kB) | 8.05× | Clean shared pages |
| `Shared_Dirty` | 108 kB | 8 kB | 0.07× | Dirty shared pages |
| `Private_Clean` | 18.8 MiB (19244 kB) | 19.5 MiB (19936 kB) | 1.04× | Clean private pages |
| `Private_Dirty` | 25.3 MiB (25940 kB) | 32.5 MiB (33284 kB) | 1.28× | Dirty private pages |
| `Referenced` | 53.6 MiB (54868 kB) | 127.3 MiB (130332 kB) | 2.38× | Pages referenced by the MMU |
| `Anonymous` | 25.1 MiB (25716 kB) | 32.5 MiB (33284 kB) | 1.29× | Resident anonymous memory |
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
| `size` | 737.8 MiB (755548 kB) | 1,069.9 MiB (1095564 kB) | 1.45× | Total virtual size |
| `resident` | 53.6 MiB (54868 kB) | 127.3 MiB (130332 kB) | 2.38× | Resident |
| `shared` | 28.5 MiB (29152 kB) | 94.8 MiB (97048 kB) | 3.33× | Shared |
| `text` | 12 kB | 11.8 MiB (12084 kB) | 1,007.00× | Executable text |
| `lib` | 0 kB | 0 kB | — | Libraries |
| `data` | 105.2 MiB (107680 kB) | 60.5 MiB (61912 kB) | 0.57× | Data + stack |
| `dt` | 0 kB | 0 kB | — | Dirty pages |

**Variation between the two animated runs:** in run 2, BamboUI moved `VmRSS` +64 kB, `Pss` +146 kB, `RssAnon` +136 kB, `Private_Dirty` +184 kB; iced moved `VmRSS` +272 kB, `Pss` +249 kB, `RssAnon` -40 kB, `Private_Dirty` -40 kB.

### Idle memory

Measurement with `BENCH_ANIM=0` after 3 s settle:

| Metric | BamboUI | iced |
| --- | ---: | ---: |
| `VmRSS` (run 1) | 35.8 MiB (36676 kB) | 127.7 MiB (130804 kB) |
| `Pss` (run 1) | 27.0 MiB (27672 kB) | 72.7 MiB (74445 kB) |
| `RssAnon` (run 1) | 7.3 MiB (7484 kB) | 32.5 MiB (33244 kB) |
| `Private_Dirty` (run 1) | 7.5 MiB (7656 kB) | 32.5 MiB (33244 kB) |
| Repeat `VmRSS` (run 2) | 35.8 MiB (36680 kB) | 127.3 MiB (130344 kB) |
| Repeat `Pss` (run 2) | 27.1 MiB (27705 kB) | 72.4 MiB (74150 kB) |
| Repeat `RssAnon` (run 2) | 7.4 MiB (7528 kB) | 32.5 MiB (33252 kB) |
| Repeat `Private_Dirty` (run 2) | 7.5 MiB (7700 kB) | 32.5 MiB (33252 kB) |
| Threads (idle) | 8 | 12 |

The idle capture verification (12 s) confirmed there are no periodic
repaints: identical initial/final hashes in BamboUI (True)
and iced (True); median verification CPU
0.0% and 0.0%.

### Disk size and other data

| Data | BamboUI | iced |
| --- | ---: | ---: |
| App executable | 28.0 KB (0.0 MiB) | 23936.3 KB (23.4 MiB) |
| Main library | `libbamboo.so` 28288.2 KB (27.6 MiB) | Statically linked into the binary |
| App + main library | ~28316.2 KB (27.7 MiB) | 23936.3 KB (23.4 MiB) |
| Dynamic dependencies (`ldd`) | `libbamboo.so`, `libstdc++`, `libssl`, `libcrypto`, `libicuuc`, `libicudata`, `libc` | `libgcc_s`, `libm`, `libc` (plus system GL/X11 libs at runtime) |
| Threads (`Threads`) | 8 idle, 8 animating | 12 idle, 11 animating |

## Reading the results

- **Initialization:** BamboUI marked the visible window at 309.8 ms (range 284.2–395.7 ms) and first render at 44.2 ms; iced marked 644.0 ms and 155.9 ms respectively.
- **Idle:** both apps are event-driven with `BENCH_ANIM=0`; CPU medians in the 12 s verification: 0.0% (BamboUI) and 0.0% (iced). Identical initial/final captures: BamboUI=True, iced=True.
- **60 Hz animation and FPS:** the CPU trace gives 27.5% vs 12.0% (BamboUI vs iced; ratio 0.44×); FPS verification gives 59.7 fps vs 60.0 fps. BamboUI rebuilds and does full layout on every tick (no paint-only); iced rebuilds its tree as described above.
- **RAM:** BamboUI uses 53.6 MiB animated RSS versus iced's 127.3 MiB (2.38×), and 44.8 MiB PSS versus 72.4 MiB (1.62×). Anonymous memory: 25.1 vs 32.5 MiB (1.29×); `Private_Dirty`: 25.3 vs 32.5 MiB (1.28×).
- **Virtual memory and disk:** `VmSize` 737.8 vs 1069.9 MiB (1.45×); app + library ~27.7 MiB in BamboUI versus ~23.4 MiB in iced (ratio 0.85×).
- **Threads:** 8 idle / 8 animating in BamboUI; 12 / 11 in iced.

## Limitations and honesty about the measurement

- **Scene and nodes:** both render the same semantic scene of 383 tree elements (255 internal containers + 32 leaves with text and bar, plus 7 header nodes; BamboUI counts 391 nodes with its internal root). Depth is 12 edges (13 levels), with 5 binary branching levels and 7 unary chains. Internal containers use 1 px padding and 2–4 px dynamic gap; **only depths 0 and 6 (every sixth level) carry border/radius without fill** and leaves carry background+border+radius, to avoid stacked full-screen border layers saturating the integrated GPU (HD 2500) in Rune/iced/GPUI and dropping below 60 fps. The remaining containers are transparent but still participate in flex layout.
- **Layout and animation:** every tick increments `frame`; binary container gaps, children's `grow` weights 5↔6, and the progress bar width (`progress` 0–100%) of all 32 leaves change; additionally 4 active leaves rotate per tick (`i % 8 == frame % 8`) whose `Lnnn vvv` text advances with `value += 1 + i%7` (the others keep their value until their turn). BamboUI does it with normal `request_repaint()` (rebuild + full layout, without `request_paint` or paint-only updates); egui rebuilds its immediate tree with Uis/Frames/Labels/ProgressBar; iced diffs its widget tree; GPUI regenerates its `Div`s; Rune rebuilds its `El`s. Data formulas and colors are identical, but layout/paint engines and fonts differ.
- **Scene adjustment (from 64 to 32 leaves):** before fixing the final scene, a 64-leaf / 703-node variant was tried with all 64 leaves changing text every tick. BamboUI and egui sustained ~60 fps, but on this i3-3240/HD2500 the idiomatic Rune/iced/GPUI apps fell well below 60 fps in exploratory tests (Rune ~10 fps due to shaping 64 dynamic texts and rounded borders; iced/GPUI ~25 fps). Branching was reduced to 32 leaves / 383 nodes (same depth 12) and text changes limited to 4 active leaves per tick (all progress bars, gaps, and grow weights still change each tick). The scene reported in this document is the 383-node one; it must not be read as the 703-node tree running at 60 fps in all libraries.
- **Warm cache:** data is warm start (warm shaders/pipelines and font cache). First cold open can be slower. Tables use 5 startup runs and later steady-state samples.
- **Background load and shared PSS:** the desktop ran Xorg, Mutter, and background apps (Spotify, Discord, rustcord); `loadavg` was 1.97, 4.82, 6.50 at start and 1.59, 3.85, 5.97 at end (1/5/15 min: 1.97/4.82/6.50 → 1.59/3.85/5.97). Each benchmark script measured BamboUI and iced sequentially within the same session; scripts for the 4 libraries ran one at a time, never in parallel. No `taskset` or isolated environment was used. Do not mix absolute PSS between sessions; within each pair the comparison is valid.
- **Different backends and APIs:** OpenGL 4.2 hardware (Mesa 25.2.8, Intel HD Graphics 2500) via `iced_wgpu` 0.15.0-dev with `Backend::Hardware(Api::OpenGL)`; MSAAx4 active; BamboUI uses Dawn/WebGPU on Vulkan. This affects CPU/GPU/RAM and FPS; not everything can be attributed to the UI framework.
- **Backend chosen in iced:** `iced_wgpu` builds the `wgpu` 30 instance with `InstanceFlags::empty()` in `wgpu/src/window/compositor.rs` and does not expose a public setting for `ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER`. On this GPU, Mesa `hasvk` declares `conformanceVersion 0.0.0.0` and `wgpu` hides the hardware Vulkan adapter; forcing Vulkan would only leave `llvmpipe` (CPU software rasterizer). To avoid comparing Vulkan hardware against software, the app selects `Backend::Hardware(Api::OpenGL)`, which uses the Intel HD Graphics 2500 hardware over OpenGL 4.2. iced_wgpu logs show `Selected: AdapterInfo { name: "Mesa Intel(R) HD Graphics 2500 (IVB GT1)", driver_info: "4.2 (Core Profile) Mesa 25.2.8", backend: Gl }`.
- **Fonts:** BamboUI uses embedded Inter with real weights. iced uses the system sans-serif font via cosmic-text/fontconfig (`Font::DEFAULT`), with real `Bold`/`Semibold`/`Medium` weights. The scene matches in content, data, colors, and geometry, but it is not a pixel-by-pixel comparison of the text rasterizer.
- **Different backend in iced (OpenGL vs Vulkan):** BamboUI uses Dawn/WebGPU on Vulkan and iced uses `wgpu` on OpenGL; it is not the same API or the same driver, and iced keeps MSAAx4 active by default while BamboUI uses analytic SDF anti-aliasing. iced core was not modified.
- **iced widget tree cost:** this iced scene rebuilds and diffs 383 widgets per frame (versus the flat canvas of the previous benchmark). The measured cost includes that real widget-tree work; a design with persistent widgets/components or a canvas with its own layout would be another comparison.
- **Animation and FPS verification:** the verification script checked identical idle captures at start/end (12 s) and three animated captures ~1 s apart; it also ran a 6 s run with `BENCH_ANIM=1 BENCH_FPS=1`, discarded the first sample (warm-up), and reported the median of the rest. The visible frame counter in captures advances in both apps. CPU figures are stable in both 5 s samples and in the 12 s trace, with the `loadavg` variation noted.
- **Instantaneous memory and CPU:** figures are steady-state samples; two animated runs and two idle runs are included, with variation between runs reported above. There is no user interaction or external content.
- **VRAM:** dedicated GPU memory per process was not measured; on this integrated Intel machine there is no `nvidia-smi`-style metric. Driver cost living in mapped buffers is inside RSS/PSS (part may be outside in GL drivers).
- **Different renderers:** BamboUI and iced have different painting models, rasterizers, and runtimes; this comparison measures the cost of the same app in each engine, not a claim about which is universally better.

## Reproduce

```bash
# BamboUI (`bench/deep-tree`, commit 27b6659)
cd /home/julian/Documentos/Proyectos/BamboUI
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target bamboo_deep_tree_bench_example -j"$(nproc)"
BENCH_ANIM=1 ./build/bamboo_deep_tree_bench_example
BENCH_ANIM=0 ./build/bamboo_deep_tree_bench_example
BENCH_ANIM=1 BENCH_FPS=1 ./build/bamboo_deep_tree_bench_example

# iced (repo oficial; commit medido 1778a67)
cd /home/julian/Documentos/Proyectos/iced
cargo build --release -p iced_deep_tree_bench
BENCH_ANIM=1 ./target/release/iced_deep_tree_bench
BENCH_ANIM=0 ./target/release/iced_deep_tree_bench
```

The iced crate lives in `examples/deep_tree_bench/` inside the repo `https://github.com/iced-rs/iced.git` (does not touch its core). It uses default features plus `advanced` and `tokio`; the hardware GL backend (`Backend::Hardware(Api::OpenGL)`) is configured in `examples/deep_tree_bench/src/main.rs`. The 60 Hz timer uses `iced::time::every(16_667 µs)` as a subscription.

The automated measurement and verification runs used a local benchmark
harness (not committed to this repository). Scripts ran sequentially (never
in parallel).

## See also

- [BamboUI benchmark guide](../../../guides/benchmarks.md) — startup phases,
  `BAMBOO_BENCH`, and how to interpret warm start.
- [BamboUI vs iced](iced.md) — v1 comparison with the flat dashboard scene.
- [BamboUI vs iced (v2)](iced_02.md) — v2 comparison with paint-only and
  Vulkan ICD selection in BamboUI.
- [Architecture: Renderer](../../../architecture/renderer.md) — BamboUI GPU pipeline.
