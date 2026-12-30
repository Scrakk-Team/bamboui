---
title: "BamboUI vs iced — deep tree (v4, stable layout and automatic retained path)"
group: benchmarks
order: 32
summary: "Fair v4 comparison of the same visual load: deep tree with stable layout and texts/bars/pill animation (retained bindings by default in BamboUI; local static mode BENCH_PAINT_ONLY=1 in iced). Includes separate reference for static manual paint-only and v3 dynamic layout, clearly labeled."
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

> 🌐 [Leer en español](../../../../es/benchmarks/vs/iced/iced_04.md)

# BamboUI vs iced — deep tree (v4)

This page corrects the scope of the previous v4 comparison: **loads are not
mixed**. The main comparison measures the **same visual scene with stable layout**
(deep tree 383 nodes, 32 bars, 4 active texts, and frame pill
animated at 60 Hz) with BamboUI's default path (automatic retained bindings,
without `set_paint_update`/`request_paint`) versus iced with its local
`BENCH_PAINT_ONLY=1` mode (which freezes gaps/weights: `static_layout`). Dynamic
v3 layout (animated `gap/grow`) and static manual paint-only remain as
**separately labeled references**, never as columns of the same table.

> Run date: December 19, 2026. Branch
> `feat/paint-only-default` (base `1a0a651`, docs/audit changes from this
> session). Measurements from this session cover both the benchmark run and
> the verification run (idle, captures, and FPS). The historical v1/v2/v3
> pages have not been touched.

## Executive summary (same stable scene, same session)

| Aspect | BamboUI automatic default | iced `BENCH_PAINT_ONLY=1` (static scene) | Reading |
| --- | ---: | ---: | --- |
| Spawn → visible window (median of 3 launches) | **352.6 ms** (279.3–362.8) | 683.2 ms (681.1–805.5) | BamboUI ~1.9× faster |
| First reported render (median) | **47.0 ms** (32.7–47.3) | 159.7 ms (155.3–211.9) | ~3.4× faster |
| CPU to visible window (median) | **0.13 s** | 0.47 s | ~3.6× less |
| CPU animating 60 Hz (2 samples of 5 s) | 15.6% / 14.8% | 13.6% / 12.4% | iced ~1.5–2.6 points lower in this run |
| 12 s trace at 60 Hz (median; range) | 15.0% (14.0–17.0) | 14.0% (12.0–18.0) | Close tie with overlapping ranges and background load ~2.6–3.8 |
| Idle CPU (`BENCH_ANIM=0`) | 0.2 / 0.0% (median 0.0) | 0.0 / 0.0% (median 0.0) | Both event-driven |
| Start/end idle captures | identical (same hash) | identical (same hash) | No idle animation |
| Animated RSS | **43.1 MiB** (44,100–44,224 kB) | 127.2 MiB (130,280–130,304 kB) | BamboUI ~2.9× less |
| Animated PSS | **30.0 MiB** (30,683–30,807 kB) | 79.6 MiB (81,505–81,525 kB) | BamboUI ~2.6× less |
| Idle RSS | **37.6 MiB** (37,620–37,648 kB) | 127.2 MiB (130,152–130,316 kB) | ~3.4× less |
| Threads (idle / animation) | 8 / 8 | 12 / 11–12 | — |
| Sustained FPS (`BENCH_FPS=1`, 6 s) | median 59.8 (min 58.6) | median 60.0 (min 60.0) | Stable 60 Hz in both |

> Comparison note: BamboUI's animated CPU sample was 15.6%/14.8%
> and trace 15.0% (14.0–17.0); in static iced 13.6%/12.4% and trace 14.0%
> (12.0–18.0). In the previous v4 session (with dynamic iced) figures were
> 16.0/14.8% for BamboUI and 13.0/13.8% for iced; background load changed
> (loadavg 2.65–3.84 at start in this run). Do not mix rows from
> different sessions.

## What changed in BamboUI and what each mode does

- **Automatic default:** the benchmark app declares bindings
  (`bind_text`/`bind_bounds`) over a tick `Signal<uint64_t>`; it does not use
  `Ui::set_paint_update`/`request_paint` nor `BENCH_PAINT_ONLY` variables in
  code. On each tick the `BindingEngine` updates 4 active texts, 32
  bar widths, and the header pill in place; the renderer receives an
  explicit `DamageHint` and repaints only damage (`BAMBOO_PARTIAL` active).
- **No benchmark logic in the core:** `src/` only knows bindings,
  paint/layout/structural/global classification, incremental layout in fixed
  boxes, explicit damage, and the diagnostic update mode
  (`global`/`structural`/`layout-incremental`/`paint(bindings)`/`manual`)
  exposed in devtools/inspector and `BAMBOO_DAMAGE_DEBUG`.
- **Stable scene:** gaps and `grow` weights stay fixed; legacy mode
  `BENCH_LEGACY_REBUILD=1` restores v3 dynamic rebuild (animated gaps/weights
  and per-tick `request_repaint()`) for A/B.
- **Audit:** manual escape hatch `set_paint_update` keeps
  `BAMBOO_PAINT_AUDIT=1` to warn about layout/structure/geometry changes
  outside a fixed box; it is not needed for the default.

## Scene and honesty of the comparison

- **BamboUI v4** renders the 383-element hierarchy (391 nodes with the
  internal root), same colors, texts, bars, and deterministic data seed
  `0x5EED1234`.
- **iced** is the existing v3 binary (commit `1778a675`, core unmodified)
  run with `BENCH_PAINT_ONLY=1`; in its local example that flag only
  enables `static_layout` (`layout_frame = 0`): same text, progress, and pill
  animations with fixed gaps/weights. **Important:** iced has no
  paint-only update API via bindings here; it keeps rebuilding its widget tree
  and diffing on every tick. It is therefore the same **visual load**
  under each engine's implementation, not the same internal work.
- A static manual paint-only mode of BamboUI existed in earlier
  experimentation (`BENCH_PAINT_ONLY=1` in the old example); its reference is kept
  below as **historical** (`13.6%`), not re-measured in this run and not the
  recommended option.
- Dynamic v3 layout is **another load** (gaps and weights change every tick): it
  remains a separate reference and shows that BamboUI still does not match
  iced in dynamic layout.

## Three BamboUI categories in this scene

| Category | Figure | Source / note |
| --- | ---: | --- |
| Automatic default (recommended headline) | **14.8–15.6% CPU** (animated samples; median trace 15.0%) | Local benchmark run (this session) |
| Static manual paint-only (advanced/legacy) | 13.6% | Local deep static baseline measurement (`deep_static_po`), historical; not re-measured |
| Legacy rebuild (control/fallback) | 31.6% | Local v4 benchmark run (`deep_legacy`); in the current example it also reactivates v3 dynamic gaps/weights |

## Separate reference: dynamic tree v3 (another load)

| Engine | CPU animating 60 Hz |
| --- | ---: |
| BamboUI dynamic rebuild (`BENCH_LEGACY_REBUILD=1`; v3 27.6–28.6%, v4 legacy 31.6%) | 28–32% |
| iced dynamic default (v3 13.0–13.6%, previous v4 13.0–13.8%) | 12–13.8% |

With gaps/weights animated every tick BamboUI falls back to rebuild/fallback and we still do not
match iced's dynamic layout cost; that comparison must not be
presented as the stable scene. Earlier measurements remain in the historical
v1/v2/v3 pages linked below.

## Test environment

| Component | Detail |
| --- | --- |
| CPU | Intel Core i3-3240 @ 3.40 GHz (4 threads) |
| GPU | Intel HD Graphics 2500 (Ivy Bridge), Mesa Vulkan (Dawn) in BamboUI; OpenGL in iced |
| Session | X11 `DISPLAY=:1`, Mutter, 1920×1080 |
| Compiler | gcc 13.3.0, CMake Release (`-O3`); prebuilt iced `rustc 1.97.0` |
| Background load | loadavg start 2.65–3.84; end 1.73–3.12; absolute CPU figures vary with load |

## Reproduce

```bash
cd /home/julian/Documentos/Proyectos/BamboUI
cmake --build build --target bamboo_deep_tree_bench_example bamboo_random_bench_example -j"$(nproc)"

# Default automático (bindings retenidos, sin opt-in manual)
BENCH_ANIM=1 BENCH_FPS=1 ./build/bamboo_deep_tree_bench_example
BENCH_ANIM=1 ./build/bamboo_random_bench_example

# A/B legacy rebuild dinámico (v3)
BENCH_ANIM=1 BENCH_LEGACY_REBUILD=1 ./build/bamboo_deep_tree_bench_example
BENCH_ANIM=1 BENCH_LEGACY_REBUILD=1 ./build/bamboo_random_bench_example

# Verificación del camino retenido
BAMBOO_REBUILD_TRACE=1 BENCH_ANIM=1 ./build/bamboo_deep_tree_bench_example
BAMBOO_UPDATE_TRACE=1 BENCH_ANIM=1 ./build/bamboo_deep_tree_bench_example
BAMBOO_PARTIAL=0 BENCH_ANIM=1 ./build/bamboo_deep_tree_bench_example
```

The fair comparison and verification figures were collected with a local
benchmark harness (not committed to this repository); the commands above
reproduce the individual benchmark scenarios, while the verification pass also
checked idle CPU, captures, and FPS.

## See also

- [BamboUI v4: three modes and scenes](../../v4-modos.md) — summary table of the three categories.
- [BamboUI vs iced (v3)](iced_03.md) — historical with dynamic rebuild/layout.
- [BamboUI vs iced (v2)](iced_02.md) and [v1](iced.md) — flat dashboard and historical paint-only.
- [Benchmark guide](../../../guides/benchmarks.md) — phases, variables, and categories.
- [Retained updates and bindings](../../../guides/retained-updates.md) — architecture and API.
- [Decision guide: default, bindings, and manual paint-only](../../../guides/paint-only-guide.md) — when to use each mode and checklist.
