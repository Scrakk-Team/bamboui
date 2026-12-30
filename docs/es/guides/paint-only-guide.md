---
title: "Guía de decisión: default automático, bindings y paint-only manual"
group: guides
order: 46
summary: "Tres niveles explícitos para actualizar una app: default automático con bindings (recomendado), paint-only manual como escape hatch avanzado y rebuild legacy como camino de correctitud/fallback. Checklist de seguridad, cómo verificar con trazas y qué estadísticas son comparables."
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

> 🌐 [Read in English](../../en/guides/paint-only-guide.md)

# Guía de decisión: default automático, bindings y paint-only manual

La regla de oro de BamboUI es sencilla: **las apps normales usan el camino por
defecto**. Escribes tu estado en un `Signal` o en `Ui::state()` y adjuntas
bindings (`bind_text`, `bind_bg`, `bind_style`, `bind_bounds`, …) a los nodos
que lo muestran. El motor retenido decide solo si el cambio es pintura, layout
incremental o rebuild completo. No hay que elegir un modo ni llamar a
`request_paint()`.

La API manual de paint-only (`Ui::set_paint_update`, `Ui::request_paint`,
`Ui::find`, `Element::text_value`, `Element::set_bounds`) sigue existiendo
como **escape hatch avanzado y legacy**, no como requisito. El rebuild legacy
(`Ui::request_repaint`) sigue siendo el **camino de correctitud y fallback**.

## Los tres niveles

| Nivel | API principal | Para qué | Recomendación | Escena / coste de referencia |
| --- | --- | --- | --- | --- |
| **1. Default automático** | `Signal`/`Ui::state()` + `Element::bind_*`; `request_repaint()` si cambia la estructura o el layout | Toda app normal: labels, contadores, barras, listas, valores animados, pills, progreso | **Recomendado por defecto**. El motor clasifica paint/layout/estructural/global, reutiliza geometría y daño explícito. | Plana 25 tarjetas: ~14,0–14,2 % CPU. Árbol profundo layout estable: ~14,8–15,3 %. |
| **2. Paint-only manual** | `set_paint_update()` + `request_paint()` + `find()` + `text_value()` / `set_bounds()` | Escape hatch solo para un hot path ya perfilado, con layout estático/constante y caja fija | **Avanzado, nunca obligatorio**. Solo si medís una ganancia real; requiere auditoría (`BAMBOO_PAINT_AUDIT=1`) y A/B. | Plana: ~13,0–13,4 % (histórico v2). Árbol profundo estático: ~13,6 %. |
| **3. Legacy rebuild** | `request_repaint()` (o cualquier mutación no soportada que cae al rebuild) | Cambios de layout/estructura, efectos/backdrop, DPI/tema/fuentes, scroll, foco, casos no clasificables | **Camino de correctitud/fallback**. Puede ser el más caro; no es la opción por defecto para animar pintura. | Plana: ~24 %. Árbol profundo estable: ~31,6 %. Árbol profundo dinámico: ~28–32 % (v3/v4). |

Las cifras son de la corrida v4 en esta máquina y sesión; las mediciones y
el detalle de cada escena están en
[Benchmarks](benchmarks.md) y
[BamboUI vs iced (v4)](../benchmarks/vs/iced/iced_04.md). El modo manual de
la plana es la referencia histórica v2 (el ejemplo actual ya no lo necesita);
el estático profundo es la referencia de `deep_tree_bench` con paint-only
manual.

### Qué hace cada nivel

1. **Default automático.** Durante el build se registran bindings con sus
   fuentes (`Signal` o clave de `State`). Cuando una fuente cambia, el
   `BindingEngine` reevalúa el callback sobre el árbol retenido y difiere el
   estilo/texto; si solo cambió pintura genera un `DamageHint` explícito y el
   renderer repinta solo esos rects. Si el binding toca layout, el motor hace
   layout sin rebuild; si el rebuild cambió estructura, `RetainedScene` hace
   reconciliación keyed/incremental cuando cae dentro de una caja fija. No hay
   API manual que mantener.
2. **Paint-only manual.** Registra un callback `set_paint_update(fn)` que
   corre antes de pintar sobre el árbol ya colocado. Modificás nodos con
   `ui.find(key)`, `text_value()` y `set_bounds()`, y pedís el frame con
   `request_paint()` sin rebuild ni layout. El renderer re-mide el texto
   cambiado al pintar, pero **layout, hit-testing, foco, scroll y geometría de
   hijos no se actualizan**. Es responsabilidad del callback mantenerse dentro
   de una caja fija compatible: no toca campos de layout (tamaño, gap, padding,
   fuente…), no cambia la estructura, no cambia métricas de texto fuera de una
   caja restringida y no mueve geometría fuera de una caja fija.
3. **Legacy rebuild.** `request_repaint()` marca la vista para reconstruir el
   árbol y recalcular layout. Es lo correcto cuando cambia estructura, tamaño,
   DPI, tema, fuentes, efectos de backdrop, o cuando una mutación no encaja en
   la clasificación retenida. El motor también lo usa como fallback seguro
   ante dudas.

## Modos de update en devtools e inspector

El frame expone su modo de actualización (`UpdateMode` en
`include/bamboo/core/frame.hpp`) en el inspector textual, en la ventana de
devtools (campo `update` del mensaje `frame`) y en `BAMBOO_DAMAGE_DEBUG=1`:

| Modo | Significado |
| --- | --- |
| `global` | Rebuild con layout completo (viewport/DPI/fuentes/tema, o layout global). |
| `structural` | Rebuild con cambio estructural (nodos/claves/orden). |
| `layout-incremental` | Relayout retenido de raíces de caja fija, sin rebuild. |
| `paint(bindings)` | Camino por defecto de pintura retenida: bindings o frame paint-only sin rebuild. |
| `manual` | Frame pintado por el escape hatch `Ui::set_paint_update`. |

En la ventana de devtools aparece como `update=…` en la cabecera del canvas;
en el inspector textual usá `inspect_update_mode(frame)` o
`inspect_tree(frame, {.show_update_mode = true})`. El flag
`BAMBOO_REBUILD_TRACE=1` sigue mostrando además `mode=skip/incremental/full`
y `class=paint/layout/structural/global` para rebuilds.

## Checklist de seguridad del paint-only manual

Antes de usar el escape hatch manual, verificá TODOS estos puntos:

- [ ] **La caja es fija y compatible.** El nodo vive dentro de un ancestro con
      ancho y alto definidos e inmutables (o es una hoja fija con tamaño
      propio), y su nuevo rect queda dentro de esa caja. Nunca uses
      `set_bounds` sobre el root ni sobre un contenedor cuyos hijos no vas a
      mover.
- [ ] **No cambiás campos de layout.** Nada de `w/h`, `gap`, `padding`,
      `margin`, `font_size`, `font_family`, `letter_spacing`, `line_height`,
      `text_wrap`, `flex/grow/basis`, etc. Si necesitás cambiar el layout, usá
      un binding que lo clasifique o `request_repaint()`.
- [ ] **No cambiás la estructura.** No agregás, quitás ni reordenás hijos,
      claves ni padres dentro del callback.
- [ ] **El texto mantiene métricas seguras** (mismas líneas/alto medido, o un
      ancho restringido por `width` definido / columna stretch / block). Si el
      texto puede cambiar de líneas o de ancho intrínseco sin restricción,
      usá `bind_text()` (que hace layout solo) o `request_repaint()`.
- [ ] **No dependés de hitboxes, foco, scroll ni hijos movidos.** El
      callback no actualiza esas estructuras; si tu interacción las necesita,
      el camino es rebuild/bindings.
- [ ] **Las claves son estables** (`Element::key()`) y `find(key)` se resuelve
      en el frame retenido; un rebuild las reconstruye (y recrea el callback).
- [ ] **Verificás con auditoría y A/B** antes de quedarte con el modo manual:
      `BAMBOO_PAINT_AUDIT=1` no debe emitir avisos, y el resultado visual debe
      coincidir con el default/legacy (`BAMBOO_PARTIAL=0`,
      `BAMBOO_LAYOUT_REUSE=0`).

La auditoría `BAMBOO_PAINT_AUDIT=1` corre solo cuando el flag está activo, usa
las mismas firmas/clasificación retenidas y avisa por stderr si un callback
manual cambia campos de layout, estructura, métricas de texto fuera de caja
restringida o geometría fuera de una caja fija. No hardcodea claves ni escenas;
con el flag apagado no agrega trabajo al frame. Aun así, un aviso ausente no
convierte el paint-only manual en la opción recomendada.

## Cuándo NO usar paint-only manual

- Para cualquier app normal: el default con bindings ya hace paint-only
  automático y solo cuesta ~1 punto porcentual más que el manual en las
  escenas de referencia, sin riesgo de desincronizar layout/hitbox/scroll.
- Cuando cambian tamaños, fuentes, gaps, padding, texto multilínea, listas
  virtualizadas, scroll, foco, overlays o cualquier estructura de hijos.
- Con efectos de backdrop/blur/vibrancy/liquid glass: esos frames usan el
  snapshot clásico y redibujo completo seguro; el paint-only manual no los
  acelera y puede dejar el backdrop equivocado.
- Con clips de estado de `switch` / `checkbox` que se muestrean durante
  `build()`: mientras la animación esté activa piden rebuild (límite conocido;
  ver [Animaciones](animations.md)).
- Si no mediste antes/después en la misma sesión y carga: el escape hatch no
  es un requisito de arquitectura ni un objetivo en sí mismo.

## Verificación con trazas y A/B

| Variable | Qué muestra |
| --- | --- |
| `BAMBOO_REBUILD_TRACE=1` | Por rebuild: `mode=skip/incremental/full`, `class=paint/layout/structural/global`, raíces y dirty. |
| `BAMBOO_UPDATE_TRACE=1` | Tiempos de evaluación de bindings, resolución y daño por tick. |
| `BAMBOO_BINDING_TRACE=1` | Desglose por tipo (text/bounds/style) de la evaluación de bindings. |
| `BAMBOO_PAINT_AUDIT=1` | Avisos `[paint-audit]` si un callback manual viola las reglas paint-only. |
| `BAMBOO_DAMAGE_DEBUG=1` | Frame partial/full, rects de daño y `update=<modo>`. |
| `BAMBOO_PARTIAL=0` | Fuerza redraw completo directo (A/B de render parcial). |
| `BAMBOO_LAYOUT_INCREMENTAL=0` / `BAMBOO_LAYOUT_REUSE=0` | Desactiva relayout incremental / fuerza layout completo en cada rebuild (A/B de retención). |
| `BAMBOO_LAYOUT_DEBUG=0/1/2` | Aviso de overflow del motor (`1` residual tras shrink, `2` detalle; default `1` en debug y `0` en release). |
| `BAMBOO_DEVTOOLS=1` | Abre devtools y muestra `update=…` en cada snapshot; `BAMBOO_DEVTOOLS_LAYOUT_OVERLAY=1` o el botón `Recuadros` enciende el overlay de rects/overflow. |

**Qué estadísticas son comparables.** Compará siempre mismo binario, misma
escena, misma carga y mismas variables de entorno; no mezcles filas de
distintas escenas (layout estable vs `gap/grow` animados) ni columnas de
modos distintos sin etiquetarlas. La tabla de benchmarks separa siempre:
default automático (headline), paint-only manual estático (avanzado),
legacy rebuild (control/fallback). Para el A/B interno usá
`BENCH_LEGACY_REBUILD=1` sobre los ejemplos de benchmark; para el A/B del
motor usá `BAMBOO_PARTIAL=0` y `BAMBOO_LAYOUT_REUSE=0`.

## Siguientes pasos

- [Actualizaciones retenidas y bindings](retained-updates.md) — arquitectura,
  clasificación y API de bindings.
- [Benchmarks](benchmarks.md) — números de las tres categorías y escenas.
- [Devtools](devtools.md) — inspector, modo de update y protocolo.
- [Variables de entorno](../reference/environment-variables.md) — todas las
  trazas y flags de diagnóstico.
