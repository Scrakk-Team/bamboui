---
title: "BamboUI vs iced — árbol profundo (v4, layout estable y camino retenido automático)"
group: benchmarks
order: 32
summary: "Comparativa v4 justa de la misma carga visual: árbol profundo con layout estable y animación de textos/barras/pill (bindings retenidos por defecto en BamboUI; modo estático local BENCH_PAINT_ONLY=1 en iced). Incluye referencia aparte de paint-only manual estático y de layout dinámico v3, claramente etiquetadas."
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

> 🌐 [Read in English](../../../../en/benchmarks/vs/iced/iced_04.md)

# BamboUI vs iced — árbol profundo (v4)

Esta página corrige el alcance de la comparativa v4 anterior: **no se mezclan
cargas**. La comparación principal mide la **misma escena visual de layout
estable** (árbol profundo 383 nodos, 32 barras, 4 textos activos y pill de frame
animados a 60 Hz) con el camino por defecto de BamboUI (bindings retenidos
automáticos, sin `set_paint_update`/`request_paint`) frente a iced con su modo
local `BENCH_PAINT_ONLY=1` (que congela gaps/pesos: `static_layout`). El layout
dinámico v3 (`gap/grow` animados) y el paint-only manual estático quedan como
**referencias etiquetadas aparte**, nunca como columnas de la misma tabla.

> Fecha de la corrida: 19 de diciembre de 2026. Rama
> `feat/paint-only-default` (base `1a0a651`, cambios de docs/auditoría de esta
> sesión). Las mediciones de esta sesión cubren tanto la corrida de benchmark
> como la verificación (idle, capturas y FPS). Las páginas históricas
> v1/v2/v3 no se han tocado.

## Resumen ejecutivo (misma escena estable, misma sesión)

| Aspecto | BamboUI default automático | iced `BENCH_PAINT_ONLY=1` (escena estática) | Lectura |
| --- | ---: | ---: | --- |
| Spawn → ventana visible (mediana de 3 arranques) | **352,6 ms** (279,3–362,8) | 683,2 ms (681,1–805,5) | BamboUI ~1,9× más rápido |
| Primer render reportado (mediana) | **47,0 ms** (32,7–47,3) | 159,7 ms (155,3–211,9) | ~3,4× más rápido |
| CPU hasta ventana visible (mediana) | **0,13 s** | 0,47 s | ~3,6× menos |
| CPU animando 60 Hz (2 muestras de 5 s) | 15,6 % / 14,8 % | 13,6 % / 12,4 % | iced ~1,5–2,6 puntos menor en esta corrida |
| Traza 12 s a 60 Hz (mediana; rango) | 15,0 % (14,0–17,0) | 14,0 % (12,0–18,0) | Empate cercano con rangos solapados y carga de fondo ~2,6–3,8 |
| CPU en reposo (`BENCH_ANIM=0`) | 0,2 / 0,0 % (mediana 0,0) | 0,0 / 0,0 % (mediana 0,0) | Ambos event-driven |
| Capturas idle inicio/fin | idénticas (hash igual) | idénticas (hash igual) | Sin animación en reposo |
| RSS animada | **43,1 MiB** (44 100–44 224 kB) | 127,2 MiB (130 280–130 304 kB) | BamboUI ~2,9× menos |
| PSS animada | **30,0 MiB** (30 683–30 807 kB) | 79,6 MiB (81 505–81 525 kB) | BamboUI ~2,6× menos |
| RSS en reposo | **37,6 MiB** (37 620–37 648 kB) | 127,2 MiB (130 152–130 316 kB) | ~3,4× menos |
| Hilos (reposo / animación) | 8 / 8 | 12 / 11–12 | — |
| FPS sostenidos (`BENCH_FPS=1`, 6 s) | mediana 59,8 (mín. 58,6) | mediana 60,0 (mín. 60,0) | 60 Hz estables en ambos |

> Nota de comparación: la muestra de CPU animada de BamboUI fue 15,6 %/14,8 %
> y la traza 15,0 % (14,0–17,0); en iced estático 13,6 %/12,4 % y traza 14,0 %
> (12,0–18,0). En la sesión anterior v4 (con iced dinámico) las cifras fueron
> 16,0/14,8 % para BamboUI y 13,0/13,8 % para iced; la carga de fondo cambió
> (loadavg 2,65–3,84 al inicio en esta corrida). No mezclar filas de sesiones
> distintas.

## Qué cambió en BamboUI y qué hace cada modo

- **Default automático:** la app del benchmark declara bindings
  (`bind_text`/`bind_bounds`) sobre una `Signal<uint64_t>` de tick; no usa
  `Ui::set_paint_update`/`request_paint` ni variables `BENCH_PAINT_ONLY` en el
  código. En cada tick el `BindingEngine` actualiza 4 textos activos, 32
  anchos de barra y el pill de cabecera en sitio; el renderer recibe un
  `DamageHint` explícito y repinta solo el daño (`BAMBOO_PARTIAL` activo).
- **Sin lógica de benchmark en el core:** `src/` solo conoce bindings,
  clasificación paint/layout/structural/global, layout incremental en cajas
  fijas, daño explícito y el modo de update diagnóstico
  (`global`/`structural`/`layout-incremental`/`paint(bindings)`/`manual`)
  expuesto en devtools/inspector y `BAMBOO_DAMAGE_DEBUG`.
- **Escena estable:** gaps y pesos `grow` quedan fijos; el modo legacy
  `BENCH_LEGACY_REBUILD=1` restaura el rebuild dinámico de v3 (gaps/pesos
  animados y `request_repaint()` por tick) para A/B.
- **Auditoría:** el escape hatch manual `set_paint_update` conserva
  `BAMBOO_PAINT_AUDIT=1` para avisar de cambios de layout/estructura/geometría
  fuera de caja fija; no hace falta para el default.

## Escena y honestidad de la comparación

- **BamboUI v4** renderiza la jerarquía de 383 elementos (391 nodos con la
  raíz interna), mismos colores, textos, barras y datos deterministas semilla
  `0x5EED1234`.
- **iced** es el binario existente de v3 (commit `1778a675`, sin modificar su
  core) ejecutado con `BENCH_PAINT_ONLY=1`; en su ejemplo local ese flag solo
  activa `static_layout` (`layout_frame = 0`): mismas animaciones de textos,
  progreso y pill con gaps/pesos fijos. **Importante:** iced no tiene aquí una
  API de updates paint-only por bindings; sigue reconstruyendo su árbol de
  widgets y aplicando diff en cada tick. Por tanto es la misma **carga visual**
  bajo la implementación de cada motor, no el mismo trabajo interno.
- Un modo paint-only manual estático de BamboUI existió en la experimentación
  previa (`BENCH_PAINT_ONLY=1` en el ejemplo viejo); su referencia se conserva
  abajo como **histórico** (`13,6 %`), no se re-mide en esta corrida y no es la
  opción recomendada.
- El layout dinámico v3 es **otra carga** (cambian gaps y pesos cada tick): se
  mantiene como referencia separada y muestra que BamboUI todavía no iguala a
  iced en layout dinámico.

## Tres categorías de BamboUI en esta escena

| Categoría | Cifra | Fuente / nota |
| --- | ---: | --- |
| Default automático (headline recomendado) | **14,8–15,6 % CPU** (muestras animadas; traza mediana 15,0 %) | Corrida local de benchmark (esta sesión) |
| Paint-only manual estático (avanzado/legacy) | 13,6 % | Medición base estática profunda local (`deep_static_po`), histórica; no re-medida |
| Legacy rebuild (control/fallback) | 31,6 % | Corrida local v4 (`deep_legacy`); en el ejemplo actual reactiva también gaps/pesos dinámicos v3 |

## Referencia separada: árbol dinámico v3 (otra carga)

| Motor | CPU animando 60 Hz |
| --- | ---: |
| BamboUI rebuild dinámico (`BENCH_LEGACY_REBUILD=1`; v3 27,6–28,6 %, v4 legacy 31,6 %) | 28–32 % |
| iced dinámico por defecto (v3 13,0–13,6 %, v4 previo 13,0–13,8 %) | 12–13,8 % |

Con gaps/pesos animados cada tick BamboUI cae al rebuild/fallback y yet no
igualamos el coste de layout dinámico de iced; esa comparación no debe
presentarse como si fuera la escena estable. Las mediciones anteriores
permanecen en las páginas históricas v1/v2/v3 enlazadas abajo.

## Entorno de pruebas

| Componente | Detalle |
| --- | --- |
| CPU | Intel Core i3-3240 @ 3.40 GHz (4 hilos) |
| GPU | Intel HD Graphics 2500 (Ivy Bridge), Mesa Vulkan (Dawn) en BamboUI; OpenGL en iced |
| Sesión | X11 `DISPLAY=:1`, Mutter, 1920×1080 |
| Compilador | gcc 13.3.0, CMake Release (`-O3`); iced prebuilt `rustc 1.97.0` |
| Carga de fondo | loadavg inicio 2,65–3,84; fin 1,73–3,12; cifras absolutas de CPU varían con la carga |

## Reproducir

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

Las cifras de comparación justa y verificación se obtuvieron con un harness de
benchmark local (no incluido en este repositorio); los comandos de arriba
reproducen los escenarios individuales, mientras que la pasada de verificación
comprobó además CPU en reposo, capturas y FPS.

## Ver también

- [BamboUI v4: tres modos y escenas](../../v4-modos.md) — tabla resumen de las tres categorías.
- [BamboUI vs iced (v3)](iced_03.md) — histórica con rebuild/layout dinámico.
- [BamboUI vs iced (v2)](iced_02.md) y [v1](iced.md) — dashboard plano y paint-only histórico.
- [Guía de benchmarks](../../../guides/benchmarks.md) — fases, variables y categorías.
- [Actualizaciones retenidas y bindings](../../../guides/retained-updates.md) — arquitectura y API.
- [Guía de decisión: default, bindings y paint-only manual](../../../guides/paint-only-guide.md) — cuándo usar cada modo y checklist.
