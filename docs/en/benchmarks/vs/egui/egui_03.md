---
title: "BamboUI vs egui — deep tree"
group: benchmarks
order: 11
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

> 🌐 [Leer en español](../../../../es/benchmarks/vs/egui/egui_03.md)

# BamboUI vs egui — deep tree

Real comparison between **BamboUI** (C++20, Dawn/WebGPU on Vulkan) and **egui**
running **the same deep-tree app** on the same machine and X11 session.
This page is the v3 continuation of [BamboUI vs egui](egui.md): instead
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
| Time to visible window | **BamboUI** | 292.2 ms vs 436.1 ms (egui uses 1.49× BamboUI's time) |
| Time to first render | **BamboUI** | 41.7 ms vs 156.8 ms (egui/BamboUI = 3.76×) |
| Initialization CPU to visible | **BamboUI** | 0.13 s vs 0.33 s (egui/BamboUI = 2.54×) |
| Idle CPU (verification) | Tie | 0.0% vs 0.0% (medians of 12 samples; both near zero) |
| CPU animating at 60 Hz (trace) | Tie | 28.5% vs 28.0% (12 s trace; ratio 0.98×) |
| FPS animating (verification) | Tie | 59.7 fps vs 60.0 fps (median of steady-state samples) |
| Resident memory (RSS, animated) | **BamboUI** | 53.6 MiB vs 139.8 MiB (egui uses 2.61× BamboUI's RSS) |
| Shared real memory (PSS, animated) | **BamboUI** | 44.8 MiB vs 80.4 MiB (egui uses 1.79× BamboUI's PSS) |
| Anonymous / private dirty RAM | **BamboUI** | 25.1 vs 29.7 MiB anonymous (1.18×); 25.3 vs 29.9 MiB private dirty (1.18×) |
| Total virtual memory (`VmSize`) | **BamboUI** | 737.9 vs 1330.8 MiB (egui uses 1.80×) |
| Disk size (app + library) | **egui** | ~27.7 MiB vs ~21.0 MiB (egui/BamboUI = 0.76×) |
| Process threads | **BamboUI** | 8/8 vs 9/10 (idle/animation) |

In this deep-tree scene (383 elements and per-tick dynamic layout), **BamboUI** and **egui** are compared with the same formulas and session conditions. The table above summarizes the real winners; each metric's detail is in the following sections, and backend, typography, and implementation differences are detailed in [Limitations and honesty about the measurement](#limitations-and-honesty-about-the-measurement).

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
| Rust compiler | rustc 1.95.0 (59807616e 2026-04-14) / cargo 1.95.0 (f2d3ce0bd 2026-03-21) |
| BamboUI build | CMake `Release`, target `bamboo_deep_tree_bench_example` (branch `bench/deep-tree`, commit `27b6659`) |
| egui build | `cargo build --release -p egui_deep_tree_bench` (commit `74e4dac`) |
| Graphics backend | Vulkan via `wgpu` 30 in egui/eframe (with `Backends::VULKAN` and `ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER` for Ivy Bridge); Dawn/WebGPU on Vulkan in BamboUI |
| CPU affinity | No `taskset` |
| Background load | `loadavg` 3.16, 6.89, 7.38 at start and 2.43, 5.64, 6.88 at end (1/5/15 min: 3.16/6.89/7.38 → 2.43/5.64/6.88) |

The machine is an active desktop (Xorg, Mutter, and background applications).
Both apps were measured sequentially in the same session; the data
serve to compare **BamboUI against egui** under these conditions, not as
absolute values of an isolated machine.

## Compared apps

Both apps render the **same deterministic deep-tree scene**:

- **1080×760** window and title `"BamboUI Deep Tree Benchmark"` /
  `"egui Deep Tree Benchmark"`.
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
| BamboUI | `examples/deep_tree_bench/{main.cpp,view.cpp,view.hpp}` | C++20, CMake `Release`, target `bamboo_deep_tree_bench_example` | 28.0 KB + `libbamboo.so` 28288.2 KB (27.6 MiB) | 383 tree elements (391 BamboUI nodes) · 13 levels · **59.7 fps** (median) |
| egui | `egui/examples/deep_tree_bench/{Cargo.toml,src/main.rs}` (new example, core untouched) | Rust release, `cargo build --release -p egui_deep_tree_bench` | 21538.9 KB (21.0 MiB), statically linked | 383 tree elements · 13 levels · **60.0 fps** (median) |

- **egui implementation:** the app uses idiomatic egui widgets and layout: nested `egui::Frame`s (padding, border, radius), `Ui::allocate_ui_with_layout` to distribute children with the same flex weights, `Label` with `RichText`, and `ProgressBar` per leaf. There is no flat `Painter` scene; only the window background is painted with `rect_filled`. The full 383-element tree is rebuilt every frame in immediate mode.

- **Backend chosen in egui:** `eframe` with the default `wgpu` renderer. On this GPU, `wgpu` hides Ivy Bridge's Vulkan adapter because Mesa `hasvk` declares `conformanceVersion 0.0.0.0`; without extra configuration it would fall back to OpenGL or llvmpipe (software Vulkan). The app forces `Backends::VULKAN` and `InstanceFlags::ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER` in `examples/deep_tree_bench/src/main.rs` to use the same Vulkan hardware as BamboUI (Intel HD Graphics 2500, Mesa 25.2.8). Startup logs show `BENCH_BACKEND` with the Intel Vulkan adapter.

- **Typography:** BamboUI renders with embedded Inter and real weights; egui uses its default embedded proportional font (Ubuntu-Light) plus system fallback. In egui 0.38 `FontId` has no weight axis, so `strong`/`semibold` styles are approximated with egui's text style. The scene matches in content, data, colors, geometry, and formulas, but it is not a pixel-by-pixel rasterizer comparison.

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

| Metric | BamboUI | egui | Ratio (egui/BamboUI) |
| --- | ---: | ---: | ---: |
| Spawn → X window visible (median) | 292.2 ms | 436.1 ms | 1.49× |
| Range of 5 launches | 275.9–295.3 ms | 386.2–464.9 ms | — |
| First reported render (median) | 41.7 ms | 156.8 ms | 3.76× |
| First render range | 40.9–47.7 ms | 134.4–185.4 ms | — |
| CPU to visible window (median) | 0.13 s | 0.33 s | 2.54× |
| CPU to visible range | 0.13–0.14 s | 0.31–0.34 s | — |

### Individual samples

| Run | BamboUI visible | BamboUI first render | BamboUI CPU | egui visible | egui first render | egui CPU |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 282.5 ms | 41.3 ms | 0.13 s | 464.9 ms | 185.4 ms | 0.34 s |
| 2 | 292.9 ms | 47.7 ms | 0.13 s | 440.9 ms | 134.4 ms | 0.31 s |
| 3 | 292.2 ms | 44.1 ms | 0.13 s | 436.1 ms | 156.8 ms | 0.33 s |
| 4 | 295.3 ms | 41.7 ms | 0.14 s | 404.9 ms | 161.0 ms | 0.33 s |
| 5 | 275.9 ms | 40.9 ms | 0.13 s | 386.2 ms | 143.7 ms | 0.33 s |

In this scene and machine, BamboUI showed the visible window at a median of 292.2 ms versus egui's 436.1 ms (egui/BamboUI ratio = 1.49×); first render marked 41.7 ms versus 156.8 ms (ratio 3.76×), and CPU to visible was 0.13 s versus 0.33 s (ratio 2.54×). Ranges of 5 launches are in the table; startup is warm start.

## CPU

| Mode | BamboUI | egui |
| --- | ---: | ---: |
| Idle, 5 s sample (run 1) | 0.2% (0.01 s CPU) | 0.0% (0.00 s CPU) |
| Idle, 5 s sample (run 2) | 0.0% (0.00 s CPU) | 0.0% (0.00 s CPU) |
| Total CPU since launch while idle (run 1 / 2) | 0.14 s / 0.14 s | 0.32 s / 0.32 s |
| 60 Hz animation, 5 s sample (run 1) | 27.6% (1.38 s CPU) | 28.0% (1.40 s CPU) |
| 60 Hz animation, 5 s sample (run 2) | 28.0% (1.40 s CPU) | 28.4% (1.42 s CPU) |
| Total CPU since launch while animating (run 1 / 2) | 2.45 s / 2.44 s | 2.65 s / 2.58 s |
| Process threads (idle / animation) | 8 / 8 | 9 / 10 |

### Continuous 12 s trace at 60 Hz

Values as % of one core, one sample per second:

- **BamboUI:** `29.0, 27.0, 26.0, 30.0, 28.0, 27.0, 30.0, 29.0, 26.0, 30.0, 29.0, 27.0` → range 26.0–30.0%, median 28.5%.
- **egui:** `29.0, 26.0, 27.0, 30.0, 30.0, 27.0, 27.0, 30.0, 28.0, 27.0, 28.0, 32.0` → range 26.0–32.0%, median 28.0%.

In the 12 s trace, egui's median CPU was 28.0% versus BamboUI's 28.5% (egui/BamboUI ratio = 0.98×). The 5 s samples gave 27.6–28.0% in BamboUI and 28.0–28.4% in egui. While idle, the 12-sample 1 s verification gave a median of 0.0% in BamboUI and 0.0% in egui; captures at the start and end of those 12 s were byte-for-byte identical in both apps (BamboUI: `True`, egui: `True`).

### Verified FPS (60 Hz animation)

The FPS verification with `BENCH_ANIM=1 BENCH_FPS=1` (6 s, discarding the first warm-up sample) gave in BamboUI a median of 59.7 fps (range 59.5–59.8; steady-state samples: `59.8, 59.7, 59.7, 59.5, 59.8`) and in egui a median of 60.0 fps (range 59.9–60.0; steady-state samples: `60.0, 60.0, 60.0, 60.0, 59.9`). The scene goal was ~60 fps with 383 elements; real values are in this table.

## Full RAM

All values are in **kB** and **MiB** (`kB / 1024`) for the animated app in
steady state (run 1). The ratio column is `egui / BamboUI`.

### `/proc/<pid>/status`

| Metric | BamboUI | egui | Ratio | What it measures |
| --- | ---: | ---: | ---: | --- |
| `VmPeak` | 737.9 MiB (755580 kB) | 1330.8 MiB (1362720 kB) | 1.80× | Peak process virtual memory |
| `VmSize` | 737.9 MiB (755580 kB) | 1330.8 MiB (1362720 kB) | 1.80× | Current virtual memory size |
| `VmLck` | 0 kB | 0 kB | — | Pages locked in RAM |
| `VmPin` | 0 kB | 0 kB | — | Pinned pages |
| `VmHWM` | 53.6 MiB (54860 kB) | 139.8 MiB (143116 kB) | 2.61× | Peak resident memory (high-water mark) |
| `VmRSS` | 53.6 MiB (54860 kB) | 139.8 MiB (143116 kB) | 2.61× | Current resident memory |
| `RssAnon` | 25.1 MiB (25704 kB) | 29.7 MiB (30432 kB) | 1.18× | Resident anonymous pages (heap/stack) |
| `RssFile` | 27.2 MiB (27896 kB) | 107.3 MiB (109884 kB) | 3.94× | Mapped file pages (code, libs, data) |
| `RssShmem` | 1.2 MiB (1260 kB) | 2.7 MiB (2800 kB) | 2.22× | Shared memory pages (shmem) |
| `VmData` | 105.1 MiB (107584 kB) | 77.8 MiB (79628 kB) | 0.74× | Data + heap + virtual stack segment |
| `VmStk` | 132 kB | 132 kB | 1.00× | Mapped stack |
| `VmExe` | 12 kB | 12.0 MiB (12244 kB) | 1020.33× | Binary executable text segment |
| `VmLib` | 42.0 MiB (42988 kB) | 266.0 MiB (272336 kB) | 6.34× | Mapped shared library code |
| `VmPTE` | 344 kB | 908 kB | 2.64× | Page table entries |
| `VmSwap` | 0 kB | 0 kB | — | Swapped memory |
| `HugetlbPages` | 0 kB | 0 kB | — | hugetlbfs huge pages |

### `/proc/<pid>/smaps_rollup`

| Metric | BamboUI | egui | Ratio | What it measures |
| --- | ---: | ---: | ---: | --- |
| `Rss` | 53.6 MiB (54860 kB) | 139.8 MiB (143116 kB) | 2.61× | Total resident |
| `Pss` | 44.8 MiB (45880 kB) | 80.4 MiB (82292 kB) | 1.79× | Proportional resident (shared real RAM) |
| `Pss_Dirty` | 25.4 MiB (25972 kB) | 29.9 MiB (30651 kB) | 1.18× | PSS of dirty pages |
| `Pss_Anon` | 25.1 MiB (25704 kB) | 29.7 MiB (30432 kB) | 1.18× | PSS of anonymous memory |
| `Pss_File` | 18.7 MiB (19128 kB) | 48.9 MiB (50042 kB) | 2.62× | PSS of file pages |
| `Pss_Shmem` | 1.0 MiB (1047 kB) | 1.8 MiB (1817 kB) | 1.74× | PSS of shared memory |
| `Shared_Clean` | 9.4 MiB (9576 kB) | 80.4 MiB (82304 kB) | 8.59× | Clean shared pages |
| `Shared_Dirty` | 108 kB | 192 kB | 1.78× | Dirty shared pages |
| `Private_Clean` | 18.8 MiB (19248 kB) | 29.3 MiB (30028 kB) | 1.56× | Clean private pages |
| `Private_Dirty` | 25.3 MiB (25928 kB) | 29.9 MiB (30592 kB) | 1.18× | Dirty private pages |
| `Referenced` | 53.6 MiB (54860 kB) | 139.8 MiB (143116 kB) | 2.61× | Pages referenced by the MMU |
| `Anonymous` | 25.1 MiB (25704 kB) | 29.7 MiB (30432 kB) | 1.18× | Resident anonymous memory |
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
| `size` | 737.9 MiB (755580 kB) | 1330.8 MiB (1362720 kB) | 1.80× | Total virtual size |
| `resident` | 53.6 MiB (54860 kB) | 139.8 MiB (143116 kB) | 2.61× | Resident |
| `shared` | 28.5 MiB (29156 kB) | 110.0 MiB (112684 kB) | 3.86× | Shared |
| `text` | 12 kB | 12.0 MiB (12244 kB) | 1020.33× | Executable text |
| `lib` | 0 kB | 0 kB | — | Libraries |
| `data` | 105.2 MiB (107716 kB) | 77.9 MiB (79760 kB) | 0.74× | Data + stack |
| `dt` | 0 kB | 0 kB | — | Dirty pages |

**Variation between the two animated runs:** in run 2, BamboUI moved `VmRSS` +104 kB, `Pss` +101 kB, `RssAnon` +112 kB, `Private_Dirty` +112 kB; egui moved `VmRSS` +68 kB, `Pss` +48 kB, `RssAnon` -84 kB, `Private_Dirty` -124 kB.

### Idle memory

Measurement with `BENCH_ANIM=0` after 3 s settle:

| Metric | BamboUI | egui |
| --- | ---: | ---: |
| `VmRSS` (run 1) | 35.7 MiB (36536 kB) | 138.8 MiB (142128 kB) |
| `Pss` (run 1) | 27.0 MiB (27680 kB) | 79.4 MiB (81292 kB) |
| `RssAnon` (run 1) | 7.3 MiB (7480 kB) | 28.6 MiB (29300 kB) |
| `Private_Dirty` (run 1) | 7.5 MiB (7648 kB) | 28.7 MiB (29388 kB) |
| Repeat `VmRSS` (run 2) | 35.8 MiB (36644 kB) | 138.7 MiB (142012 kB) |
| Repeat `Pss` (run 2) | 27.0 MiB (27668 kB) | 79.3 MiB (81200 kB) |
| Repeat `RssAnon` (run 2) | 7.3 MiB (7488 kB) | 28.6 MiB (29316 kB) |
| Repeat `Private_Dirty` (run 2) | 7.5 MiB (7660 kB) | 28.7 MiB (29404 kB) |
| Threads (idle) | 8 | 9 |

The idle capture verification (12 s) confirmed there are no periodic
repaints: identical initial/final hashes in BamboUI (True)
and egui (True); median verification CPU
0.0% and 0.0%.

### Disk size and other data

| Data | BamboUI | egui |
| --- | ---: | ---: |
| App executable | 28.0 KB (0.0 MiB) | 21538.9 KB (21.0 MiB) |
| Main library | `libbamboo.so` 28288.2 KB (27.6 MiB) | Statically linked into the binary |
| App + main library | ~28316.2 KB (27.7 MiB) | 21538.9 KB (21.0 MiB) |
| Dynamic dependencies (`ldd`) | `libbamboo.so`, `libstdc++`, `libssl`, `libcrypto`, `libicuuc`, `libicudata`, `libc` | `libgcc_s`, `libm`, `libc` (Vulkan loaded from `wgpu`) |
| Threads (`Threads`) | 8 idle, 8 animating | 9 idle, 10 animating |

## Reading the results

- **Initialization:** BamboUI marked the visible window at 292.2 ms (range 275.9–295.3 ms) and first render at 41.7 ms; egui marked 436.1 ms and 156.8 ms respectively.
- **Idle:** both apps are event-driven with `BENCH_ANIM=0`; CPU medians in the 12 s verification: 0.0% (BamboUI) and 0.0% (egui). Identical initial/final captures: BamboUI=True, egui=True.
- **60 Hz animation and FPS:** the CPU trace gives 28.5% vs 28.0% (BamboUI vs egui; ratio 0.98×); FPS verification gives 59.7 fps vs 60.0 fps. BamboUI rebuilds and does full layout on every tick (no paint-only); egui rebuilds its tree as described above.
- **RAM:** BamboUI uses 53.6 MiB animated RSS versus egui's 139.8 MiB (2.61×), and 44.8 MiB PSS versus 80.4 MiB (1.79×). Anonymous memory: 25.1 vs 29.7 MiB (1.18×); `Private_Dirty`: 25.3 vs 29.9 MiB (1.18×).
- **Virtual memory and disk:** `VmSize` 737.9 vs 1330.8 MiB (1.80×); app + library ~27.7 MiB in BamboUI versus ~21.0 MiB in egui (ratio 0.76×).
- **Threads:** 8 idle / 8 animating in BamboUI; 9 / 10 in egui.

## Limitations and honesty about the measurement

- **Scene and nodes:** both render the same semantic scene of 383 tree elements (255 internal containers + 32 leaves with text and bar, plus 7 header nodes; BamboUI counts 391 nodes with its internal root). Depth is 12 edges (13 levels), with 5 binary branching levels and 7 unary chains. Internal containers use 1 px padding and 2–4 px dynamic gap; **only depths 0 and 6 (every sixth level) carry border/radius without fill** and leaves carry background+border+radius, to avoid stacked full-screen border layers saturating the integrated GPU (HD 2500) in Rune/iced/GPUI and dropping below 60 fps. The remaining containers are transparent but still participate in flex layout.
- **Layout and animation:** every tick increments `frame`; binary container gaps, children's `grow` weights 5↔6, and the progress bar width (`progress` 0–100%) of all 32 leaves change; additionally 4 active leaves rotate per tick (`i % 8 == frame % 8`) whose `Lnnn vvv` text advances with `value += 1 + i%7` (the others keep their value until their turn). BamboUI does it with normal `request_repaint()` (rebuild + full layout, without `request_paint` or paint-only updates); egui rebuilds its immediate tree with Uis/Frames/Labels/ProgressBar; iced diffs its widget tree; GPUI regenerates its `Div`s; Rune rebuilds its `El`s. Data formulas and colors are identical, but layout/paint engines and fonts differ.
- **Scene adjustment (from 64 to 32 leaves):** before fixing the final scene, a 64-leaf / 703-node variant was tried with all 64 leaves changing text every tick. BamboUI and egui sustained ~60 fps, but on this i3-3240/HD2500 the idiomatic Rune/iced/GPUI apps fell well below 60 fps in exploratory tests (Rune ~10 fps due to shaping 64 dynamic texts and rounded borders; iced/GPUI ~25 fps). Branching was reduced to 32 leaves / 383 nodes (same depth 12) and text changes limited to 4 active leaves per tick (all progress bars, gaps, and grow weights still change each tick). The scene reported in this document is the 383-node one; it must not be read as the 703-node tree running at 60 fps in all libraries.
- **Warm cache:** data is warm start (warm shaders/pipelines and font cache). First cold open can be slower. Tables use 5 startup runs and later steady-state samples.
- **Background load and shared PSS:** the desktop ran Xorg, Mutter, and background apps (Spotify, Discord, rustcord); `loadavg` was 3.16, 6.89, 7.38 at start and 2.43, 5.64, 6.88 at end (1/5/15 min: 3.16/6.89/7.38 → 2.43/5.64/6.88). Each benchmark script measured BamboUI and egui sequentially within the same session; scripts for the 4 libraries ran one at a time, never in parallel. No `taskset` or isolated environment was used. Do not mix absolute PSS between sessions; within each pair the comparison is valid.
- **Different backends and APIs:** Vulkan via `wgpu` 30 in egui/eframe (with `Backends::VULKAN` and `ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER` for Ivy Bridge); Dawn/WebGPU on Vulkan in BamboUI. This affects CPU/GPU/RAM and FPS; not everything can be attributed to the UI framework.
- **Backend chosen in egui:** `eframe` with the default `wgpu` renderer. On this GPU, `wgpu` hides Ivy Bridge's Vulkan adapter because Mesa `hasvk` declares `conformanceVersion 0.0.0.0`; without extra configuration it would fall back to OpenGL or llvmpipe (software Vulkan). The app forces `Backends::VULKAN` and `InstanceFlags::ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER` in `examples/deep_tree_bench/src/main.rs` to use the same Vulkan hardware as BamboUI (Intel HD Graphics 2500, Mesa 25.2.8). Startup logs show `BENCH_BACKEND` with the Intel Vulkan adapter.
- **Typography:** BamboUI renders with embedded Inter and real weights; egui uses its default embedded proportional font (Ubuntu-Light) plus system fallback. In egui 0.38 `FontId` has no weight axis, so `strong`/`semibold` styles are approximated with egui's text style. The scene matches in content, data, colors, geometry, and formulas, but it is not a pixel-by-pixel rasterizer comparison.
- **Layout in egui:** egui has no per-widget weighted `flex-grow` distribution equivalent to CSS/Taffy; the app creates child Uis with `allocate_ui_with_layout` and computes child sizes from available area and the same 5/6 weights and 2–4 px gaps as the other apps. It is still a real egui Uis/Frames/labels tree, but not the same layout engine as BamboUI/GPUI/Rune/iced.
- **Animation and FPS verification:** the verification script checked identical idle captures at start/end (12 s) and three animated captures ~1 s apart; it also ran a 6 s run with `BENCH_ANIM=1 BENCH_FPS=1`, discarded the first sample (warm-up), and reported the median of the rest. The visible frame counter in captures advances in both apps. CPU figures are stable in both 5 s samples and in the 12 s trace, with the `loadavg` variation noted.
- **Instantaneous memory and CPU:** figures are steady-state samples; two animated runs and two idle runs are included, with variation between runs reported above. There is no user interaction or external content.
- **VRAM:** dedicated GPU memory per process was not measured; on this integrated Intel machine there is no `nvidia-smi`-style metric. Driver cost living in mapped buffers is inside RSS/PSS (part may be outside in GL drivers).
- **Different renderers:** BamboUI and egui have different painting models, rasterizers, and runtimes; this comparison measures the cost of the same app in each engine, not a claim about which is universally better.


## Reproduce

```bash
# BamboUI (`bench/deep-tree`, commit 27b6659)
cd /home/julian/Documentos/Proyectos/BamboUI
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target bamboo_deep_tree_bench_example -j"$(nproc)"
BENCH_ANIM=1 ./build/bamboo_deep_tree_bench_example
BENCH_ANIM=0 ./build/bamboo_deep_tree_bench_example
BENCH_ANIM=1 BENCH_FPS=1 ./build/bamboo_deep_tree_bench_example

# egui (repo oficial; commit medido 74e4dac)
cd /home/julian/Documentos/Proyectos/egui
cargo build --release -p egui_deep_tree_bench
BENCH_ANIM=1 ./target/release/egui_deep_tree_bench
BENCH_ANIM=0 ./target/release/egui_deep_tree_bench
```

The egui crate lives in `examples/deep_tree_bench/` inside the repo `https://github.com/emilk/egui.git` (does not touch its core). It uses the repo's `rust-toolchain` (1.95.0) and `eframe` with default features; the app configures `wgpu` with Vulkan backend and `ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER` in `examples/deep_tree_bench/src/main.rs` for this GPU.

The automated measurement and verification runs used a local benchmark
harness (not committed to this repository). Scripts ran sequentially (never
in parallel).

## See also

- [BamboUI benchmark guide](../../../guides/benchmarks.md) — startup phases,
  `BAMBOO_BENCH`, and how to interpret warm start.
- [BamboUI vs egui](egui.md) — v1 comparison with the flat dashboard scene.
- [BamboUI vs egui (v2)](egui_02.md) — v2 comparison with paint-only and
  Vulkan ICD selection in BamboUI.
- [Architecture: Renderer](../../../architecture/renderer.md) — BamboUI GPU pipeline.
