---
title: "BamboUI vs GPUI — deep tree"
group: benchmarks
order: 21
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

> 🌐 [Leer en español](../../../../es/benchmarks/vs/gpui/gpui_03.md)

# BamboUI vs GPUI — deep tree

Real comparison between **BamboUI** (C++20, Dawn/WebGPU on Vulkan) and **GPUI**
running **the same deep-tree app** on the same machine and X11 session.
This page is the v3 continuation of [BamboUI vs GPUI](gpui.md): instead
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
| Time to visible window | **BamboUI** | 306.7 ms vs 642.2 ms (GPUI uses 2.09× BamboUI's time) |
| Time to first render | **BamboUI** | 43.4 ms vs 409.3 ms (GPUI/BamboUI = 9.44×) |
| Initialization CPU to visible | **BamboUI** | 0.13 s vs 0.51 s (GPUI/BamboUI = 3.92×) |
| Idle CPU (verification) | Tie | 0.0% vs 0.0% (medians of 12 samples; both near zero) |
| CPU animating at 60 Hz (trace) | **BamboUI** | 28.0% vs 65.0% (12 s trace; ratio 2.32×) |
| FPS animating (verification) | Tie | 59.8 fps vs 58.1 fps (median of steady-state samples) |
| Resident memory (RSS, animated) | **BamboUI** | 53.8 MiB vs 167.7 MiB (GPUI uses 3.12× BamboUI's RSS) |
| Shared real memory (PSS, animated) | **BamboUI** | 45.0 MiB vs 109.1 MiB (GPUI uses 2.42× BamboUI's PSS) |
| Anonymous / private dirty RAM | **BamboUI** | 25.3 vs 45.0 MiB anonymous (1.78×); 25.5 vs 45.0 MiB private dirty (1.76×) |
| Total virtual memory (`VmSize`) | **BamboUI** | 738.1 vs 1,418.9 MiB (GPUI uses 1.92×) |
| Disk size (app + library) | **BamboUI** | ~27.7 MiB vs ~163.0 MiB (GPUI/BamboUI = 5.90×) |
| Process threads | **BamboUI** | 8/8 vs 14/14 (idle/animation) |

In this deep-tree scene (383 elements and per-tick dynamic layout), **BamboUI** and **GPUI** are compared with the same formulas and session conditions. The table above summarizes the real winners; each metric's detail is in the following sections, and backend, typography, and implementation differences are detailed in [Limitations and honesty about the measurement](#limitations-and-honesty-about-the-measurement).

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
| Rust compiler | rustc 1.100.0 (0ef1bc386 2026-11-09) / cargo 1.100.0 (3acc79c0c 2026-11-05) |
| BamboUI build | CMake `Release`, target `bamboo_deep_tree_bench_example` (branch `bench/deep-tree`, commit `27b6659`) |
| GPUI build | `cargo build --release -p gpui --example deep_tree_bench` (commit `edf25d5`) |
| Graphics backend | Vulkan via `wgpu` in GPUI; Dawn/WebGPU on Vulkan in BamboUI |
| CPU affinity | No `taskset` |
| Background load | `loadavg` 1.26, 3.15, 5.51 at start and 1.95, 2.88, 5.17 at end (1/5/15 min: 1.26/3.15/5.51 → 1.95/2.88/5.17) |

The machine is an active desktop (Xorg, Mutter, and background applications).
Both apps were measured sequentially in the same session; the data
serve to compare **BamboUI against GPUI** under these conditions, not as
absolute values of an isolated machine.

## Compared apps

Both apps render the **same deterministic deep-tree scene**:

- **1080×760** window and title `"BamboUI Deep Tree Benchmark"` /
  `"GPUI Deep Tree Benchmark"`.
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
| BamboUI | `examples/deep_tree_bench/{main.cpp,view.cpp,view.hpp}` | C++20, CMake `Release`, target `bamboo_deep_tree_bench_example` | 28.0 KB + `libbamboo.so` 28,288.2 KB (27.6 MiB) | 383 tree elements (391 BamboUI nodes) · 13 levels · **59.8 fps** (median) |
| GPUI | `gpui/crates/gpui/examples/deep_tree_bench.rs` (ejemplo nuevo, sin tocar el core) | Rust release, `cargo build --release -p gpui --example deep_tree_bench` | 166,955.6 KB (163.0 MiB), statically linked | 383 tree elements · 13 levels · **58.1 fps** (median) |

- **GPUI implementation:** the app recursively builds a tree of `Div` (`div().flex_row()/flex_col()`, `flex_grow(5/6)`, `gap`, `rounded`, `border_1`, `bg`) with text and a progress bar made of two `div`s (track and fill `relative(progress/100)`). There is no flat painting: GPUI's retained tree is regenerated on every `render` with the current frame.

- **Backend:** both use hardware Vulkan; BamboUI via Dawn/WebGPU and GPUI via `wgpu`. GPUI's scene is reconstructed with its `div` element model and the same asynchronous 60 Hz timer as the other apps.

- **Typography:** BamboUI renders with embedded Inter and real weights; GPUI uses the system font with `FontWeight` (BOLD/SEMIBOLD). The scene matches in content, layout, colors, and formulas, but it is not a pixel-by-pixel comparison of the same text rasterizer.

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

| Metric | BamboUI | GPUI | Ratio (GPUI/BamboUI) |
| --- | ---: | ---: | ---: |
| Spawn → X window visible (median) | 306.7 ms | 642.2 ms | 2.09× |
| Range of 5 launches | 285.1–318.9 ms | 594.4–739.5 ms | — |
| First reported render (median) | 43.4 ms | 409.3 ms | 9.44× |
| First render range | 35.9–48.3 ms | 389.9–505.2 ms | — |
| CPU to visible window (median) | 0.13 s | 0.51 s | 3.92× |
| CPU to visible range | 0.12–0.14 s | 0.49–0.54 s | — |

### Individual samples

| Run | BamboUI visible | BamboUI first render | BamboUI CPU | GPUI visible | GPUI first render | GPUI CPU |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 318.9 ms | 35.9 ms | 0.14 s | 594.4 ms | 409.3 ms | 0.51 s |
| 2 | 306.7 ms | 48.3 ms | 0.13 s | 603.3 ms | 390.9 ms | 0.50 s |
| 3 | 307.1 ms | 43.0 ms | 0.14 s | 739.5 ms | 389.9 ms | 0.49 s |
| 4 | 293.6 ms | 46.0 ms | 0.13 s | 719.5 ms | 505.2 ms | 0.54 s |
| 5 | 285.1 ms | 43.4 ms | 0.12 s | 642.2 ms | 417.5 ms | 0.52 s |

In this scene and machine, BamboUI showed the visible window at a median of 306.7 ms versus GPUI's 642.2 ms (GPUI/BamboUI ratio = 2.09×); first render marked 43.4 ms versus 409.3 ms (ratio 9.44×), and CPU to visible was 0.13 s versus 0.51 s (ratio 3.92×). Ranges of 5 launches are in the table; startup is warm start.

## CPU

| Mode | BamboUI | GPUI |
| --- | ---: | ---: |
| Idle, 5 s sample (run 1) | 0.0% (0.00 s CPU) | 0.4% (0.02 s CPU) |
| Idle, 5 s sample (run 2) | 0.0% (0.00 s CPU) | 0.4% (0.02 s CPU) |
| Total CPU since launch while idle (run 1 / 2) | 0.14 s / 0.13 s | 0.50 s / 0.52 s |
| 60 Hz animation, 5 s sample (run 1) | 29.2% (1.46 s CPU) | 67.4% (3.37 s CPU) |
| 60 Hz animation, 5 s sample (run 2) | 28.2% (1.41 s CPU) | 69.4% (3.47 s CPU) |
| Total CPU since launch while animating (run 1 / 2) | 2.54 s / 2.48 s | 5.95 s / 6.07 s |
| Process threads (idle / animation) | 8 / 8 | 14 / 14 |

### Continuous 12 s trace at 60 Hz

Values as % of one core, one sample per second:

- **BamboUI:** `27.0, 29.0, 27.0, 28.0, 30.0, 28.0, 28.0, 32.0, 29.0, 30.0, 28.0, 27.0` → range 27.0–32.0%, median 28.0%.
- **GPUI:** `65.0, 65.0, 65.0, 65.0, 66.0, 65.0, 64.0, 64.0, 65.0, 68.0, 67.0, 68.0` → range 64.0–68.0%, median 65.0%.

In the 12 s trace, GPUI's median CPU was 65.0% versus BamboUI's 28.0% (GPUI/BamboUI ratio = 2.32×). The 5 s samples gave 28.2–29.2% in BamboUI and 67.4–69.4% in GPUI. While idle, the 12-sample 1 s verification gave a median of 0.0% in BamboUI and 0.0% in GPUI; captures at the start and end of those 12 s were byte-for-byte identical in both apps (BamboUI: `True`, GPUI: `True`).

### Verified FPS (60 Hz animation)

The FPS verification with `BENCH_ANIM=1 BENCH_FPS=1` (6 s, discarding the first warm-up sample) gave in BamboUI a median of 59.8 fps (range 59.4–59.8; steady-state samples: `59.8, 59.8, 59.4, 59.8, 59.8`) and in GPUI a median of 58.1 fps (range 57.1–59.1; steady-state samples: `59.1, 58.1, 57.1, 59.1, 57.1`). The scene goal was ~60 fps with 383 elements; real values are in this table.

## Full RAM

All values are in **kB** and **MiB** (`kB / 1024`) for the animated app in
steady state (run 1). The ratio column is `GPUI / BamboUI`.

### `/proc/<pid>/status`

| Metric | BamboUI | GPUI | Ratio | What it measures |
| --- | ---: | ---: | ---: | --- |
| `VmPeak` | 738.1 MiB (755792 kB) | 1,428.9 MiB (1463228 kB) | 1.94× | Peak process virtual memory |
| `VmSize` | 738.1 MiB (755780 kB) | 1,418.9 MiB (1452952 kB) | 1.92× | Current virtual memory size |
| `VmLck` | 0 kB | 0 kB | — | Pages locked in RAM |
| `VmPin` | 0 kB | 0 kB | — | Pinned pages |
| `VmHWM` | 53.8 MiB (55044 kB) | 167.7 MiB (171696 kB) | 3.12× | Peak resident memory (high-water mark) |
| `VmRSS` | 53.8 MiB (55044 kB) | 167.7 MiB (171696 kB) | 3.12× | Current resident memory |
| `RssAnon` | 25.3 MiB (25888 kB) | 45.0 MiB (46052 kB) | 1.78× | Resident anonymous pages (heap/stack) |
| `RssFile` | 27.2 MiB (27896 kB) | 122.7 MiB (125640 kB) | 4.50× | Mapped file pages (code, libs, data) |
| `RssShmem` | 1.2 MiB (1260 kB) | 4 kB | 0.00× | Shared memory pages (shmem) |
| `VmData` | 105.2 MiB (107772 kB) | 80.2 MiB (82168 kB) | 0.76× | Data + heap + virtual stack segment |
| `VmStk` | 132 kB | 172 kB | 1.30× | Mapped stack |
| `VmExe` | 12 kB | 16.2 MiB (16600 kB) | 1,383.33× | Binary executable text segment |
| `VmLib` | 42.0 MiB (42988 kB) | 303.1 MiB (310420 kB) | 7.22× | Mapped shared library code |
| `VmPTE` | 340 kB | 988 kB | 2.91× | Page table entries |
| `VmSwap` | 0 kB | 0 kB | — | Swapped memory |
| `HugetlbPages` | 0 kB | 0 kB | — | hugetlbfs huge pages |

### `/proc/<pid>/smaps_rollup`

| Metric | BamboUI | GPUI | Ratio | What it measures |
| --- | ---: | ---: | ---: | --- |
| `Rss` | 53.8 MiB (55044 kB) | 167.7 MiB (171696 kB) | 3.12× | Total resident |
| `Pss` | 45.0 MiB (46064 kB) | 109.1 MiB (111712 kB) | 2.43× | Proportional resident (shared real RAM) |
| `Pss_Dirty` | 25.5 MiB (26156 kB) | 45.0 MiB (46054 kB) | 1.76× | PSS of dirty pages |
| `Pss_Anon` | 25.3 MiB (25888 kB) | 45.0 MiB (46052 kB) | 1.78× | PSS of anonymous memory |
| `Pss_File` | 18.7 MiB (19128 kB) | 64.1 MiB (65658 kB) | 3.43× | PSS of file pages |
| `Pss_Shmem` | 1.0 MiB (1047 kB) | 2 kB | 0.00× | PSS of shared memory |
| `Shared_Clean` | 9.4 MiB (9576 kB) | 83.6 MiB (85636 kB) | 8.94× | Clean shared pages |
| `Shared_Dirty` | 108 kB | 4 kB | 0.04× | Dirty shared pages |
| `Private_Clean` | 18.8 MiB (19248 kB) | 39.1 MiB (40004 kB) | 2.08× | Clean private pages |
| `Private_Dirty` | 25.5 MiB (26112 kB) | 45.0 MiB (46052 kB) | 1.76× | Dirty private pages |
| `Referenced` | 53.8 MiB (55044 kB) | 167.7 MiB (171696 kB) | 3.12× | Pages referenced by the MMU |
| `Anonymous` | 25.3 MiB (25888 kB) | 45.0 MiB (46052 kB) | 1.78× | Resident anonymous memory |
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
| `size` | 738.1 MiB (755780 kB) | 1,418.9 MiB (1452952 kB) | 1.92× | Total virtual size |
| `resident` | 53.8 MiB (55044 kB) | 167.7 MiB (171696 kB) | 3.12× | Resident |
| `shared` | 28.5 MiB (29156 kB) | 122.7 MiB (125644 kB) | 4.31× | Shared |
| `text` | 12 kB | 16.2 MiB (16600 kB) | 1,383.33× | Executable text |
| `lib` | 0 kB | 0 kB | — | Libraries |
| `data` | 105.4 MiB (107904 kB) | 80.4 MiB (82340 kB) | 0.76× | Data + stack |
| `dt` | 0 kB | 0 kB | — | Dirty pages |

**Variation between the two animated runs:** in run 2, BamboUI moved `VmRSS` -60 kB, `Pss` -60 kB, `RssAnon` -60 kB, `Private_Dirty` -60 kB; GPUI moved `VmRSS` -224 kB, `Pss` -155 kB, `RssAnon` +56 kB, `Private_Dirty` +56 kB.

### Idle memory

Measurement with `BENCH_ANIM=0` after 3 s settle:

| Metric | BamboUI | GPUI |
| --- | ---: | ---: |
| `VmRSS` (run 1) | 35.8 MiB (36628 kB) | 167.3 MiB (171316 kB) |
| `Pss` (run 1) | 27.0 MiB (27652 kB) | 108.7 MiB (111308 kB) |
| `RssAnon` (run 1) | 7.3 MiB (7472 kB) | 45.1 MiB (46156 kB) |
| `Private_Dirty` (run 1) | 7.5 MiB (7640 kB) | 45.1 MiB (46156 kB) |
| Repeat `VmRSS` (run 2) | 35.8 MiB (36664 kB) | 167.0 MiB (171004 kB) |
| Repeat `Pss` (run 2) | 27.0 MiB (27688 kB) | 108.5 MiB (111056 kB) |
| Repeat `RssAnon` (run 2) | 7.3 MiB (7508 kB) | 45.1 MiB (46152 kB) |
| Repeat `Private_Dirty` (run 2) | 7.5 MiB (7680 kB) | 45.1 MiB (46152 kB) |
| Threads (idle) | 8 | 14 |

The idle capture verification (12 s) confirmed there are no periodic
repaints: identical initial/final hashes in BamboUI (True)
and GPUI (True); median verification CPU
0.0% and 0.0%.

### Disk size and other data

| Data | BamboUI | GPUI |
| --- | ---: | ---: |
| App executable | 28.0 KB (0.0 MiB) | 166,955.6 KB (163.0 MiB) |
| Main library | `libbamboo.so` 28,288.2 KB (27.6 MiB) | Statically linked into the binary |
| App + main library | ~28,316.2 KB (27.7 MiB) | 166,955.6 KB (163.0 MiB) |
| Dynamic dependencies (`ldd`) | `libbamboo.so`, `libstdc++`, `libssl`, `libcrypto`, `libicuuc`, `libicudata`, `libc` | `libgcc_s`, `libm`, `libc`, `libxkbcommon`, GL/X11 del sistema |
| Threads (`Threads`) | 8 idle, 8 animating | 14 idle, 14 animating |

## Reading the results

- **Initialization:** BamboUI marked the visible window at 306.7 ms (range 285.1–318.9 ms) and first render at 43.4 ms; GPUI marked 642.2 ms and 409.3 ms respectively.
- **Idle:** both apps are event-driven with `BENCH_ANIM=0`; CPU medians in the 12 s verification: 0.0% (BamboUI) and 0.0% (GPUI). Identical initial/final captures: BamboUI=True, GPUI=True.
- **60 Hz animation and FPS:** the CPU trace gives 28.0% vs 65.0% (BamboUI vs GPUI; ratio 2.32×); FPS verification gives 59.8 fps vs 58.1 fps. BamboUI rebuilds and does full layout on every tick (no paint-only); GPUI rebuilds its tree as described above.
- **RAM:** BamboUI uses 53.8 MiB animated RSS versus GPUI's 167.7 MiB (3.12×), and 45.0 MiB PSS versus 109.1 MiB (2.42×). Anonymous memory: 25.3 vs 45.0 MiB (1.78×); `Private_Dirty`: 25.5 vs 45.0 MiB (1.76×).
- **Virtual memory and disk:** `VmSize` 738.1 vs 1418.9 MiB (1.92×); app + library ~27.7 MiB in BamboUI versus ~163.0 MiB in GPUI (ratio 5.90×).
- **Threads:** 8 idle / 8 animating in BamboUI; 14 / 14 in GPUI.

## Limitations and honesty about the measurement

- **Scene and nodes:** both render the same semantic scene of 383 tree elements (255 internal containers + 32 leaves with text and bar, plus 7 header nodes; BamboUI counts 391 nodes with its internal root). Depth is 12 edges (13 levels), with 5 binary branching levels and 7 unary chains. Internal containers use 1 px padding and 2–4 px dynamic gap; **only depths 0 and 6 (every sixth level) carry border/radius without fill** and leaves carry background+border+radius, to avoid stacked full-screen border layers saturating the integrated GPU (HD 2500) in Rune/iced/GPUI and dropping below 60 fps. The remaining containers are transparent but still participate in flex layout.
- **Layout and animation:** every tick increments `frame`; binary container gaps, children's `grow` weights 5↔6, and the progress bar width (`progress` 0–100%) of all 32 leaves change; additionally 4 active leaves rotate per tick (`i % 8 == frame % 8`) whose `Lnnn vvv` text advances with `value += 1 + i%7` (the others keep their value until their turn). BamboUI does it with normal `request_repaint()` (rebuild + full layout, without `request_paint` or paint-only updates); egui rebuilds its immediate tree with Uis/Frames/Labels/ProgressBar; iced diffs its widget tree; GPUI regenerates its `Div`s; Rune rebuilds its `El`s. Data formulas and colors are identical, but layout/paint engines and fonts differ.
- **Scene adjustment (from 64 to 32 leaves):** before fixing the final scene, a 64-leaf / 703-node variant was tried with all 64 leaves changing text every tick. BamboUI and egui sustained ~60 fps, but on this i3-3240/HD2500 the idiomatic Rune/iced/GPUI apps fell well below 60 fps in exploratory tests (Rune ~10 fps due to shaping 64 dynamic texts and rounded borders; iced/GPUI ~25 fps). Branching was reduced to 32 leaves / 383 nodes (same depth 12) and text changes limited to 4 active leaves per tick (all progress bars, gaps, and grow weights still change each tick). The scene reported in this document is the 383-node one; it must not be read as the 703-node tree running at 60 fps in all libraries.
- **Warm cache:** data is warm start (warm shaders/pipelines and font cache). First cold open can be slower. Tables use 5 startup runs and later steady-state samples.
- **Background load and shared PSS:** the desktop ran Xorg, Mutter, and background apps (Spotify, Discord, rustcord); `loadavg` was 1.26, 3.15, 5.51 at start and 1.95, 2.88, 5.17 at end (1/5/15 min: 1.26/3.15/5.51 → 1.95/2.88/5.17). Each benchmark script measured BamboUI and GPUI sequentially within the same session; scripts for the 4 libraries ran one at a time, never in parallel. No `taskset` or isolated environment was used. Do not mix absolute PSS between sessions; within each pair the comparison is valid.
- **Different backends and APIs:** Vulkan via `wgpu` in GPUI; Dawn/WebGPU on Vulkan in BamboUI. This affects CPU/GPU/RAM and FPS; not everything can be attributed to the UI framework.
- **Backend:** both use hardware Vulkan; BamboUI via Dawn/WebGPU and GPUI via `wgpu`. GPUI's scene is reconstructed with its `div` element model and the same asynchronous 60 Hz timer as the other apps.
- **Typography:** BamboUI renders with embedded Inter and real weights; GPUI uses the system font with `FontWeight` (BOLD/SEMIBOLD). The scene matches in content, layout, colors, and formulas, but it is not a pixel-by-pixel comparison of the same text rasterizer.
- **GPUI release with debuginfo:** the binary includes debug info from the release profile; that increases mapped file pages and can affect `RssFile`/`Private_Clean`.
- **GPUI tree:** the scene uses `flex_grow` on binary container children and `h_full`/`w_full` on the cross axis, replicating the same distribution as the other apps; layout runs in GPUI's Taffy engine. Transparent nodes on levels not multiples of 3 paint no border/background.
- **Animation and FPS verification:** the verification script checked identical idle captures at start/end (12 s) and three animated captures ~1 s apart; it also ran a 6 s run with `BENCH_ANIM=1 BENCH_FPS=1`, discarded the first sample (warm-up), and reported the median of the rest. The visible frame counter in captures advances in both apps. CPU figures are stable in both 5 s samples and in the 12 s trace, with the `loadavg` variation noted.
- **Instantaneous memory and CPU:** figures are steady-state samples; two animated runs and two idle runs are included, with variation between runs reported above. There is no user interaction or external content.
- **VRAM:** dedicated GPU memory per process was not measured; on this integrated Intel machine there is no `nvidia-smi`-style metric. Driver cost living in mapped buffers is inside RSS/PSS (part may be outside in GL drivers).
- **Different renderers:** BamboUI and GPUI have different painting models, rasterizers, and runtimes; this comparison measures the cost of the same app in each engine, not a claim about which is universally better.

## Reproduce

```bash
# BamboUI (`bench/deep-tree`, commit 27b6659)
cd /home/julian/Documentos/Proyectos/BamboUI
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target bamboo_deep_tree_bench_example -j"$(nproc)"
BENCH_ANIM=1 ./build/bamboo_deep_tree_bench_example
BENCH_ANIM=0 ./build/bamboo_deep_tree_bench_example
BENCH_ANIM=1 BENCH_FPS=1 ./build/bamboo_deep_tree_bench_example

# GPUI (repo oficial; commit medido edf25d5)
cd /home/julian/Documentos/Proyectos/gpui
cargo build --release -p gpui --example deep_tree_bench
BENCH_ANIM=1 ./target/release/examples/deep_tree_bench
BENCH_ANIM=0 ./target/release/examples/deep_tree_bench
```

The example lives in `crates/gpui/examples/deep_tree_bench.rs` and was registered as `[[example]]` in `crates/gpui/Cargo.toml` (does not touch GPUI core). If the distribution does not provide the development symlink for `libxkbcommon-x11`, the `xkbcommon` crate needs to link `libxkbcommon-x11.so` (for example with a local symlink to `libxkbcommon-x11.so.0` and `RUSTFLAGS="-L native=<path>"`).

The automated measurement and verification runs used a local benchmark
harness (not committed to this repository). Scripts ran sequentially (never
in parallel).

## See also

- [BamboUI benchmark guide](../../../guides/benchmarks.md) — startup phases,
  `BAMBOO_BENCH`, and how to interpret warm start.
- [BamboUI vs GPUI](gpui.md) — v1 comparison with the flat dashboard scene.
- [BamboUI vs GPUI (v2)](gpui_02.md) — v2 comparison with paint-only and
  Vulkan ICD selection in BamboUI.
- [Architecture: Renderer](../../../architecture/renderer.md) — BamboUI GPU pipeline.
