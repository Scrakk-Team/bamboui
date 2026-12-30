---
title: "BamboUI v4: three modes and scenes (automatic default, manual paint-only, and legacy rebuild)"
group: benchmarks
order: 31
summary: "v4 summary of the three categories that must always be reported separately: automatic default (recommended headline), static manual paint-only (advanced escape hatch), and legacy rebuild (control/fallback). Per-scene numbers, what each measures, and which comparisons are valid."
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

> 🌐 [Leer en español](../../es/benchmarks/v4-modos.md)

# BamboUI v4: three modes and scenes

Since branch `feat/paint-only-default`, BamboUI's default path is
retained and automatic: live bindings over `Signal`/`State` +
paint/layout/structural/global classification + incremental layout in fixed
boxes + explicit damage. Legacy rebuild and the manual paint-only API
(`set_paint_update`/`request_paint`/`find`/`text_value`/`set_bounds`)
still exist, but they are no longer a requirement for a normal app. The decision
guide and safety checklist are in
[Decision guide: default, bindings, and manual paint-only](../guides/paint-only-guide.md).

## The three columns, always separate

| Scene | BamboUI automatic default (recommended headline) | BamboUI static manual paint-only (advanced; requires static layout) | BamboUI legacy rebuild (control/fallback) |
| --- | ---: | ---: | ---: |
| Flat 25 cards — `random_bench` (276 nodes) | **14.0–14.2% CPU** | 13.0–13.4% (v2 historical reference; 12.2% in this session's base run) | 24.0% |
| Deep tree stable layout — `deep_tree_bench` (391 nodes) | **14.8–15.3% CPU** (14.8–15.6% in the v4 fair run with iced) | 13.6% (static reference with manual paint-only) | 31.6% (the current example's legacy also reactivates dynamic gaps/weights; see note) |
| Deep tree dynamic v3 — `gap/grow` animated every tick | — (v4 default measures stable layout; dynamic v3 gave ~27.6–28.6%) | — (does not apply: manual mode requires static layout) | 28–32% (dynamic rebuild; v4 legacy 31.6%) |

Honest reading:

- **Automatic default** is the recommended headline. It does the same visual work
  as static manual paint-only without opt-in, without manual callbacks, and
  without risk of stale layout/hitboxes; it stays ~1 percentage point from
  historical manual on flat and in the same league as static manual on the deep
  tree (~15% versus 13.6%), far below rebuild (~24–32%).
- **Static manual paint-only** is an advanced escape hatch. It only makes
  sense on a profiled hot path with constant layout and fixed boxes; it is not
  the default option nor used by current examples. Before adopting it
  you must pass `BAMBOO_PAINT_AUDIT=1` and visual A/B.
- **Legacy rebuild** is the control and correctness fallback for layout/structure
  changes, backdrop effects, DPI/theme/fonts, scroll, focus, or any
  unclassifiable case. It rebuilds and lays out on every tick. In
  `random_bench` the visual scene is the same; in `deep_tree_bench`,
  `BENCH_LEGACY_REBUILD=1` also restores v3 dynamic layout
  (animated `gap/grow`), so its 31.6% belongs to that control load and matches
  the dynamic row, not a stable-scene rebuild.

## What scene each row measures

- **Flat 25 cards (`random_bench`)**: 276 nodes in a 5×5 grid, 32 bars, and
  frame texts. v4 default uses stable layout and bindings
  (`bind_text`/`bind_bounds`) over a `Signal<uint64_t>`; legacy restores
  per-tick rebuild.
- **Deep tree stable (`deep_tree_bench`)**: 391 nodes, depth 12,
  32 leaves, 4 active texts, 32 bars, and current-frame pill updated by
  bindings; fixed gaps/weights. Historical manual mode did the same visual work
  with `set_paint_update`/`set_bounds`/`text_value` over a static scene.
- **Deep tree dynamic v3**: every tick changes container gaps and `grow`
  weights 5↔6 in addition to bars/texts; it is another layout load. The comparison
  with iced in that scene is in
  [BamboUI vs iced (v3)](vs/iced/iced_03.md), and the fair stable-layout
  comparison with iced (with its local `BENCH_PAINT_ONLY=1` mode) plus the dynamic reference
  are in [BamboUI vs iced (v4)](vs/iced/iced_04.md).

## Raw data and sources

| Data | Source / page |
| --- | --- |
| Automatic default and legacy v4 (random and deep) | Local v4 benchmark run (this session) |
| Default v4 with `BAMBOO_PARTIAL=0` / idle | Same local v4 benchmark run (this session) |
| Deep static manual paint-only | Local deep static baseline measurement (`deep_static_po` key) |
| Flat manual paint-only (v2 historical) | [BamboUI vs iced (v2)](vs/iced/iced_02.md) and [egui v2](vs/egui/egui_02.md) |
| BamboUI dynamic v3 vs iced | [BamboUI vs iced (v3)](vs/iced/iced_03.md) |
| Final branch verification (random and deep default/legacy/idle) | Local final verification run (this session) |
| Fair comparison with iced (stable scene) and verify | Local fair comparison and verification run (this session); see [BamboUI vs iced (v4)](vs/iced/iced_04.md) |

The branch code's final verification run gave: `random_bench`
default 13.4–13.8% (full 14.4%), legacy 23.0%; `deep_tree_bench` default
16.2–16.6%, legacy 30.4%; idle 0.2/0.0%. Variation versus the figures
in the local v4 run is load noise; historical numbers are not changed.

Historical v1/v2/v3 pages have not been rewritten. Absolute
figures depend on the machine (Intel i3-3240, HD Graphics 2500, Mesa
Vulkan, X11) and background load; always compare in the same session.
