---
title: "BamboUI vs Rune"
group: benchmarks
order: 40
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

> 🌐 [Leer en español](../../../../es/benchmarks/vs/rune/rune_02.md)

# BamboUI vs Rune

Real comparison between **BamboUI** (C++20, Dawn/WebGPU on Vulkan) and **Rune**
(Rust, anomalyco's native GPU framework with its own renderer, text, layout, and
animations) running **the same desktop app** on the same
machine and X11 session.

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
| Time to visible window | **Rune** | 272,0 ms vs 332,0 ms (Rune 0,82× antes; rangos solapados) |
| Time to first render | **BamboUI** | 64.6 ms vs 94.5 ms (~1.46× faster) |
| Initialization CPU to visible | **Rune** | 0.13 s vs 0.14 s (~1.08× less) |
| Idle CPU | **Tie** | 0.2–0.4% vs 0.0% (both near zero) |
| CPU animating at 60 Hz | **BamboUI** | 13.6–14.4% vs 26.6–28.8% (trace 14.0 vs 30.5%, ~2.18× less in BamboUI) |
| Resident memory (RSS, animated) | **BamboUI** | 39.5 MiB vs 55.6 MiB (Rune uses 1.41× BamboUI's) |
| Shared real memory (PSS, animated) | **BamboUI** | 26.8 MiB vs 45.3 MiB (Rune uses 1.69× BamboUI's) |
| Anonymous / private dirty RAM | **BamboUI** | 10.5 vs 16.9 MiB anonymous (1.61×); 10.6 vs 17.0 MiB private dirty (1.60×) |
| Total virtual memory (`VmSize`) | **BamboUI** | 723.1 vs 1,014.6 MiB (Rune 1.40×) |
| Disk size (app + library) | **BamboUI** | ~27.7 MiB vs ~34.7 MiB in Rune (~25% more in Rune) |
| Process threads | **BamboUI** | 8 vs 12 |

BamboUI is lighter than Rune in **every RAM metric** (RSS −29%,
PSS −41%, anonymous −38%, private dirty −38%), and also wins in **sustained
animation CPU** (~2.2× less), **first render**, **disk size**,
and **threads**. Rune keeps a slight advantage in visible window (272 vs
332 ms) and CPU to visible (0.13 vs 0.14 s).

## Vulkan ICD selection in BamboUI

The previous run attributed the RAM difference to Rune being a static
binary and BamboUI carrying `libbamboo.so`, `libicu`, `libssl`, and system
libraries. The breakdown by `/proc/<pid>/smaps` mappings showed another main cause:
when creating the Vulkan instance, the loader preloaded **all**
ICDs installed on the system even though the app ends up rendering on the Intel HD
2500. On this machine that included `libLLVM.so.20.1` (~45 MiB RSS, lavapipe/llvmpipe
dependency), the NVIDIA stack (~35 MiB), and other Vulkan ICDs
(~15 MiB).

Rune avoided that cost by loading directly only the compositor GPU's Vulkan
driver. BamboUI now incorporates the same behavior
(`src/gpu/dawn/vulkan_icd.{hpp,cpp}`) using the standard loader:

- Detects DRM cards with any `connected` connector in
  `/sys/class/drm` and resolves their kernel driver (`i915`, `amdgpu`,
  `nvidia`, `nouveau`, `msm`, `panfrost`, `v3d`, `asahi`, `virtio_gpu`, …).
- Finds ICD manifests whose name matches that driver in standard
  Vulkan directories (including NixOS and Flatpak) and temporarily sets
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
| RSS (`VmRSS`) | 132.4 MiB | **39.5 MiB** |
| PSS | 82.1 MiB | **26.8 MiB** |
| RssAnon / anonymous | 28.5 MiB | **10.5 MiB** |
| Private dirty | 28.6 MiB | **10.6 MiB** |
| `VmSize` | 1,034.9 MiB | **723.1 MiB** |
| First render (median) | 66.8 ms | **64.6 ms** |
| Visible window (median) | 282.8 ms | **332.0 ms** |

On this GPU only `libvulkan_intel_hasvk.so` (3.5 MiB RSS) and
`libvulkan_intel.so` (2.5 MiB) are mapped now, instead of the 9 ICDs tested before.
`libicu`/`libcrypto` still weigh little in RSS (~3 MiB between both); the big
saving is not loading foreign drivers. Remaining RSS is dominated by
`libbamboo.so` (~13 MiB), minimal Vulkan/Intel dependencies, and the anonymous
heap (~10 MiB while animating).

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
| Rust compiler | rustc 1.99.1 (toolchain fijado por `rust-toolchain.toml` de Rune) |
| BamboUI build | CMake `Release`, target `bamboo_random_bench_example` |
| Rune build | `cargo build --release -p rune_random_bench` (workspace release profile: `opt-level = "s"`, `lto = "thin"`, `codegen-units = 1`, `strip = "symbols"`; build ~20 min) |
| Graphics backend | Vulkan via Dawn/WebGPU in BamboUI (loader restricted to Intel ICD); `wgpu`/hardware Vulkan in Rune (`RUNE_GPU_LOG=1`: `rune: GPU "Intel(R) HD Graphics 2500 (IVB GT1)" (wgpu; Vulkan, IntegratedGpu, 0000:00:02.0)`) |
| CPU affinity | No `taskset` in the reported run |
| Background load | `loadavg` 2.01 at start and 2.25 at end (1/5/15 min: 2.01/2.69/2.85 → 2.25/2.52/2.77) |

The machine is an active desktop (Xorg, Mutter, and background applications).
Both apps were measured sequentially in the same session; the data
serve to compare **BamboUI against Rune** under these conditions, not as
absolute values of an isolated machine.

> **PSS warning:** in this session other desktop processes were
> sharing file pages of system libraries. PSS splits those pages among all
> processes mapping them; do not mix absolute PSS across pages measured in different
> sessions. The valid comparison is BamboUI versus Rune measured back-to-back in this same session.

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
  disables the timer to measure idle and startup.
- One-time print of `FIRST_RENDER_US <microseconds>` when entering the first
  frame/render.

| App | Code | Build | Binary / library |
| --- | --- | --- | --- |
| BamboUI | `examples/random_bench/{main.cpp,view.cpp,view.hpp}` | C++20, CMake `Release`, target `bamboo_random_bench_example` | 36.6 KB + `libbamboo.so` 28,288.2 KB (27.6 MiB) |
| Rune | `rune/examples/random_bench/{Cargo.toml,src/main.rs,README.md}` (example crate, core untouched) | `cargo build --release -p rune_random_bench` | 35,554.8 KB (34.7 MiB), statically linked (`libgcc_s`, `libm`, `libc`) |

- **BamboUI** was measured on commit `a9c1119` with the local Vulkan ICD
  selection change in the working tree. **Rune** was measured on commit `9c66617`
  of branch `dev` (**pre-release** project, version
  0.0.1). The example lives in
  `/home/julian/Documentos/Proyectos/rune/examples/random_bench`.
- **Backend chosen in Rune:** Rune uses its own runtime on `wgpu`/Vulkan
  on Linux. Its adapter selection retries with
  `ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER` when the conformant adapter does not
  appear; on this machine it chose **Intel HD Graphics 2500 (IVB
  GT1)** hardware over **Vulkan**. **`CpuFirst::Off`** was set explicitly to
  compare both engines with direct GPU rendering; a default Rune on Linux
  opens the window earlier with `CpuPainter` and hands over to GPU in the
  background.
- **Default fonts:** BamboUI uses **embedded Inter** with real weights
  (regular/medium/semibold/bold). Rune also embeds **Inter** by default
  (Regular/Medium/SemiBold) and uses weights 400/500/600/700; 700 resolves
  to the nearest variant. The scene matches in content, data, colors,
  and geometry, but glyph rasterization and line height (1.25× in
  Rune) are not pixel-identical.
- **Rune implementation:** the scene is built with Rune's idiomatic
  `col/row/el/text` APIs and flex layout (`rune-layout`/Taffy), replicating
  BamboUI's padding, gaps, grow, `justify_between`, radii, and borders.
  `view` rebuilds the full tree every tick; Rune runs its retained/commit pipeline,
  layout, and paint. It uses Rune's **default** features
  (`full-runtime`, `devtools`, `headless`, `tooling`, `embedded-fonts`,
  `x11`, `wayland`, codecs, etc.), so the 34.7 MiB binary also includes
  development tooling. A lean build with `default-features = false`
  would be smaller, but default behavior was measured.

## Methodology

1. **Startup (`BENCH_ANIM=0`):** 5 launches per app with warm
   shader/disk cache. Measured:
   - **Spawn → visible window:** wall-clock time from before `exec` until
     an `IsViewable` window with the expected title appears over X11.
     Includes dynamic loader, window creation, X11/WM, and first frame.
   - **First render (`FIRST_RENDER_US`):** mark each app prints when
     first entering its render/view-building function (in
     BamboUI in the view's `build`; in Rune when entering the first `view`
     that commits). It is not GPU `present`, but is comparable
     as a render-entry mark.
   - **CPU to visible:** process ticks (`utime + stime`) consumed
     until the window appears.
2. **Idle (`BENCH_ANIM=0`):** after 3 s settle, a 5 s sample without
   animation, two runs per app. The app schedules no periodic repaints.
   A 12-sample trace of 1 s and start/end window captures were also taken
   to check that content did not change.
3. **Animation (`BENCH_ANIM=1`):** 60 ticks per second; 3 s settle,
   two 5 s CPU samples per app, and a continuous 12-sample trace of
   1 s. The animated capture verification was repeated (three captures
   ~1.06–1.07 s apart) to confirm both apps keep animating.
4. **Memory:** reads `/proc/<pid>/status`, `/proc/<pid>/smaps_rollup`,
   and `/proc/<pid>/statm` with the app animated in steady state (after 3 s
   settle + 5 s sample). `MiB = kB / 1024`. The full table uses run 1;
   variation from run 2 is documented. Idle memory (`BENCH_ANIM=0`) was also
   measured. PSS splits shared memory between processes and depends on how many
   processes share each page at that moment.
5. **CPU:** percent of **one core** computed from `/proc/<pid>/stat` ticks
   over the exact sample interval. Includes all process threads (render, driver,
   worker, runtime, etc.).
6. **Dedicated VRAM:** there is no per-process measurement on this integrated
   GPU; driver memory appearing in mapped buffers is included in
   RSS/PSS/RssFile, but dedicated VRAM cannot be isolated.

## Initialization

### Summary

| Metric | BamboUI | Rune | Ratio |
| --- | ---: | ---: | ---: |
| Spawn → X window visible (median) | 332.0 ms | 272.0 ms | Rune 0.82× |
| Range of 5 launches | 275.0–356.7 ms | 245.0–316.5 ms | — |
| First reported render (median) | 64.6 ms | 94.5 ms | Rune 1.46× |
| First render range | 38.7–69.1 ms | 85.1–121.2 ms | — |
| CPU to visible window (median) | 0.14 s | 0.13 s | 0.93× |
| CPU to visible range | 0.13–0.16 s | 0.12–0.14 s | — |

### Individual samples

| Run | BamboUI visible | BamboUI first render | BamboUI CPU | Rune visible | Rune first render | Rune CPU |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 275.0 ms | 38.7 ms | 0.13 s | 245.0 ms | 85.1 ms | 0.14 s |
| 2 | 308.4 ms | 46.0 ms | 0.15 s | 272.0 ms | 94.5 ms | 0.13 s |
| 3 | 332.0 ms | 64.6 ms | 0.14 s | 298.2 ms | 121.2 ms | 0.13 s |
| 4 | 356.7 ms | 68.4 ms | 0.16 s | 316.5 ms | 102.1 ms | 0.13 s |
| 5 | 332.0 ms | 69.1 ms | 0.13 s | 248.4 ms | 88.6 ms | 0.12 s |

In this scene and machine, Rune showed the visible window ~60.0 ms earlier at the
median (~0.82×; ranges overlap and BamboUI has one individual launch
of 275.0 ms), while CPU to visible was
0.13 s in Rune versus 0.14 s in BamboUI. BamboUI entered
first render ~29.9 ms earlier (~1.46×). Most of the remaining time to the
visible window is process/GLFW/X11/WM loading, not Vulkan initialization:
BamboUI's startup log marks ~132–176 ms total to first frame, with `device` ~31–44 ms and `pipelines` ~27–41 ms.

## CPU

| Mode | BamboUI | Rune |
| --- | ---: | ---: |
| Idle, 5 s sample (run 1) | **0.4% (0.02 s CPU)** | **0.0% (0.00 s CPU)** |
| Idle, 5 s sample (run 2) | **0.2% (0.01 s CPU)** | **0.0% (0.00 s CPU)** |
| Total CPU since launch while idle (run 1 / 2) | 0.17 s / 0.15 s | 0.12 s / 0.12 s |
| 60 Hz animation, 5 s sample (run 1) | **13.6% (0.68 s CPU)** | 26.6% (1.33 s CPU) |
| 60 Hz animation, 5 s sample (run 2) | **14.4% (0.72 s CPU)** | 28.8% (1.44 s CPU) |
| Total CPU since launch while animating (run 1 / 2) | 1.30 s / 1.32 s | 2.31 s / 2.48 s |
| Process threads (idle / animation) | **8 / 8** | 12 / 12 |

### Continuous 12 s trace at 60 Hz

Values as % of one core, one sample per second:

- **BamboUI:** `13.00, 14.00, 13.99, 13.99, 14.00, 14.00, 14.00, 14.00, 12.00, 14.00, 13.00, 14.00`
  → range 12.0–14.0%, median 14.0%.
- **Rune:** `31.00, 28.99, 28.99, 30.99, 30.99, 29.99, 30.95, 30.99, 29.99, 29.99, 31.99, 29.99`
  → range 29.0–32.0%, median 30.5%.

BamboUI consumed **~2.18× less CPU** than Rune in the trace
(median 14.0% vs 30.5%) and 13.6–14.4% versus 26.6–28.8% in the two
5 s samples. This is consistent with a Rune `view` that rebuilds all 25 cards and the full footer on every tick and a Rune layout/paint commit on every frame; BamboUI updates the 32 bars and two frame labels paint-only over an already-built tree and redraws the frame. Rune uses 12 threads versus BamboUI's 8.

At idle both stay at ~0%: in the 12-sample 1 s verification the
median was 0.0% in both; Rune had 0 positive sample(s) out of 12
(max 0.0%) and BamboUI 1 (max 1.0%). Captures at the
start and end of those 12 s were **byte-for-byte identical** in both apps,
confirming no periodic repaints in mode 0.

## Full RAM

All values are in **kB** and **MiB** (`kB / 1024`) for the animated app in
steady state (run 1). The ratio column is `Rune / BamboUI`.

### `/proc/<pid>/status`

| Metric | BamboUI | Rune | Ratio | What it measures |
| --- | ---: | ---: | ---: | --- |
| `VmPeak` | 735.7 MiB (753320 kB) | 1,072.2 MiB (1097948 kB) | 1.46× | Peak process virtual memory |
| `VmSize` | 723.1 MiB (740480 kB) | 1,014.6 MiB (1038988 kB) | 1.40× | Current virtual memory size |
| `VmLck` | 0 kB | 0 kB | — | Pages locked in RAM |
| `VmPin` | 0 kB | 0 kB | — | Pinned pages |
| `VmHWM` | 39.5 MiB (40432 kB) | 55.6 MiB (56944 kB) | 1.41× | Peak resident memory (high-water mark) |
| `VmRSS` | 39.5 MiB (40432 kB) | 55.6 MiB (56944 kB) | 1.41× | Current resident memory |
| `RssAnon` | 10.5 MiB (10744 kB) | 16.9 MiB (17264 kB) | 1.61× | Resident anonymous pages (heap/stack) |
| `RssFile` | 27.8 MiB (28428 kB) | 36.3 MiB (37136 kB) | 1.31× | Mapped file pages (code, libs, data) |
| `RssShmem` | 1.2 MiB (1260 kB) | 2.5 MiB (2544 kB) | 2.02× | Shared memory pages (shmem) |
| `VmData` | 90.7 MiB (92868 kB) | 89.2 MiB (91368 kB) | 0.98× | Data + heap + virtual stack segment |
| `VmStk` | 0.1 MiB (132 kB) | 0.3 MiB (352 kB) | 2.67× | Mapped stack |
| `VmExe` | 16 kB | 25356 kB | ≈1585× | Binary executable text segment |
| `VmLib` | 42.0 MiB (42988 kB) | 20.7 MiB (21232 kB) | 0.49× | Mapped shared library code |
| `VmPTE` | 0.3 MiB (316 kB) | 0.3 MiB (356 kB) | 1.13× | Page table entries |
| `VmSwap` | 0 kB | 0 kB | — | Swapped memory |
| `HugetlbPages` | 0 kB | 0 kB | — | hugetlbfs huge pages |

### `/proc/<pid>/smaps_rollup`

| Metric | BamboUI | Rune | Ratio | What it measures |
| --- | ---: | ---: | ---: | --- |
| `Rss` | 39.5 MiB (40432 kB) | 55.6 MiB (56944 kB) | 1.41× | Total resident |
| `Pss` | 26.8 MiB (27402 kB) | 45.3 MiB (46353 kB) | 1.69× | Proportional resident (shared real RAM) |
| `Pss_Dirty` | 10.7 MiB (10932 kB) | 17.2 MiB (17589 kB) | 1.61× | PSS of dirty pages |
| `Pss_Anon` | 10.5 MiB (10744 kB) | 16.9 MiB (17264 kB) | 1.61× | PSS of anonymous memory |
| `Pss_File` | 15.2 MiB (15610 kB) | 26.8 MiB (27399 kB) | 1.76× | PSS of file pages |
| `Pss_Shmem` | 1.0 MiB (1047 kB) | 1.6 MiB (1689 kB) | 1.61× | PSS of shared memory |
| `Shared_Clean` | 15604 kB | 12836 kB | 0.82× | Clean shared pages |
| `Shared_Dirty` | 108 kB | 452 kB | 4.19× | Dirty shared pages |
| `Private_Clean` | 13832 kB | 26260 kB | 1.90× | Clean private pages |
| `Private_Dirty` | 10888 kB | 17396 kB | 1.60× | Dirty private pages |
| `Referenced` | 39.5 MiB (40432 kB) | 55.6 MiB (56944 kB) | 1.41× | Pages referenced by the MMU |
| `Anonymous` | 10.5 MiB (10744 kB) | 16.9 MiB (17264 kB) | 1.61× | Resident anonymous memory |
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
| `size` | 723.1 MiB (740480 kB) | 1,014.6 MiB (1038988 kB) | 1.40× | Total virtual size |
| `resident` | 39.5 MiB (40432 kB) | 55.6 MiB (56952 kB) | 1.41× | Resident |
| `shared` | 29.0 MiB (29688 kB) | 38.8 MiB (39680 kB) | 1.34× | Shared |
| `text` | 0.0 MiB (16 kB) | 24.8 MiB (25356 kB) | ≈1585× | Executable text |
| `lib` | 0 kB | 0 kB | — | Libraries |
| `data` | 90.8 MiB (93000 kB) | 89.6 MiB (91720 kB) | 0.99× | Data + stack |
| `dt` | 0 kB | 0 kB | — | Dirty pages |

**Variation between the two animated runs:** in run 2, BamboUI moved `VmRSS` +16 kB, `Pss` +16 kB, `RssAnon` +16 kB, `Private_Dirty` +512 kB; Rune moved `VmRSS` -724 kB, `Pss` -744 kB, `RssAnon` -496 kB, `Private_Dirty` -488 kB. Memory is stable between runs.

### Idle memory

Measurement with `BENCH_ANIM=0` after 3 s settle:

| Metric | BamboUI | Rune |
| --- | ---: | ---: |
| `VmRSS` (run 1) | 35.7 MiB (36600 kB) | 48.2 MiB (49332 kB) |
| `Pss` (run 1) | 23.1 MiB (23692 kB) | 37.8 MiB (38703 kB) |
| `RssAnon` (run 1) | 6.9 MiB (7108 kB) | **10.5 MiB** |
| `Private_Dirty` (run 1) | 7.1 MiB (7256 kB) | **10.6 MiB** |
| Repeat `VmRSS` (run 2) | 35.8 MiB (36668 kB) | 47.9 MiB (49100 kB) |
| Repeat `Pss` (run 2) | 23.2 MiB (23710 kB) | 37.6 MiB (38469 kB) |
| Repeat `RssAnon` (run 2) | 6.9 MiB (7116 kB) | 9.4 MiB (9656 kB) |
| Repeat `Private_Dirty` (run 2) | 7.1 MiB (7264 kB) | **10.6 MiB** |
| Threads (idle) | 8 | 12 |

At idle Rune uses 1.35× BamboUI's `VmRSS` (48.2 vs 35.7 MiB), 1.63× the `Pss` (37.8 vs 23.1 MiB), and 1.33× the anonymous memory (9.3 vs 6.9 MiB).

### Disk size and other data

| Data | BamboUI | Rune |
| --- | ---: | ---: |
| App executable | 36.6 KB (0.0 MiB) | 35,554.8 KB (34.7 MiB) |
| Main library | `libbamboo.so` 28,288.2 KB (27.6 MiB) | Statically linked into the binary |
| App + main library | ~28,324.8 KB (27.7 MiB) | 35,554.8 KB (34.7 MiB) |
| Dynamic dependencies (`ldd`) | `libbamboo.so`, `libstdc++`, `libssl`, `libcrypto`, `libicuuc`, `libicudata`, `libc` | `libgcc_s`, `libm`, `libc` (Vulkan/GL se cargan desde `wgpu`) |
| Vulkan ICDs mapped at runtime | `libvulkan_intel.so`, `libvulkan_intel_hasvk.so` (~6 MiB RSS) | `libvulkan_intel.so`, `libvulkan_intel_hasvk.so` |
| Threads (`Threads`) | 8 idle, 8 animating | 12 |

Rune's binary in `target/release` is stripped (`strip = "symbols"`),
but it includes the project's default features (tooling/devtools/headless,
codecs, embedded fonts, etc.) and the full runtime. A lean build with
`default-features = false` would be smaller, but default
behavior was measured so as not to alter the reference app.

## Reading the results

- **Initialization:** Rune opened the window somewhat earlier (272.0 vs 332.0 ms) and consumed somewhat
  less CPU to visible (0.13 vs 0.14 s); BamboUI arrived earlier at first render
  (64.6 vs 94.5 ms) and consumed less CPU than Rune in the full benchmark
  startup (see table). By restricting the loader to the GPU's ICDs,
  BamboUI drastically cut RAM and startup time versus the previous
  run. Most of the remaining time to visible window is process/GLFW/X11/WM loading, not Vulkan initialization: BamboUI's startup log marks ~132–176 ms total to first frame, with `device` ~31–44 ms and `pipelines` ~27–41 ms.
- **Idle:** both apps are event-driven when animation is off;
  both stayed at ~0% CPU in the verification trace (Rune with
  0 positive sample(s) out of 12, max 0.0%; BamboUI with 1,
  max 1.0%). Captures 12 s apart were byte-for-byte identical in both
  cases: no periodic repaints.
- **60 Hz animation:** BamboUI consumed ~2.18× less CPU in the trace
  (median 14.0% vs 30.5%) and 13.6–14.4% versus 26.6–28.8% in the
  5 s samples. This is consistent with a Rune `view` that rebuilds all 25 cards and the full footer on every tick and a Rune layout/paint commit on every frame; BamboUI updates the 32 bars and two frame labels paint-only over an already-built tree and redraws the frame. Rune uses 12 threads versus BamboUI's 8.
- **RAM:** BamboUI uses **~1.41× less RSS** (39.5 vs 55.6 MiB),
  **~1.69× less PSS** (26.8 vs 45.3 MiB), **~1.61× less anonymous memory**
  (10.5 vs 16.9 MiB), and **~1.60× less `Private_Dirty`**
  (10.6 vs 17.0 MiB). The remaining difference is mostly in `RssFile` and `RssAnon` (see table): Rune does not carry `libbamboo.so` or `libicu`/`libssl`, but in exchange its static executable takes 24.8 MiB of `VmExe` versus BamboUI's 16 kB. In `RssShmem` Rune uses more than BamboUI (2.5 vs 1.2 MiB), a small fraction of the total.
- **Virtual memory:** BamboUI has less `VmSize` (723.1 vs 1,014.6 MiB,
  0.71×) and `VmPeak` (735.7 vs 1,072.2 MiB, 0.69×) because it does not map
  all ICDs and their dependencies. BamboUI has more virtual `VmData` (90.7 vs 89.2 MiB)
  and more `VmLib` (42.0 vs 20.7 MiB); Rune has `VmExe` of 24.8 MiB
  versus BamboUI's 16 kB. It is virtual memory, not resident.
- **Common points:** both ended with no swap, no hugepages, no locked/pinned pages,
  and 0 kB in KSM/LazyFree. `RssShmem` measures 1.2 MiB in
  BamboUI versus 2.5 MiB in Rune (`Pss_Shmem` 1.0 vs 1.6 MiB), a small fraction of the total.
- **Disk size:** BamboUI takes ~27.7 MiB versus Rune's 34.7 MiB (~25% more in Rune). Rune's binary includes tooling/headless/codecs due to its default features; no attempt was made to minimize its size.
- **Threads:** BamboUI uses 8 threads; Rune uses 12 (includes runtime, font/GPU/tooling workers). CPU percentage includes all of them.

## Limitations and honesty about the measurement

- **Warm cache:** data is warm start; Rune's first cold open
  after compiling took ~1.99 s in `FIRST_RENDER_US` due to
  Vulkan pipeline compilation/cache (then the cache is warm).
  BamboUI also uses shader/pipeline/disk cache. Tables use
  warm-cache runs.
- **Background load and shared PSS:** the desktop ran Xorg, Mutter, and
  background apps; `loadavg` was 2.01 at start and 2.25 at end (1/5/15 min: 2.01/2.69/2.85 → 2.25/2.52/2.77). No isolated environment or `taskset` was used. Do not
  compare absolute PSS across pages measured in different sessions; within
  this session the relative comparison is valid.
- **Vulkan ICD selection:** BamboUI's heuristic uses the DRM driver of
  cards with a `connected` connector. On hybrid laptops that can
  restrict Vulkan to the compositor GPU (usually integrated) even if the
  app requests `HighPerformance`; to force the dGPU the user can set
  `VK_DRIVER_FILES`/`VK_ICD_FILENAMES` or `BAMBOO_VULKAN_ICD`. If there are no
  connected connectors, the driver is unknown, or the manifest is missing,
  the full loader is used (previous behavior). The environment mutation
  duration is brief and serialized with a mutex, but it is a process
  variable restored after requesting the adapter.
- **Rune is pre-release:** branch `dev` was measured at commit `9c66617`
  (version 0.0.1; the project has not published a stable release yet and
  recommends pinning `dev` revs). Results can change between
  commits. Rune's **default** features and its release profile were used.
- **`CpuFirst::Off` in Rune:** by default Rune on Linux opens opaque windows
  with `CpuPainter` and hands over to GPU in the background. `CpuFirst::Off`
  was forced to measure the first frame and rendering directly on GPU
  against BamboUI; a default Rune might show the window even earlier, but
  with first frames painted on CPU.
- **Typography:** BamboUI uses embedded Inter with real weights. Rune also
  embeds Inter by default (Regular/Medium/SemiBold) and uses weights
  400/500/600/700; 700 resolves to the nearest variant. Rune's default line
  height is 1.25× the size, different from BamboUI's metrics. The scene
  matches in content, data, colors, layout, and formulas, but glyph rasterization is not
  pixel-identical.
- **Rune app implementation:** draws the scene with idiomatic
  `col/row/el/text` builders and rebuilds the whole tree on every `view`;
  it does not use `memo`/static subtree caching for cards. A Rune
  optimized with memoization or live-only updates could consume less
  CPU while animating; the complete reference app was measured, not the framework's theoretical minimum.
  BamboUI also rebuilds its view every tick.
- **Animation verification:** animated window captures were repeated
  (three per app, ~1.04–1.06 s apart) and both were checked to advance; the frame
  counter was not manually re-read in this run.
  Animation CPU figures are stable in both 5 s samples and
  in the 12 s trace.
- **Instantaneous memory and CPU:** figures are steady-state samples; two
  animated runs and two idle runs are included, with small variation (kB
  in RAM; tenths of a percentage point in animation CPU). Each card's `code`
  field is generated with the same xorshift32 but is not drawn. There is no
  user interaction or external content.
- **VRAM:** dedicated GPU memory per process was not measured; on this
  integrated Intel machine there is no `nvidia-smi`-style metric. Driver cost
  living in mapped buffers is inside RSS/PSS (and some of Rune's
  GPU allocations may not be reflected in those metrics).
- **Different renderers:** BamboUI and Rune have different painting models,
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

# Rune (repo oficial; commit medido 9c66617, rama dev, pre-release)
cd /home/julian/Documentos/Proyectos/rune
cargo build --release -p rune_random_bench
BENCH_ANIM=1 ./target/release/rune_random_bench
BENCH_ANIM=0 ./target/release/rune_random_bench
```

The Rune crate lives in `examples/random_bench/` inside the repo
`https://github.com/anomalyco/rune.git` (example crate added to the
workspace; does not touch Rune core). It uses `rust-toolchain.toml` (1.99.1), Rune's
default features, and sets `CpuFirst::Off` in
`examples/random_bench/src/main.rs` for direct GPU rendering. `RUNE_GPU_LOG=1`
shows the chosen Vulkan adapter. All figures (this run and the previous run
with the full loader) were measured locally with a benchmark harness not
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
- [Architecture: Renderer](../../../architecture/renderer.md) — BamboUI GPU pipeline.
- Rune repository: <https://github.com/anomalyco/rune>.
- Examples used: `examples/random_bench/` (BamboUI) and
  `examples/random_bench/` (Rune repo).
