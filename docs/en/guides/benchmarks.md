---
title: "Benchmarks"
group: guides
order: 160
summary: "Warm start measured fairly: what the core emits on the first frame (BAMBOO_BENCH), how to read the phases, which counters explain differences between apps, and why absolute numbers depend on the machine."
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

> 🌐 [Leer en español](../../es/guides/benchmarks.md)

# Benchmarks

## What warm start is

- **Cold start**: first launch of the binary. For a real cold start, the OS page cache must be dropped (echo 3 over /proc/sys/vm/drop_caches, needs root). `tools/bench.py --drop-caches` tries it for you.
- **Warm start**: subsequent launches of the same binary. The executable, library, fonts, themes, and icons are already in the kernel cache. It is the number that matters for "open the app again" and the one used to compare examples with each other.
- **Hot start**: rebuild inside the same process (hot reload) or reopening an overlay. It creates no window or GPU: measured with reload tests, not this runner.
- **WGSL versus SPIR-V**: two shader initialization paths. The first compiles Tint in-process; the second uses blobs generated at build time.

## Vulkan ICD selection (Linux)

On Linux, Dawn creates the Vulkan instance through the system loader. By
default that loader opens **all** installed ICDs — lavapipe/libLLVM, the
NVIDIA proprietary stack, other vendors — even if the app ends up rendering on the
integrated GPU, which adds tens of MiB of RSS and tens of ms to
startup.

BamboUI automatically restricts the loader to ICD manifests that
correspond to the DRM driver of cards with a `connected` connector in
`/sys/class/drm` (`src/gpu/dawn/vulkan_icd.{hpp,cpp}`), setting
`VK_DRIVER_FILES`/`VK_ICD_FILENAMES` only during instance creation
and adapter request, and restoring the environment afterward. If anything fails
(non-Vulkan adapter, missing manifest, unknown driver, environment without
connectors) it retries with the full loader.

- Any standard user override is respected (`VK_DRIVER_FILES`,
  `VK_ICD_FILENAMES`, `VK_ADD_DRIVER_FILES`, `VK_LOADER_DRIVERS_SELECT`,
  `VK_LOADER_DRIVERS_DISABLE`, layers, etc.).
- `BAMBOO_VULKAN_ICD=0` disables automatic selection.
- `BAMBOO_VULKAN_ICD=/path/icd1.json[:/path/icd2.json]` forces an
  explicit manifest list.
- On hybrid laptops the heuristic follows the compositor GPU; to
  force the dGPU use `VK_DRIVER_FILES` or `BAMBOO_VULKAN_ICD`.

The core emits **one JSON line** on the first presented frame if you set
`BAMBOO_BENCH=1`, and appends it to `BAMBOO_BENCH_OUT`:

```json
{"event":"startup","total_ms":...,"build_ms":...,"gpu_ms":...,
 "device_ms":...,"pipelines_ms":...,"draw_ms":...,"cpu_ms":...,
 "nodes":800,"draw_calls":5,"rects":120,"glyphs":557,"images":91,
 "gpu_bytes_uploaded":515584,"gpu_textures":2,"gpu_buffers":5,
 "gpu_pipelines":4,"gpu_shader_modules":8,"peak_rss_kb":137312}
```

Any tool can consume it; the included runner enriches it with process
CPU and RAM and, if `nvidia-smi` exists, per-PID VRAM. The complete
snapshot (`bench::Snapshot` in
`include/bamboo/core/bench.hpp`) also includes the draw breakdown
into paint/upload/present and accumulated text and blur counters.

## How to run

```bash
cmake -S . -B build && cmake --build build -j8
python3 tools/bench.py --runs 5
```

There is also the `cmake --build build --target bench` target, which
runs the runner with default configuration. For a fair run
(cold + warm, WGSL and SPIR-V, tests, and one report) use
`tools/fairbench.sh`: it never closes processes, on purpose.

Useful options:

```bash
python3 tools/bench.py --runs 3 --warmup 1 --apps bamboo_discord_example bamboo_text_example
python3 tools/bench.py --drop-caches --runs 1     # cold real (root)
BAMBOO_SPIRV=1 python3 tools/bench.py --runs 3    # todas las apps con SPIR-V
python3 tools/bench.py --load-target 1.0 --cooldown 2 --retries 3 --cpu 2
```

### Contaminated runs

A startup measured under high load is not comparable: the runner stores load1 in
each sample, **discards** those above --load-target (1.5 by default), and
retries them up to --retries times, with a --cooldown seconds
between launches. The report's discarded column counts those
retries; the median only uses clean samples. --cpu N sets taskset affinity if you want
to eliminate core migrations.

Output: `build/bench/results.json` (raw data + percentiles) and
`build/bench/report.md` (median table).

## Layout microbench

To measure only the layout engine (no window, GPU, or text), the test binary
`tests/layout_bench.cpp` (target `bamboo_layout_bench`) runs `layout::compute()`
passes over a deterministic tree of 191 container nodes with flex, wrap,
and grid, varying width to force measure+arrange, and counts heap allocations
with instrumented `operator new`:

```bash
cmake --build build --target bamboo_layout_bench
./build/bamboo_layout_bench 300
# layout_bench nodes=191 iterations=300 allocs_per_pass=... bytes_per_pass=... ms_per_pass=...
```

Reference measured on this machine (same session, Release build): before the
per-pass arena (P2.1) it gave `allocs_per_pass=1821.0`,
`bytes_per_pass=63915`, and `~0.23 ms/pass`; after it gives `allocs_per_pass=0.0`,
`bytes_per_pass=0`, and `~0.31–0.32 ms/pass` on this container tree (passes no longer
allocate heap in measure/arrange; time rises slightly because the P1.1 memo includes `avail_h`
and re-measures cases previously reused at a different height, an accepted tradeoff
in exchange for correctness in wrap/columns). Time cost is measured again on each run and is not comparable
between machines. See [Layout](layout.md#measuring-the-engine).

### Layout animation microbench

`tests/layout_anim_bench.cpp` (target `bamboo_layout_anim_bench`) measures the
cost of one CSS layout animation pass (sampling the `width` channel with
`sample_css_layout_layers` + `layout::relayout_dirty`) versus a
full `layout::compute()` and the no-dirty-node path, counting heap
allocations:

```bash
cmake --build build --target bamboo_layout_anim_bench
./build/bamboo_layout_anim_bench 300
# layout_anim_bench nodes=5 iterations=300 anim_ms_per_pass=0.0035
#   allocs_per_pass=0.00 bytes_per_pass=0.0 full_layout_ms_per_pass=0.0012
#   noop_relayout_ms_per_pass=0.00005
```

In steady state (after warm-up) layout sampling and incremental subtree
relayout allocate no heap: `allocs_per_pass=0.00`. The path without CSS
layers with layout does not even enter `sample_css_layout_layers` (the
`css_layers_have_layout` check is an allocation-free keyframe walk). The
bench includes no window or GPU.

### Performance note: visibility and dynamic textures

After phase 2, idle cost was measured with
`BAMBOO_DAMAGE_DEBUG=1 BAMBOO_RENDER_LOG=1`: previously every gallery frame
did a full repaint (`partial=0 full=0 ret=0x0`, ~30 fps, CPU ~13–20%) because of
offscreen loops and because a dynamic texture on any given day disabled `partial`. Now
paint-only animated nodes outside the viewport/clip are not sampled and do not wake
the host, dynamic textures only force a full frame when their visible generation changes, and the gallery
pauses/resumes loops by visibility (heavy on hover/"Play" at 30 Hz,
light at 60 Hz). At rest on "All" there are 0 frames in 3 s and `[dmg]`
shows `partial=1 ... ret=1320x900 valid=1`; with a visible loop the scene
retains `partial=1` with damage of one card (~0.06 m²) and ~55 fps stable on
the test machine. Measure with the same window and scene to compare.

## How to read the phases

| phase | what it measures | who pays it |
| --- | --- | --- |
| glfw | glfwInit, window, native handle capture | UI thread |
| text | text initialization, default font, metrics | UI thread |
| components | loading embedded manifests and clips | UI thread |
| build + layout | view construction, flex, text shaping | UI thread |
| gpu | UI thread wait for worker | UI thread |
| device / surface / pipelines | Dawn device, surface, and pipelines | worker (overlapped with build) |
| draw | first paint, atlas uploads, and present | UI thread |

`cpu_ms` is processor time, not wall clock: if cpu_ms approaches
total_ms, startup is CPU-bound. If total_ms grows but cpu_ms does not,
the bottleneck is the driver/GPU or presentation.

## Work metrics (not time)

- `nodes`: first-frame tree nodes. Explains why an editor is slower than a flat app: more nodes mean more shaping, more rects, more glyphs.
- `draw_calls`: draw calls of the first render pass.
- `rects / glyphs / images`: instances sent to the GPU.
- `gpu_bytes_uploaded`: new pixels uploaded to atlases. On the first frame every unique glyph and icon is rasterized and uploaded once.
- `gpu_textures, gpu_buffers, gpu_pipelines, gpu_shader_modules`: WebGPU objects created during startup.
- `peak_rss_kb`: peak resident memory up to the first frame.

## Measured baselines (historical, from this machine)

The run archived in the old `docs/BENCHMARKS.md` was measured under
high load (load ≈ 8) and software Vulkan, so **its absolute numbers are not a
target**: they serve to compare apps and paths with each other under equal
conditions. The structural readings that run left, which remain valid as method:

- In that run, the layout_system binary built ~800 nodes and uploads ~0.5 MB of atlas; border_resize, ~9 nodes and ~0.1 MB. There is the structural difference between an editor and a flat app.
- text uploads ~19.8 MB to the GPU: many new glyphs on the first frame.
- SPIR-V did not win in that run (in discord pipelines went from ~98 ms to ~357 ms), so the default remains WGSL and SPIR-V is opt-in.

Re-measure on your machine before citing a number in a report.

## Retained updates by default (v4)

Since `feat/paint-only-default`, `random_bench` and `deep_tree_bench` use the
engine's automatic path: stable layout + live bindings
(`bind_text`/`bind_bounds`) over a tick `Signal<uint64_t>`. The default
does not call `set_paint_update`/`request_paint` nor need
`BENCH_PAINT_ONLY` variables. To compare against historical rebuild there is
`BENCH_LEGACY_REBUILD=1`; for engine A/B there are `BAMBOO_PARTIAL=0`,
`BAMBOO_LAYOUT_REUSE=0`, and `BAMBOO_LAYOUT_INCREMENTAL=0` (see
[Retained updates and bindings](retained-updates.md)). The decision guide
between the three modes, with safety checklist, is in
[Decision guide: default, bindings, and manual paint-only](paint-only-guide.md).

### Three categories, always separated

| Scene | BamboUI automatic default (recommended headline) | BamboUI static manual paint-only (advanced; requires static layout) | BamboUI legacy rebuild (control/fallback) |
| --- | ---: | ---: | ---: |
| Flat 25 cards (`random_bench`, 276 nodes) | **14.0–14.2% CPU** | 13.0–13.4% (historical v2 reference; 12.2% in this session's base run) | 24.0% |
| Deep tree stable layout (`deep_tree_bench`, 391 nodes) | **14.8–15.3% CPU** (14.8–15.6% in the v4 fair run with iced) | 13.6% (static reference with manual paint-only) | 31.6% |
| Deep tree dynamic v3 (`gap/grow` animated every tick) | — (v4 default measures stable layout; dynamic v3 gave ~27.6–28.6%) | — (does not apply: manual paint-only requires static layout) | 28–32% (dynamic rebuild; v4 legacy 31.6%) |

Honest reading:

- **Automatic default** is the recommended headline for every normal app:
  same visual load as static manual, without opt-in or risk of stale layout,
  ~1 percentage point above historical manual.
- **Static manual paint-only** is an advanced/legacy mode for already
  profiled hot paths with fixed boxes; it is not the path current examples use and
  requires verification with `BAMBOO_PAINT_AUDIT=1` and A/B. On flat, the
  historical v2 reference gave 13.0–13.4% (12.2% in this session's base run);
  on deep static, 13.6%.
- **Legacy rebuild** is the correctness control/fallback: rebuilds and runs
  layout every tick. In `deep_tree_bench`, `BENCH_LEGACY_REBUILD=1` also
  reactivates v3 dynamic gaps/weights, so its 31.6% is the dynamic control
  load (not a single rebuild with a stable scene). The comparison
  against iced and scene details are in
  [BamboUI vs iced — v4](../benchmarks/vs/iced/iced_04.md); the
  v4 default/legacy numbers come from the local v4 benchmark run described on
  that page, the deep static manual ones from the historical local baseline
  measurement, and the flat manual ones from the historical v2 page
  [BamboUI vs iced (v2)](../benchmarks/vs/iced/iced_02.md). Columns from different scenes are not mixed: the dynamic v3 tree (animated gaps/weights) is
  another load and is measured separately (BamboUI ~28–32% versus iced ~12–13.8%).

The v1/v2/v3 pages stay as unmodified history. The
summary of the three modes by scene is also in
[BamboUI v4: three modes and scenes](../benchmarks/v4-modos.md).

> **Final branch verification** (current build, local verification run):
> `random_bench` default
> 13.4–13.8% CPU (`BAMBOO_PARTIAL=0`: 14.4%), legacy 23.0%, idle 0.2%;
> `deep_tree_bench` default 16.2–16.6%, legacy 30.4%, idle 0.0%. The
> difference from the local v4 run (14.0–14.2% and 14.8–15.3%) is
> background load variation on this machine; the fair comparison with iced
> on a stable scene (same session) is in
> [BamboUI vs iced — v4](../benchmarks/vs/iced/iced_04.md) and gave 15.6/14.8%
> BamboUI versus 13.6/12.4% iced.

## Effect stress: effects_lab

`examples/effects_lab` is the renderer's stress app: it uses every component
family and keeps liquid glass, blur, vibrancy, grain, border beam, shadows,
animations, and interactive controls active. It is not a warm-start
benchmark (it does not use `BAMBOO_BENCH`): its metric is sustained cadence
with `BAMBOO_FPS_LOG=1`:

```bash
BAMBOO_FPS_LOG=1 ./build/bamboo_effects_lab_example
# BAMBOO_VSYNC=0/1 y BAMBOO_LAB_W / BAMBOO_LAB_H para tamaño de ventana
```

On the reference machine (Intel HD Graphics 2500, Mesa Vulkan, 1600×1000
logical) the pass of 15 consecutive `[fps]` samples stayed at **60.0 fps
/ 16.67 ms** with no drops, with blur and glass active and the background animation
updating at 30 Hz via paint-only clips `paint_hz: 30`
(`animations/global/lab_drift*.json`) without rebuilding the tree per tick.
UI toggles let you turn off effects or animation to compare;
the reference goal is not to sacrifice resolution or kernels to
reach 60 fps.

## Performance note: CSS phase 2 (pacing, runtime, and renderer)

CSS animation phase 2 added filters/backdrop filters, clip-path,
extended gradients, and 3D transforms. Stress measurements on this
machine (i3-3240 / HD Graphics 2500, display `:1`, 1320×900 window) showed
that cost was not only in painting new effects but in scheduling and
per-node/frame work. After this branch's hardening:

| Scenario (gallery, `BAMBOO_FRAME_LOG=1`) | Before the pacing phase | After |
| --- | ---: | ---: |
| Idle "All", 3 s without input | 0 frames (reference) | **0 frames / 3 s**, ~1–2% CPU |
| `global` tab with visible light loop | 323 fps, 90% CPU | **~59 fps, ~19% CPU** |
| `paint_hz: 30` clip (backdrop-filter) | 203 frames/3 s (67 fps) | **~27–30 updates/s** |
| "Play" on `backdrop_filter_panel` | 271 fps, 87–98% CPU, infinite loop | 1 pass of ~1.8 s; afterward only visible light loops remain (~57 fps, 25% CPU) and 0 rebuilds |
| Heavy card hover (`layout_height_tall`) | loop active on hover without pacing | **30 fps** (`paint_hz: 30`), ~9% CPU |
| Scroll in `global` with 5 visible loops | 28/143 full repaint frames, submit p90 19.6 ms, dt p90 37 ms | **0/85 full repaints**, dt med 16.66 / p90 16.84 ms, total p90 2.96 ms, submit p90 0.69 ms |
| 5 s auto-play | ~70 full rebuilds of 2170 nodes, 29 fps, 46% CPU | **0 rebuilds** in 5 s of stable auto-play (113 frames, 16% CPU; the initial toggle does rebuild once) |
| Real checkbox/switch click | frame 32–46 ms | structural/incremental rebuild ~6–8 ms (under variable background load) |
| `apply_css_layers_paint_only` + 2D transform | 46–65 allocs, 35–56 KB per node/frame | **0 allocs / 60 samples** (`perf_pacing` test) |
| `Anim::tick()` + paint-only `sample()` | allocs per frame | **0 allocs / 60 frames** |

Main changes: own deadlines (`Anim::due()`, combined `next_wake()`),
60 Hz base cadence and per-`paint_hz` quantization; compact hash comparison
of animated paint instead of copying `Style`/effect structs; sparse lists of
motion/hover nodes (no full tree walk per frame); paint-only CSS runtime with
fixed buffers and 2D transforms without `std::vector`; `CssBasePaint` moved to
a host side map and selective per-property restoration; snapshot/retained with
hashing only of active features, `pmr` pool for the path map, `string_view`/stamps instead
of per-node `unordered_map` for skipped subtrees, damage clustering
on an 8×8 grid only with >40 rects (without collapsing everything to one rect that
triggers full repaint; 85% area threshold), and scroll translation fast path
with loops inside content and damaged overlays. The fast path tolerates
animated descendants/fixed overlays by adding them as local damage instead
of aborting to full snapshot; with effects present
(`frame_has_any_effect`) translation is disabled and normal damage path
is used so as not to reprocess already filtered pixels (see
[Post-process effects](custom-effects.md)).

Measured sizes: `sizeof(Style)=2392 B` (1328 B at `fabe7de`) and
`sizeof(Node)=7160 B` (8176 B at `124b1db`, 4928 B at `fabe7de`). CSS paint
capture moved out of `Node` (−1016 B), but `Style` keeps extended fields
embedded so as not to break the public direct-access API; the
1.3–1.6 KB / 5–5.5 KB target was not reached. The rects pipeline keeps
its 28 `vec4` per instance (no separate compact pipeline).

Renderer A/B with `bamboo_deep_tree_bench_example` (same machine; the temporary
worktree of `fabe7de` was removed afterward). In the current work session,
with the same background noise as the rest of the measurements:

| `deep_tree_bench` (391 nodes, 6 s) | `fabe7de` (fresh worktree) | This branch |
| --- | ---: | ---: |
| FPS (`BENCH_FPS`) | 53.5–59.7 | **53.9–59.8** |
| dt med / p99 | 16.73 / 54.06 ms | **16.72 / 19.45 ms** |
| `[render] snap` med / avg | 0.02 / 0.03 ms | **0.03 / 0.03 ms** |
| `[render] paint` med / avg | 0.31 / 0.40 ms | **0.39 / 0.47 ms** |
| `[render] total` med / avg | 0.85 / 1.50 ms | **0.92 / 1.18 ms** |
| `frame_cpu` med | 2.43 ms | **2.42 ms** |

Compared with previous diagnosis numbers (`dtb_base`/`dtb_head`: fps 46–50
vs 38–39, snap 0.03 vs 0.04 ms, paint 0.39 vs 0.57 ms, total 1.12 vs 1.33 ms),
this branch recovers snap to base level and measured paint to 0.39 ms
(the same base value from diagnosis; ~100% of the old delta), and lowers
total from 1.33 to 0.92 ms median (recovers ~2/3 of the delta versus the fresh
base of 0.85 ms; avg is better than base due to fewer peaks). An honest
paint residual remains (~+0.08 ms med, +17% avg versus fresh base)
from the larger 28-`vec4` instances and extended feature checks in the
paint walk; the compact pipeline was not implemented nor was `Style`
reduced to 1.3–1.6 KB.

## GPU / Canvas2D / Scene3D branch verification

One-off measurement of branch `feat/gpu-shader-canvas-3d` on this machine
(Release, `build/` build, session with background load; absolutes are not
comparable with historical v4 tables, they verify that the path without
new features does not change order and benches still pass).
No A/B worktree of the base was done in this session, so no percentage
improvement/regression against `51c8567` is claimed.

```text
./build/bamboo_layout_bench 300
layout_bench nodes=191 iterations=300 allocs_per_pass=0.0 bytes_per_pass=0 ms_per_pass=0.4474 total_ms=134.23

./build/bamboo_layout_anim_bench 300
layout_anim_bench nodes=5 iterations=300 anim_ms_per_pass=0.0054 allocs_per_pass=0.00 bytes_per_pass=0.0 full_layout_ms_per_pass=0.0011 noop_relayout_ms_per_pass=0.00003
```

`bamboo_deep_tree_bench_example` with `DISPLAY=:1 BENCH_FPS=1 BAMBOO_BENCH=1`
for 6 s (391-node scene, 66 draw calls, 130 rects, 290 glyphs; animation
frames use the retained binding path):

| Run | Startup `total_ms` | `paint_ms` | `upload_ms` | Observed FPS (`BENCH_FPS`) |
| --- | ---: | ---: | ---: | --- |
| default (partial) | 380.47 | 3.98 | 48.73 | 27.6 · 41.8 · 41.8 · 39.8 (median ~39.8) |
| `BAMBOO_PARTIAL=0` | 272.58 | 2.54 | 31.67 | 35.5 · 40.4 · 41.0 · 42.0 (median ~40.4) |

Startup includes lazy pipeline compilation on the first window
(both runs are new processes); the difference between them is load/compilation
noise and is not used as a performance conclusion. `deep_tree_bench`
contains no `custom_paint` nodes, new WGSL effects, or Canvas/Scene3D, and the
19 tests (13 previous + 6 new) pass with `ctest --test-dir build
--output-on-failure`.

## Next steps

- [Devtools](devtools.md) — inspect the tree the benchmark measured.
- [Development setup](../contributing/setup.md) — available tests and targets.
- [BamboUI vs GPUI](../benchmarks/vs/gpui/gpui.md) — measured comparison with identical apps: startup, CPU, and full RAM.
- [BamboUI vs egui](../benchmarks/vs/egui/egui.md) — measured comparison with identical apps: startup, idle and 60 Hz CPU, and full RAM.
- [BamboUI vs iced](../benchmarks/vs/iced/iced.md) — measured comparison with identical apps: startup, idle and 60 Hz CPU, and full RAM (OpenGL backend documented).
- [BamboUI vs Rune](../benchmarks/vs/rune/rune.md) — measured comparison with identical apps: startup, idle and 60 Hz CPU, and full RAM (pre-release, Vulkan).
