---
title: "BamboUI vs Rune — deep tree"
group: benchmarks
order: 41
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

> 🌐 [Leer en español](../../../../es/benchmarks/vs/rune/rune_03.md)

# BamboUI vs Rune — deep tree

Real comparison between **BamboUI** (C++20, Dawn/WebGPU on Vulkan) and **Rune**
running **the same deep-tree app** on the same machine and X11 session.
This page is the v3 continuation of [BamboUI vs Rune](rune.md): instead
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
| Time to visible window | **Rune** | 299,1 ms vs 283,1 ms (BamboUI usa 1,06×) |
| Time to first render | **BamboUI** | 45.3 ms vs 84.2 ms (Rune/BamboUI = 1.86×) |
| Initialization CPU to visible | **Rune** | 0.13 s vs 0.12 s (Rune/BamboUI = 0.92×) |
| Idle CPU (verification) | Tie | 0.0% vs 0.0% (medians of 12 samples; both near zero) |
| CPU animating at 60 Hz (trace) | **BamboUI** | 29.0% vs 76.0% (12 s trace; ratio 2.62×) |
| FPS animating (verification) | Tie | 59.7 fps vs 59.1 fps (median of steady-state samples) |
| Resident memory (RSS, animated) | **Rune** | 53.6 MiB vs 48.7 MiB (Rune uses 0.91× BamboUI's RSS) |
| Shared real memory (PSS, animated) | **Rune** | 44.9 MiB vs 41.4 MiB (Rune uses 0.92× BamboUI's PSS) |
| Anonymous / private dirty RAM | **Rune** | 25.1 vs 10.4 MiB anonymous (0.41×); 25.4 vs 10.6 MiB private dirty (0.42×) |
| Total virtual memory (`VmSize`) | **BamboUI** | 737.9 vs 944.5 MiB (Rune uses 1.28×) |
| Disk size (app + library) | **BamboUI** | ~27.7 MiB vs ~34.7 MiB (Rune/BamboUI = 1.26×) |
| Process threads | **BamboUI** | 8/8 vs 12/12 (idle/animation) |

In this deep-tree scene (383 elements and per-tick dynamic layout), **BamboUI** and **Rune** are compared with the same formulas and session conditions. The table above summarizes the real winners; each metric's detail is in the following sections, and backend, typography, and implementation differences are detailed in [Limitations and honesty about the measurement](#limitations-and-honesty-about-the-measurement).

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
| Rust compiler | rustc 1.99.1 (58cf8f9c3 2026-10-13) / cargo 1.99.1 (5f94df478 2026-08-27) |
| BamboUI build | CMake `Release`, target `bamboo_deep_tree_bench_example` (branch `bench/deep-tree`, commit `27b6659`) |
| Rune build | `cargo build --release -p rune_deep_tree_bench` (commit `9c66617`) |
| Graphics backend | Vulkan via `wgpu`/hardware Vulkan in Rune (`CpuFirst::Off`); Dawn/WebGPU on Vulkan in BamboUI |
| CPU affinity | No `taskset` |
| Background load | `loadavg` 1.66, 2.60, 4.87 at start and 2.27, 2.56, 4.61 at end (1/5/15 min: 1.66/2.60/4.87 → 2.27/2.56/4.61) |

The machine is an active desktop (Xorg, Mutter, and background applications).
Both apps were measured sequentially in the same session; the data
serve to compare **BamboUI against Rune** under these conditions, not as
absolute values of an isolated machine.

## Compared apps

Both apps render the **same deterministic deep-tree scene**:

- **1080×760** window and title `"BamboUI Deep Tree Benchmark"` /
  `"Rune Deep Tree Benchmark"`.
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
| Rune | `rune/examples/deep_tree_bench/{Cargo.toml,src/main.rs}` (new example, core untouched) | Rust release, `cargo build --release -p rune_deep_tree_bench` | 35,556.6 KB (34.7 MiB), statically linked | 383 tree elements · 13 levels · **59.1 fps** (median) |

- **Rune implementation:** the scene is built recursively with Rune's idiomatic builders `col/row/el/text` and flex layout (`rune-layout`/Taffy), replicating padding, gaps, grow 5/6, radii, and borders. `view` rebuilds the full 383-element tree every tick; Rune runs its retained/commit pipeline, layout, and paint.

- **Backend chosen in Rune:** Rune uses its own runtime on `wgpu`/Vulkan on Linux and retries with `ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER` when the conformant adapter does not appear; on this machine it picked the Intel HD Graphics 2500 (IVB GT1) hardware over Vulkan. `CpuFirst::Off` was set explicitly to compare both engines with direct GPU rendering; a default Rune on Linux opens the window earlier with `CpuPainter` and hands over to GPU in the background.

- **Typography:** BamboUI uses embedded Inter with real weights (regular/medium/semibold/bold). Rune also embeds Inter by default (Regular/Medium/SemiBold) and uses weights 400/500/600/700; 700 resolves to the nearest variant. Rune's default line height is 1.25× the size. The scene matches in content, data, colors, layout, and formulas, but glyph rasterization is not pixel-identical.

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

| Metric | BamboUI | Rune | Ratio (Rune/BamboUI) |
| --- | ---: | ---: | ---: |
| Spawn → X window visible (median) | 299.1 ms | 283.1 ms | 0.95× |
| Range of 5 launches | 296.8–335.2 ms | 242.0–311.8 ms | — |
| First reported render (median) | 45.3 ms | 84.2 ms | 1.86× |
| First render range | 36.2–56.4 ms | 78.8–93.2 ms | — |
| CPU to visible window (median) | 0.13 s | 0.12 s | 0.92× |
| CPU to visible range | 0.12–0.14 s | 0.12–0.12 s | — |

### Individual samples

| Run | BamboUI visible | BamboUI first render | BamboUI CPU | Rune visible | Rune first render | Rune CPU |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 296.8 ms | 45.9 ms | 0.12 s | 283.3 ms | 93.2 ms | 0.12 s |
| 2 | 335.2 ms | 56.4 ms | 0.14 s | 242.0 ms | 82.2 ms | 0.12 s |
| 3 | 299.1 ms | 45.3 ms | 0.13 s | 261.6 ms | 86.4 ms | 0.12 s |
| 4 | 297.5 ms | 38.2 ms | 0.13 s | 283.1 ms | 78.8 ms | 0.12 s |
| 5 | 318.6 ms | 36.2 ms | 0.13 s | 311.8 ms | 84.2 ms | 0.12 s |

In this scene and machine, BamboUI showed the visible window at a median of 299.1 ms versus Rune's 283.1 ms (Rune/BamboUI ratio = 0.95×); first render marked 45.3 ms versus 84.2 ms (ratio 1.86×), and CPU to visible was 0.13 s versus 0.12 s (ratio 0.92×). Ranges of 5 launches are in the table; startup is warm start.

## CPU

| Mode | BamboUI | Rune |
| --- | ---: | ---: |
| Idle, 5 s sample (run 1) | 0.2% (0.01 s CPU) | 0.0% (0.00 s CPU) |
| Idle, 5 s sample (run 2) | 0.0% (0.00 s CPU) | 0.0% (0.00 s CPU) |
| Total CPU since launch while idle (run 1 / 2) | 0.15 s / 0.14 s | 0.11 s / 0.11 s |
| 60 Hz animation, 5 s sample (run 1) | 28.8% (1.44 s CPU) | 75.6% (3.78 s CPU) |
| 60 Hz animation, 5 s sample (run 2) | 28.4% (1.42 s CPU) | 75.2% (3.76 s CPU) |
| Total CPU since launch while animating (run 1 / 2) | 2.47 s / 2.48 s | 6.39 s / 6.37 s |
| Process threads (idle / animation) | 8 / 8 | 12 / 12 |

### Continuous 12 s trace at 60 Hz

Values as % of one core, one sample per second:

- **BamboUI:** `27.0, 28.0, 30.0, 27.0, 31.0, 29.0, 27.0, 31.0, 28.0, 30.0, 29.0, 32.0` → range 27.0–32.0%, median 29.0%.
- **Rune:** `76.0, 77.0, 78.0, 74.0, 77.0, 75.0, 76.0, 76.0, 77.0, 75.0, 77.0, 76.0` → range 74.0–78.0%, median 76.0%.

In the 12 s trace, Rune's median CPU was 76.0% versus BamboUI's 29.0% (Rune/BamboUI ratio = 2.62×). The 5 s samples gave 28.4–28.8% in BamboUI and 75.2–75.6% in Rune. While idle, the 12-sample 1 s verification gave a median of 0.0% in BamboUI and 0.0% in Rune; captures at the start and end of those 12 s were byte-for-byte identical in both apps (BamboUI: `True`, Rune: `True`).

### Verified FPS (60 Hz animation)

The FPS verification with `BENCH_ANIM=1 BENCH_FPS=1` (6 s, discarding the first warm-up sample) gave in BamboUI a median of 59.7 fps (range 59.4–59.8; steady-state samples: `59.6, 59.7, 59.4, 59.8, 59.8`) and in Rune a median of 59.1 fps (range 53.0–60.0; steady-state samples: `60.0, 59.1, 53.0, 59.1, 60.0`). The scene goal was ~60 fps with 383 elements; real values are in this table.

## Full RAM

All values are in **kB** and **MiB** (`kB / 1024`) for the animated app in
steady state (run 1). The ratio column is `Rune / BamboUI`.

### `/proc/<pid>/status`

| Metric | BamboUI | Rune | Ratio | What it measures |
| --- | ---: | ---: | ---: | --- |
| `VmPeak` | 737.9 MiB (755636 kB) | 944.5 MiB (967212 kB) | 1.28× | Peak process virtual memory |
| `VmSize` | 737.9 MiB (755624 kB) | 944.5 MiB (967212 kB) | 1.28× | Current virtual memory size |
| `VmLck` | 0 kB | 0 kB | — | Pages locked in RAM |
| `VmPin` | 0 kB | 0 kB | — | Pinned pages |
| `VmHWM` | 53.6 MiB (54888 kB) | 48.7 MiB (49864 kB) | 0.91× | Peak resident memory (high-water mark) |
| `VmRSS` | 53.6 MiB (54888 kB) | 48.7 MiB (49864 kB) | 0.91× | Current resident memory |
| `RssAnon` | 25.1 MiB (25748 kB) | 10.4 MiB (10612 kB) | 0.41× | Resident anonymous pages (heap/stack) |
| `RssFile` | 27.2 MiB (27880 kB) | 35.9 MiB (36716 kB) | 1.32× | Mapped file pages (code, libs, data) |
| `RssShmem` | 1.2 MiB (1260 kB) | 2.5 MiB (2536 kB) | 2.01× | Shared memory pages (shmem) |
| `VmData` | 105.1 MiB (107616 kB) | 82.7 MiB (84700 kB) | 0.79× | Data + heap + virtual stack segment |
| `VmStk` | 132 kB | 348 kB | 2.64× | Mapped stack |
| `VmExe` | 12 kB | 24.8 MiB (25360 kB) | 2,113.33× | Binary executable text segment |
| `VmLib` | 42.0 MiB (42988 kB) | 20.7 MiB (21232 kB) | 0.49× | Mapped shared library code |
| `VmPTE` | 336 kB | 356 kB | 1.06× | Page table entries |
| `VmSwap` | 0 kB | 0 kB | — | Swapped memory |
| `HugetlbPages` | 0 kB | 0 kB | — | hugetlbfs huge pages |

### `/proc/<pid>/smaps_rollup`

| Metric | BamboUI | Rune | Ratio | What it measures |
| --- | ---: | ---: | ---: | --- |
| `Rss` | 53.6 MiB (54888 kB) | 48.7 MiB (49864 kB) | 0.91× | Total resident |
| `Pss` | 44.9 MiB (45949 kB) | 41.4 MiB (42410 kB) | 0.92× | Proportional resident (shared real RAM) |
| `Pss_Dirty` | 25.4 MiB (26016 kB) | 10.7 MiB (10999 kB) | 0.42× | PSS of dirty pages |
| `Pss_Anon` | 25.1 MiB (25748 kB) | 10.4 MiB (10612 kB) | 0.41× | PSS of anonymous memory |
| `Pss_File` | 18.7 MiB (19153 kB) | 29.4 MiB (30112 kB) | 1.57× | PSS of file pages |
| `Pss_Shmem` | 1.0 MiB (1047 kB) | 1.6 MiB (1685 kB) | 1.61× | PSS of shared memory |
| `Shared_Clean` | 9.3 MiB (9528 kB) | 7.9 MiB (8056 kB) | 0.85× | Clean shared pages |
| `Shared_Dirty` | 108 kB | 444 kB | 4.11× | Dirty shared pages |
| `Private_Clean` | 18.8 MiB (19280 kB) | 29.8 MiB (30552 kB) | 1.58× | Clean private pages |
| `Private_Dirty` | 25.4 MiB (25972 kB) | 10.6 MiB (10812 kB) | 0.42× | Dirty private pages |
| `Referenced` | 53.6 MiB (54888 kB) | 48.7 MiB (49864 kB) | 0.91× | Pages referenced by the MMU |
| `Anonymous` | 25.1 MiB (25748 kB) | 10.4 MiB (10612 kB) | 0.41× | Resident anonymous memory |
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

| Field | BamboUI | Rune | Ratio | What it measures |
| --- | ---: | ---: | ---: | --- |
| `size` | 737.9 MiB (755624 kB) | 944.5 MiB (967212 kB) | 1.28× | Total virtual size |
| `resident` | 53.6 MiB (54888 kB) | 48.7 MiB (49864 kB) | 0.91× | Resident |
| `shared` | 28.5 MiB (29140 kB) | 38.3 MiB (39252 kB) | 1.35× | Shared |
| `text` | 12 kB | 24.8 MiB (25360 kB) | 2,113.33× | Executable text |
| `lib` | 0 kB | 0 kB | — | Libraries |
| `data` | 105.2 MiB (107748 kB) | 83.1 MiB (85048 kB) | 0.79× | Data + stack |
| `dt` | 0 kB | 0 kB | — | Dirty pages |

**Variation between the two animated runs:** in run 2, BamboUI moved `VmRSS` +208 kB, `Pss` +171 kB, `RssAnon` +192 kB, `Private_Dirty` +196 kB; Rune moved `VmRSS` +556 kB, `Pss` +560 kB, `RssAnon` -124 kB, `Private_Dirty` -124 kB.

### Idle memory

Measurement with `BENCH_ANIM=0` after 3 s settle:

| Metric | BamboUI | Rune |
| --- | ---: | ---: |
| `VmRSS` (run 1) | 35.6 MiB (36496 kB) | 47.2 MiB (48296 kB) |
| `Pss` (run 1) | 27.0 MiB (27659 kB) | 39.9 MiB (40858 kB) |
| `RssAnon` (run 1) | 7.3 MiB (7464 kB) | 8.1 MiB (8324 kB) |
| `Private_Dirty` (run 1) | 7.5 MiB (7632 kB) | 8.3 MiB (8452 kB) |
| Repeat `VmRSS` (run 2) | 35.8 MiB (36628 kB) | 47.0 MiB (48156 kB) |
| Repeat `Pss` (run 2) | 27.0 MiB (27653 kB) | 39.8 MiB (40707 kB) |
| Repeat `RssAnon` (run 2) | 7.3 MiB (7472 kB) | 8.5 MiB (8692 kB) |
| Repeat `Private_Dirty` (run 2) | 7.5 MiB (7640 kB) | 8.6 MiB (8820 kB) |
| Threads (idle) | 8 | 12 |

The idle capture verification (12 s) confirmed there are no periodic
repaints: identical initial/final hashes in BamboUI (True)
and Rune (True); median verification CPU
0.0% and 0.0%.

### Disk size and other data

| Data | BamboUI | Rune |
| --- | ---: | ---: |
| App executable | 28.0 KB (0.0 MiB) | 35,556.6 KB (34.7 MiB) |
| Main library | `libbamboo.so` 28,288.2 KB (27.6 MiB) | Statically linked into the binary |
| App + main library | ~28,316.2 KB (27.7 MiB) | 35,556.6 KB (34.7 MiB) |
| Dynamic dependencies (`ldd`) | `libbamboo.so`, `libstdc++`, `libssl`, `libcrypto`, `libicuuc`, `libicudata`, `libc` | `libgcc_s`, `libm`, `libc` (Vulkan loaded from `wgpu`) |
| Threads (`Threads`) | 8 idle, 8 animating | 12 idle, 12 animating |

## Reading the results

- **Initialization:** BamboUI marked the visible window at 299.1 ms (range 296.8–335.2 ms) and first render at 45.3 ms; Rune marked 283.1 ms and 84.2 ms respectively.
- **Idle:** both apps are event-driven with `BENCH_ANIM=0`; CPU medians in the 12 s verification: 0.0% (BamboUI) and 0.0% (Rune). Identical initial/final captures: BamboUI=True, Rune=True.
- **60 Hz animation and FPS:** the CPU trace gives 29.0% vs 76.0% (BamboUI vs Rune; ratio 2.62×); FPS verification gives 59.7 fps vs 59.1 fps. BamboUI rebuilds and does full layout on every tick (no paint-only); Rune rebuilds its tree as described above.
- **RAM:** BamboUI uses 53.6 MiB animated RSS versus Rune's 48.7 MiB (0.91×), and 44.9 MiB PSS versus 41.4 MiB (0.92×). Anonymous memory: 25.1 vs 10.4 MiB (0.41×); `Private_Dirty`: 25.4 vs 10.6 MiB (0.42×).
- **Virtual memory and disk:** `VmSize` 737.9 vs 944.5 MiB (1.28×); app + library ~27.7 MiB in BamboUI versus ~34.7 MiB in Rune (ratio 1.26×).
- **Threads:** 8 idle / 8 animating in BamboUI; 12 / 12 in Rune.

## Limitations and honesty about the measurement

- **Scene and nodes:** both render the same semantic scene of 383 tree elements (255 internal containers + 32 leaves with text and bar, plus 7 header nodes; BamboUI counts 391 nodes with its internal root). Depth is 12 edges (13 levels), with 5 binary branching levels and 7 unary chains. Internal containers use 1 px padding and 2–4 px dynamic gap; **only depths 0 and 6 (every sixth level) carry border/radius without fill** and leaves carry background+border+radius, to avoid stacked full-screen border layers saturating the integrated GPU (HD 2500) in Rune/iced/GPUI and dropping below 60 fps. The remaining containers are transparent but still participate in flex layout.
- **Layout and animation:** every tick increments `frame`; binary container gaps, children's `grow` weights 5↔6, and the progress bar width (`progress` 0–100%) of all 32 leaves change; additionally 4 active leaves rotate per tick (`i % 8 == frame % 8`) whose `Lnnn vvv` text advances with `value += 1 + i%7` (the others keep their value until their turn). BamboUI does it with normal `request_repaint()` (rebuild + full layout, without `request_paint` or paint-only updates); egui rebuilds its immediate tree with Uis/Frames/Labels/ProgressBar; iced diffs its widget tree; GPUI regenerates its `Div`s; Rune rebuilds its `El`s. Data formulas and colors are identical, but layout/paint engines and fonts differ.
- **Scene adjustment (from 64 to 32 leaves):** before fixing the final scene, a 64-leaf / 703-node variant was tried with all 64 leaves changing text every tick. BamboUI and egui sustained ~60 fps, but on this i3-3240/HD2500 the idiomatic Rune/iced/GPUI apps fell well below 60 fps in exploratory tests (Rune ~10 fps due to shaping 64 dynamic texts and rounded borders; iced/GPUI ~25 fps). Branching was reduced to 32 leaves / 383 nodes (same depth 12) and text changes limited to 4 active leaves per tick (all progress bars, gaps, and grow weights still change each tick). The scene reported in this document is the 383-node one; it must not be read as the 703-node tree running at 60 fps in all libraries.
- **Warm cache:** data is warm start (warm shaders/pipelines and font cache). First cold open can be slower. Tables use 5 startup runs and later steady-state samples.
- **Background load and shared PSS:** the desktop ran Xorg, Mutter, and background apps (Spotify, Discord, rustcord); `loadavg` was 1.66, 2.60, 4.87 at start and 2.27, 2.56, 4.61 at end (1/5/15 min: 1.66/2.60/4.87 → 2.27/2.56/4.61). Each benchmark script measured BamboUI and Rune sequentially within the same session; scripts for the 4 libraries ran one at a time, never in parallel. No `taskset` or isolated environment was used. Do not mix absolute PSS between sessions; within each pair the comparison is valid.
- **Different backends and APIs:** Vulkan via `wgpu`/hardware Vulkan in Rune (`CpuFirst::Off`); Dawn/WebGPU on Vulkan in BamboUI. This affects CPU/GPU/RAM and FPS; not everything can be attributed to the UI framework.
- **Backend chosen in Rune:** Rune uses its own runtime on `wgpu`/Vulkan on Linux and retries with `ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER` when the conformant adapter does not appear; on this machine it picked the Intel HD Graphics 2500 (IVB GT1) hardware over Vulkan. `CpuFirst::Off` was set explicitly to compare both engines with direct GPU rendering; a default Rune on Linux opens the window earlier with `CpuPainter` and hands over to GPU in the background.
- **Typography:** BamboUI uses embedded Inter with real weights (regular/medium/semibold/bold). Rune also embeds Inter by default (Regular/Medium/SemiBold) and uses weights 400/500/600/700; 700 resolves to the nearest variant. Rune's default line height is 1.25× the size. The scene matches in content, data, colors, layout, and formulas, but glyph rasterization is not pixel-identical.
- **Rune is pre-release:** the `dev` branch (version 0.0.1) was measured; the project has not published a stable release yet and recommends pinning `dev` revs. Results can change between commits. Rune's default features and its release profile (`opt-level = "s"`, `lto = "thin"`, `strip = "symbols"`) were used.
- **`CpuFirst::Off` in Rune:** by default Rune on Linux can open windows with `CpuPainter` and hand over to GPU afterward; `CpuFirst::Off` was forced to measure the first frame and rendering directly on GPU against BamboUI.
- **Animation and FPS verification:** the verification script checked identical idle captures at start/end (12 s) and three animated captures ~1 s apart; it also ran a 6 s run with `BENCH_ANIM=1 BENCH_FPS=1`, discarded the first sample (warm-up), and reported the median of the rest. The visible frame counter in captures advances in both apps. CPU figures are stable in both 5 s samples and in the 12 s trace, with the `loadavg` variation noted.
- **Instantaneous memory and CPU:** figures are steady-state samples; two animated runs and two idle runs are included, with variation between runs reported above. There is no user interaction or external content.
- **VRAM:** dedicated GPU memory per process was not measured; on this integrated Intel machine there is no `nvidia-smi`-style metric. Driver cost living in mapped buffers is inside RSS/PSS (part may be outside in GL drivers).
- **Different renderers:** BamboUI and Rune have different painting models, rasterizers, and runtimes; this comparison measures the cost of the same app in each engine, not a claim about which is universally better.

## Reproduce

```bash
# BamboUI (`bench/deep-tree`, commit 27b6659)
cd /home/julian/Documentos/Proyectos/BamboUI
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target bamboo_deep_tree_bench_example -j"$(nproc)"
BENCH_ANIM=1 ./build/bamboo_deep_tree_bench_example
BENCH_ANIM=0 ./build/bamboo_deep_tree_bench_example
BENCH_ANIM=1 BENCH_FPS=1 ./build/bamboo_deep_tree_bench_example

# Rune (repo oficial; commit medido 9c66617)
cd /home/julian/Documentos/Proyectos/rune
cargo build --release -p rune_deep_tree_bench
BENCH_ANIM=1 ./target/release/rune_deep_tree_bench
BENCH_ANIM=0 ./target/release/rune_deep_tree_bench
```

The Rune crate lives in `examples/deep_tree_bench/` inside the repo `https://github.com/anomalyco/rune.git` (example crate added to the workspace; does not touch Rune core). It uses `rust-toolchain.toml`, Rune's default features, and sets `CpuFirst::Off` in `examples/deep_tree_bench/src/main.rs`. `RUNE_GPU_LOG=1` shows the chosen Vulkan adapter.

The automated measurement and verification runs used a local benchmark
harness (not committed to this repository). Scripts ran sequentially (never
in parallel).

## See also

- [BamboUI benchmark guide](../../../guides/benchmarks.md) — startup phases,
  `BAMBOO_BENCH`, and how to interpret warm start.
- [BamboUI vs Rune](rune.md) — v1 comparison with the flat dashboard scene.
- [BamboUI vs Rune (v2)](rune_02.md) — v2 comparison with paint-only and
  Vulkan ICD selection in BamboUI.
- [Architecture: Renderer](../../../architecture/renderer.md) — BamboUI GPU pipeline.
