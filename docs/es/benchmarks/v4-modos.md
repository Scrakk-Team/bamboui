---
title: "BamboUI v4: tres modos y escenas (default automático, paint-only manual y legacy rebuild)"
group: benchmarks
order: 31
summary: "Resumen v4 de las tres categorías que deben reportarse siempre separadas: default automático (headline recomendado), paint-only manual estático (escape hatch avanzado) y legacy rebuild (control/fallback). Cifras por escena, qué mide cada una y qué comparaciones son válidas."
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

> 🌐 [Read in English](../../en/benchmarks/v4-modos.md)

# BamboUI v4: tres modos y escenas

Desde la rama `feat/paint-only-default`, el camino por defecto de BamboUI es
retenido y automático: bindings vivos sobre `Signal`/`State` +
clasificación paint/layout/structural/global + layout incremental en cajas
fijas + daño explícito. El rebuild legacy y la API manual de paint-only
(`set_paint_update`/`request_paint`/`find`/`text_value`/`set_bounds`)
siguen existiendo, pero ya no son requisito de una app normal. La guía de
decisión y el checklist de seguridad están en
[Guía de decisión: default, bindings y paint-only manual](../guides/paint-only-guide.md).

## Las tres columnas, siempre separadas

| Escena | BamboUI default automático (headline recomendado) | BamboUI paint-only manual estático (avanzado; requiere layout estático) | BamboUI legacy rebuild (control/fallback) |
| --- | ---: | ---: | ---: |
| Plana 25 tarjetas — `random_bench` (276 nodos) | **14,0–14,2 % CPU** | 13,0–13,4 % (referencia histórica v2; 12,2 % en la corrida base de esta sesión) | 24,0 % |
| Árbol profundo layout estable — `deep_tree_bench` (391 nodos) | **14,8–15,3 % CPU** (14,8–15,6 % en la corrida justa v4 con iced) | 13,6 % (referencia estático con paint-only manual) | 31,6 % (el legacy del ejemplo actual reactiva además gaps/pesos dinámicos; ver nota) |
| Árbol profundo dinámico v3 — `gap/grow` animados cada tick | — (el default v4 mide layout estable; la v3 dinámica daba ~27,6–28,6 %) | — (no aplica: el modo manual exige layout estático) | 28–32 % (rebuild dinámico; v4 legacy 31,6 %) |

Lectura honesta:

- **Default automático** es el headline recomendado. Hace el mismo trabajo
  visual que el paint-only manual estático sin opt-in, sin callbacks manuales y
  sin riesgo de layout/hitboxes obsoletos; queda a ~1 punto porcentual del
  manual histórico en la plana y en la liga del manual estático en el árbol
  profundo (~15 % frente a 13,6 %), muy por debajo del rebuild (~24–32 %).
- **Paint-only manual estático** es un escape hatch avanzado. Solo tiene
  sentido en un hot path perfilado con layout constante y cajas fijas; no es
  la opción por defecto ni lo usan los ejemplos actuales. Antes de adoptarlo
  hay que pasar `BAMBOO_PAINT_AUDIT=1` y el A/B visual.
- **Legacy rebuild** es el control y el fallback de correctitud para cambios de
  layout/estructura, efectos de backdrop, DPI/tema/fuentes, scroll, foco o
  cualquier caso no clasificable. Reconstruye y hace layout en cada tick. En
  `random_bench` la escena visual es la misma; en `deep_tree_bench`,
  `BENCH_LEGACY_REBUILD=1` restaura también el layout dinámico v3
  (`gap/grow` animados), por lo que sus 31,6 % pertenecen a esa carga de
  control y coinciden con la fila dinámica, no con un rebuild de escena
  estable.

## Qué escena mide cada fila

- **Plana 25 tarjetas (`random_bench`)**: 276 nodos en grilla 5×5, 32 barras y
  textos de frame. El default v4 usa layout estable y bindings
  (`bind_text`/`bind_bounds`) sobre una `Signal<uint64_t>`; el legacy
  restaura el rebuild por tick.
- **Árbol profundo estable (`deep_tree_bench`)**: 391 nodos, profundidad 12,
  32 hojas, 4 textos activos, 32 barras y pill de frame actualizados por
  bindings; gaps/pesos fijos. El modo manual histórico hacía el mismo trabajo
  visual con `set_paint_update`/`set_bounds`/`text_value` sobre una escena
  estática.
- **Árbol profundo dinámico v3**: en cada tick cambian gaps de contenedores y
  pesos `grow` 5↔6 además de las barras/textos; es otra carga de layout. La
  comparación con iced en esa escena está en
  [BamboUI vs iced (v3)](vs/iced/iced_03.md), y la comparación justa de layout
  estable con iced (con su modo local `BENCH_PAINT_ONLY=1`) más la referencia
  dinámica están en [BamboUI vs iced (v4)](vs/iced/iced_04.md).

## Datos crudos y fuentes

| Dato | Fuente / página |
| --- | --- |
| Default automático y legacy v4 (random y deep) | Corrida local de benchmarks v4 (esta sesión) |
| Default v4 con `BAMBOO_PARTIAL=0` / idle | Misma corrida local de benchmarks v4 (esta sesión) |
| Paint-only manual estático profundo | Medición base estática profunda local (clave `deep_static_po`) |
| Paint-only manual plano (histórico v2) | [BamboUI vs iced (v2)](vs/iced/iced_02.md) y [egui v2](vs/egui/egui_02.md) |
| Dinámico v3 BamboUI vs iced | [BamboUI vs iced (v3)](vs/iced/iced_03.md) |
| Verificación final de la rama (random y deep default/legacy/idle) | Corrida local de verificación final (esta sesión) |
| Comparación justa con iced (escena estable) y verify | Comparación justa y verificación locales (esta sesión); ver [BamboUI vs iced (v4)](vs/iced/iced_04.md) |

La corrida de verificación final del código de la rama dio: `random_bench`
default 13,4–13,8 % (full 14,4 %), legacy 23,0 %; `deep_tree_bench` default
16,2–16,6 %, legacy 30,4 %; idle 0,2/0,0 %. La variación respecto de las cifras
de la corrida v4 local es ruido de carga; no se cambian los históricos.

Las páginas históricas v1/v2/v3 no se han reescrito. Las cifras
absolutas dependen de la máquina (Intel i3-3240, HD Graphics 2500, Mesa
Vulkan, X11) y de la carga de fondo; comparar siempre en la misma sesión.
