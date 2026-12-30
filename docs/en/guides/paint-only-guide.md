---
title: "Decision guide: automatic default, bindings, and manual paint-only"
group: guides
order: 46
summary: "Three explicit tiers for updating an app: automatic default with bindings (recommended), manual paint-only as an advanced escape hatch, and legacy rebuild as the correctness/fallback path. Safety checklist, how to verify with traces, and which statistics are comparable."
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

> 🌐 [Leer en español](../../es/guides/paint-only-guide.md)

# Decision guide: automatic default, bindings, and manual paint-only

BamboUI's golden rule is simple: **normal apps use the default path**. You
write your state into a `Signal` or `Ui::state()` and attach bindings
(`bind_text`, `bind_bg`, `bind_style`, `bind_bounds`, …) to the nodes that
show it. The retained engine decides by itself whether the change is paint,
incremental layout, or full rebuild. There is no mode to pick and no need to
call `request_paint()`.

The manual paint-only API (`Ui::set_paint_update`, `Ui::request_paint`,
`Ui::find`, `Element::text_value`, `Element::set_bounds`) still exists
as an **advanced and legacy escape hatch**, not as a requirement. Legacy rebuild
(`Ui::request_repaint`) remains the **correctness and fallback path**.

## The three tiers

| Tier | Main API | What for | Recommendation | Reference scene / cost |
| --- | --- | --- | --- | --- |
| **1. Automatic default** | `Signal`/`Ui::state()` + `Element::bind_*`; `request_repaint()` if structure or layout changes | Every normal app: labels, counters, bars, lists, animated values, pills, progress | **Recommended by default**. The engine classifies paint/layout/structural/global, reuses geometry, and creates explicit damage. | Flat 25 cards: ~14.0–14.2% CPU. Deep tree stable layout: ~14.8–15.3%. |
| **2. Manual paint-only** | `set_paint_update()` + `request_paint()` + `find()` + `text_value()` / `set_bounds()` | Escape hatch only for an already profiled hot path with static/constant layout and a fixed box | **Advanced, never required**. Only if you measure a real gain; requires audit (`BAMBOO_PAINT_AUDIT=1`) and A/B. | Flat: ~13.0–13.4% (v2 historical). Deep tree static: ~13.6%. |
| **3. Legacy rebuild** | `request_repaint()` (or any unsupported mutation falling back to rebuild) | Layout/structure changes, effects/backdrop, DPI/theme/fonts, scroll, focus, unclassifiable cases | **Correctness/fallback path**. It can be the most expensive; it is not the default option for animating paint. | Flat: ~24%. Deep tree stable: ~31.6%. Deep tree dynamic: ~28–32% (v3/v4). |

Numbers are from the v4 run on this machine and session; measurements and
details of each scene are in
[Benchmarks](benchmarks.md) and
[BamboUI vs iced (v4)](../benchmarks/vs/iced/iced_04.md). The flat manual mode
is the historical v2 reference (the current example no longer needs it);
deep static is the `deep_tree_bench` reference with manual paint-only.

### What each tier does

1. **Automatic default.** During build, bindings are registered with their
   sources (`Signal` or `State` key). When a source changes, the
   `BindingEngine` re-evaluates the callback over the retained tree and diffs
   style/text; if only paint changed, it generates an explicit `DamageHint` and the
   renderer repaints only those rects. If the binding touches layout, the engine runs
   layout without rebuild; if the rebuild changed structure, `RetainedScene` does
   keyed/incremental reconciliation when it falls inside a fixed box. There is no
   manual API to maintain.
2. **Manual paint-only.** Registers a `set_paint_update(fn)` callback that
   runs before painting over the already laid-out tree. You mutate nodes with
   `ui.find(key)`, `text_value()`, and `set_bounds()`, and request the frame with
   `request_paint()` without rebuild or layout. The renderer re-measures changed text
   while painting, but **layout, hit-testing, focus, scroll, and child geometry
   are not updated**. It is the callback's responsibility to stay inside a compatible fixed box:
   do not touch layout fields (size, gap, padding, font…), do not change structure,
   do not change text metrics outside a constrained box, and do not move geometry
   outside a fixed box.
3. **Legacy rebuild.** `request_repaint()` marks the view to rebuild the
   tree and recompute layout. It is the right thing when structure, size,
   DPI, theme, fonts, or backdrop effects change, or when a mutation does not fit
   retained classification. The engine also uses it as a safe fallback
   when in doubt.

## Update modes in devtools and inspector

The frame exposes its update mode (`UpdateMode` in
`include/bamboo/core/frame.hpp`) in the textual inspector, the devtools
window (`update` field of the `frame` message), and `BAMBOO_DAMAGE_DEBUG=1`:

| Mode | Meaning |
| --- | --- |
| `global` | Rebuild with full layout (viewport/DPI/fonts/theme, or global layout). |
| `structural` | Rebuild with structural change (nodes/keys/order). |
| `layout-incremental` | Retained relayout of fixed-box roots, without rebuild. |
| `paint(bindings)` | Default retained paint path: bindings or paint-only frame without rebuild. |
| `manual` | Frame painted by the `Ui::set_paint_update` escape hatch. |

In the devtools window it appears as `update=…` in the canvas header;
in the textual inspector use `inspect_update_mode(frame)` or
`inspect_tree(frame, {.show_update_mode = true})`. The
`BAMBOO_REBUILD_TRACE=1` flag still also shows `mode=skip/incremental/full`
and `class=paint/layout/structural/global` for rebuilds.

## Safety checklist for manual paint-only

Before using the manual escape hatch, verify ALL of these:

- [ ] **The box is fixed and compatible.** The node lives inside an ancestor with
      defined and immutable width and height (or is a fixed leaf with its own size),
      and its new rect stays inside that box. Never use
      `set_bounds` on the root or on a container whose children you are not going to
      move.
- [ ] **You do not change layout fields.** No `w/h`, `gap`, `padding`,
      `margin`, `font_size`, `font_family`, `letter_spacing`, `line_height`,
      `text_wrap`, `flex/grow/basis`, etc. If you need to change layout, use
      a binding that classifies it, or `request_repaint()`.
- [ ] **You do not change structure.** You do not add, remove, or reorder children,
      keys, or parents inside the callback.
- [ ] **Text keeps safe metrics** (same lines/measured height, or width constrained
      by a defined `width` / stretch column / block). If text can change lines or
      intrinsic width without constraint, use `bind_text()` (which runs layout alone) or
      `request_repaint()`.
- [ ] **You do not depend on moved hitboxes, focus, scroll, or children.** The
      callback does not update those structures; if your interaction needs them,
      the path is rebuild/bindings.
- [ ] **Keys are stable** (`Element::key()`) and `find(key)` resolves in the
      retained frame; a rebuild reconstructs them (and recreates the callback).
- [ ] **You verify with audit and A/B** before keeping manual mode:
      `BAMBOO_PAINT_AUDIT=1` must emit no warnings, and visual output must
      match default/legacy (`BAMBOO_PARTIAL=0`, `BAMBOO_LAYOUT_REUSE=0`).

The `BAMBOO_PAINT_AUDIT=1` audit runs only when the flag is active, uses
the same retained signatures/classification, and warns on stderr if a manual
callback changes layout fields, structure, text metrics outside a constrained box,
or geometry outside a fixed box. It does not hardcode keys or scenes;
with the flag off it adds no per-frame work. Even so, absence of a warning does not
make manual paint-only the recommended option.

## When NOT to use manual paint-only

- For any normal app: the default with bindings already does automatic
  paint-only and costs only ~1 percentage point more than manual in the
  reference scenes, with no risk of layout/hitbox/scroll desync.
- When sizes, fonts, gaps, padding, multiline text, virtualized lists,
  scroll, focus, overlays, or any child structure change.
- With backdrop/blur/vibrancy/liquid glass effects: those frames use the
  classic snapshot and safe full redraw; manual paint-only does not speed them up
  and can leave the wrong backdrop.
- With state clips of `switch` / `checkbox` sampled during
  `build()`: while the animation is active they request rebuild (known limit;
  see [Animations](animations.md)).
- If you did not measure before/after in the same session and load: the escape hatch
  is not an architecture requirement nor a goal in itself.

## Verification with traces and A/B

| Variable | What it shows |
| --- | --- |
| `BAMBOO_REBUILD_TRACE=1` | Per rebuild: `mode=skip/incremental/full`, `class=paint/layout/structural/global`, roots, and dirty. |
| `BAMBOO_UPDATE_TRACE=1` | Binding evaluation, resolution, and damage times per tick. |
| `BAMBOO_BINDING_TRACE=1` | Breakdown by type (text/bounds/style) of binding evaluation. |
| `BAMBOO_PAINT_AUDIT=1` | `[paint-audit]` warnings if a manual callback violates paint-only rules. |
| `BAMBOO_DAMAGE_DEBUG=1` | Partial/full frame, damage rects, and `update=<mode>`. |
| `BAMBOO_PARTIAL=0` | Forces full direct redraw (partial rendering A/B). |
| `BAMBOO_LAYOUT_INCREMENTAL=0` / `BAMBOO_LAYOUT_REUSE=0` | Disables incremental relayout / forces full layout on every rebuild (retention A/B). |
| `BAMBOO_LAYOUT_DEBUG=0/1/2` | Engine overflow warning (`1` residual after shrink, `2` detail; default `1` in debug and `0` in release). |
| `BAMBOO_DEVTOOLS=1` | Opens devtools and shows `update=…` in each snapshot; `BAMBOO_DEVTOOLS_LAYOUT_OVERLAY=1` or the `Recuadros` button turns on the rect/overflow overlay. |

**Which statistics are comparable.** Always compare the same binary, same
scene, same load, and same environment variables; do not mix rows from
different scenes (stable layout vs animated `gap/grow`) or columns from
different modes without labeling them. The benchmark table always separates:
automatic default (headline), static manual paint-only (advanced),
legacy rebuild (control/fallback). For internal A/B use
`BENCH_LEGACY_REBUILD=1` on the benchmark examples; for engine A/B use
`BAMBOO_PARTIAL=0` and `BAMBOO_LAYOUT_REUSE=0`.

## Next steps

- [Retained updates and bindings](retained-updates.md) — architecture,
  classification, and binding API.
- [Benchmarks](benchmarks.md) — numbers for the three categories and scenes.
- [Devtools](devtools.md) — inspector, update mode, and protocol.
- [Environment variables](../reference/environment-variables.md) — all
  traces and diagnostic flags.
