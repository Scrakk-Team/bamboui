---
title: "Benchmarks"
group: guides
order: 160
summary: "Warm start medido con justicia: qué emite el core en el primer frame (BAMBOO_BENCH), cómo leer las fases, qué contadores explican la diferencia entre apps y por qué los absolutos dependen de la máquina."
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

> 🌐 [Read in English](../../en/guides/benchmarks.md)

# Benchmarks

## Qué es el warm start

- **Cold start**: primer lanzamiento del binario. Para un frío real hay que vaciar la caché de páginas del SO (echo 3 sobre /proc/sys/vm/drop_caches, necesita root). `tools/bench.py --drop-caches` lo intenta por ti.
- **Warm start**: lanzamientos posteriores del mismo binario. El ejecutable, la librería, las fuentes, los temas y los iconos ya están en la caché del kernel. Es el número que importa para «abrir la app otra vez» y el que se usa para comparar unos ejemplos con otros.
- **Hot start**: reconstrucción dentro del mismo proceso (hot reload) o reapertura de un overlay. No crea ventana ni GPU: se mide con los tests de recarga, no con este runner.
- **WGSL frente a SPIR-V**: dos rutas de inicialización de shaders. La primera compila Tint dentro del proceso; la segunda usa blobs generados en build.

## Selección de ICD Vulkan (Linux)

En Linux, Dawn crea la instancia Vulkan a través del loader del sistema. Por
defecto ese loader abre **todos** los ICD instalados —lavapipe/libLLVM, la
pila propietaria de NVIDIA, otros vendors— aunque la app acabe renderizando en
la GPU integrada, lo que suma decenas de MiB de RSS y decenas de ms al
arranque.

BamboUI limita automáticamente el loader a los manifiestos ICD que
corresponden al driver DRM de las tarjetas con un conector `connected` en
`/sys/class/drm` (`src/gpu/dawn/vulkan_icd.{hpp,cpp}`), fijando
`VK_DRIVER_FILES`/`VK_ICD_FILENAMES` solo durante la creación de la instancia
y la petición de adapter, y restaurando el entorno después. Si algo falla
(adapter no Vulkan, manifiesto ausente, driver desconocido, entorno sin
conectores) reintenta con el loader completo.

- Se respeta cualquier override estándar del usuario (`VK_DRIVER_FILES`,
  `VK_ICD_FILENAMES`, `VK_ADD_DRIVER_FILES`, `VK_LOADER_DRIVERS_SELECT`,
  `VK_LOADER_DRIVERS_DISABLE`, capas, etc.).
- `BAMBOO_VULKAN_ICD=0` desactiva la selección automática.
- `BAMBOO_VULKAN_ICD=/ruta/icd1.json[:/ruta/icd2.json]` fuerza una lista
  explícita de manifiestos.
- En portátiles híbridos la heurística sigue a la GPU del compositor; para
  forzar la dGPU usa `VK_DRIVER_FILES` o `BAMBOO_VULKAN_ICD`.

El core emite **una línea JSON** en el primer frame presentado si defines
`BAMBOO_BENCH=1`, y la añade al fichero `BAMBOO_BENCH_OUT`:

```json
{"event":"startup","total_ms":...,"build_ms":...,"gpu_ms":...,
 "device_ms":...,"pipelines_ms":...,"draw_ms":...,"cpu_ms":...,
 "nodes":800,"draw_calls":5,"rects":120,"glyphs":557,"images":91,
 "gpu_bytes_uploaded":515584,"gpu_textures":2,"gpu_buffers":5,
 "gpu_pipelines":4,"gpu_shader_modules":8,"peak_rss_kb":137312}
```

Cualquier herramienta puede consumirla; el runner incluido la enriquece con
CPU y RAM del proceso y, si existe `nvidia-smi`, con VRAM por PID. El
snapshot completo (`bench::Snapshot` en
`include/bamboo/core/bench.hpp`) incluye además el desglose de draw en
paint/upload/present y los contadores de texto y blur acumulados.

## Cómo ejecutar

```bash
cmake -S . -B build && cmake --build build -j8
python3 tools/bench.py --runs 5
```

También existe el target `cmake --build build --target bench`, que
ejecuta el runner con la configuración por defecto. Para la corrida justa
(frío + cálido, WGSL y SPIR-V, tests y un solo informe) está
`tools/fairbench.sh`: nunca cierra procesos, a propósito.

Opciones útiles:

```bash
python3 tools/bench.py --runs 3 --warmup 1 --apps bamboo_discord_example bamboo_text_example
python3 tools/bench.py --drop-caches --runs 1     # cold real (root)
BAMBOO_SPIRV=1 python3 tools/bench.py --runs 3    # todas las apps con SPIR-V
python3 tools/bench.py --load-target 1.0 --cooldown 2 --retries 3 --cpu 2
```

### Corridas contaminadas

Un arranque medido con carga alta no es comparable: el runner guarda load1 en
cada muestra, **descarta** las que superan --load-target (1.5 por defecto) y
las repite hasta --retries veces, con un enfriamiento de --cooldown segundos
entre lanzamientos. La columna de descartes del informe cuenta esas
repeticiones; la mediana solo usa muestras limpias. --cpu N fija afinidad con
taskset si quieres eliminar migraciones de núcleo.

Salida: `build/bench/results.json` (datos crudos + percentiles) y
`build/bench/report.md` (tabla de medianas).

## Microbench de layout

Para medir solo el motor de layout (sin ventana, GPU ni texto), el test binario
`tests/layout_bench.cpp` (target `bamboo_layout_bench`) ejecuta pasadas de
`layout::compute()` sobre un árbol determinista de 191 nodos contenedores con
flex, wrap y grid, variando el ancho para forzar measure+arrange, y cuenta
allocations de heap con `operator new` instrumentado:

```bash
cmake --build build --target bamboo_layout_bench
./build/bamboo_layout_bench 300
# layout_bench nodes=191 iterations=300 allocs_per_pass=... bytes_per_pass=... ms_per_pass=...
```

Referencia medida en esta máquina (misma sesión, build Release): antes de la
arena por pase (P2.1) daba `allocs_per_pass=1821.0`,
`bytes_per_pass=63915` y `~0.23 ms/pass`; después da `allocs_per_pass=0.0`,
`bytes_per_pass=0` y `~0.31–0.32 ms/pass` en este árbol de contenedores (las
pasadas ya no asignan heap en measure/arrange; el tiempo sube algo porque el
memo P1.1 incluye `avail_h` y re-mide casos que antes se reusaban a distinto
alto, un tradeoff aceptado a cambio de correctness en wrap/columnas). El coste
de tiempo se mide de nuevo en cada corrida y no es comparable entre máquinas.
Ver [Layout](layout.md#medir-el-motor).

### Microbench de animación de layout

`tests/layout_anim_bench.cpp` (target `bamboo_layout_anim_bench`) mide el
coste de un pase de animación de layout CSS (muestreo del canal `width` con
`sample_css_layout_layers` + `layout::relayout_dirty`) frente a un
`layout::compute()` completo y al camino sin nodos sucios, contando allocations
de heap:

```bash
cmake --build build --target bamboo_layout_anim_bench
./build/bamboo_layout_anim_bench 300
# layout_anim_bench nodes=5 iterations=300 anim_ms_per_pass=0.0035
#   allocs_per_pass=0.00 bytes_per_pass=0.0 full_layout_ms_per_pass=0.0012
#   noop_relayout_ms_per_pass=0.00005
```

En régimen (tras el warm-up) el muestreo de layout y el relayout incremental
del subárbol no asignan heap: `allocs_per_pass=0.00`. El camino sin capas CSS
con layout ni siquiera entra en `sample_css_layout_layers` (la comprobación
`css_layers_have_layout` es un recorrido de keyframes sin allocations). El
bench no incluye ventana ni GPU.

### Nota de rendimiento: visibilidad y texturas dinámicas

Tras la fase 2 se midió el coste en reposo con
`BAMBOO_DAMAGE_DEBUG=1 BAMBOO_RENDER_LOG=1`: antes cada frame de la galería
hacía repaint completo (`partial=0 full=0 ret=0x0`, ~30 fps, CPU ~13–20 %) por
los loops fuera de pantalla y porque una textura dinámica cualquier día
desactivaba `partial`. Ahora los nodos con animación paint-only fuera del
viewport/clip no se muestrean ni despiertan el host, las texturas dinámicas
sólo fuerzan frame completo si cambia su generación visible, y la galería
pausa/reanuda loops por visibilidad (pesados en hover/«Reproducir» a 30 Hz,
ligeros a 60 Hz). En reposo sobre «Todos» quedan 0 frames en 3 s y `[dmg]`
muestra `partial=1 ... ret=1320x900 valid=1`; con un loop visible la escena
retiene `partial=1` con daño de una tarjeta (~0.06 m²) y ~55 fps estables en
la máquina de prueba. Medí con la misma ventana y escena para comparar.

## Cómo leer las fases

| fase | qué mide | quién la paga |
| --- | --- | --- |
| glfw | glfwInit, ventana, captura de handles nativos | hilo UI |
| text | inicialización del texto, fuente por defecto, métricas | hilo UI |
| components | descarga de manifiestos y clips embebidos | hilo UI |
| build + layout | construcción del view, flex, shaping de texto | hilo UI |
| gpu | espera del hilo UI al worker | hilo UI |
| device / surface / pipelines | Dawn device, surface y pipelines | worker (solapado con build) |
| draw | primer paint, subidas de atlas y present | hilo UI |

`cpu_ms` es tiempo de procesador, no reloj: si cpu_ms se acerca a
total_ms, el arranque está limitado por CPU. Si total_ms crece pero cpu_ms no,
el cuello está en el driver/GPU o en la presentación.

## Métricas de trabajo (no tiempo)

- `nodes`: nodos del árbol del primer frame. Explica por qué un editor es más lento que una app plana: más nodos implican más shaping, más rects, más glifos.
- `draw_calls`: llamadas de dibujo del primer render pass.
- `rects / glyphs / images`: instancias enviadas al GPU.
- `gpu_bytes_uploaded`: píxeles nuevos subidos a los atlas. En el primer frame cada glifo y cada icono únicos se rasterizan y se suben una vez.
- `gpu_textures, gpu_buffers, gpu_pipelines, gpu_shader_modules`: objetos WebGPU creados durante el arranque.
- `peak_rss_kb`: pico de memoria residente hasta el primer frame.

## Bases medidas (históricas, de esta máquina)

La corrida archivada en el antiguo `docs/BENCHMARKS.md` se midió con
carga alta (load ≈ 8) y Vulkan software, así que **sus absolutos no son un
objetivo**: sirven para comparar apps y rutas entre sí en igualdad de
condiciones. Las lecturas estructurales que esa corrida dejó, y que siguen
valiendo como método:

- En aquella corrida, el binario layout_system construía ~800 nodos y sube ~0,5 MB de atlas; border_resize, ~9 nodos y ~0,1 MB. Ahí está la diferencia estructural entre un editor y una app plana.
- text sube ~19,8 MB al GPU: muchos glifos nuevos en el primer frame.
- SPIR-V no ganó en esa corrida (en discord las pipelines pasaron de ~98 ms a ~357 ms), por lo que el default sigue siendo WGSL y SPIR-V es opt-in.

Re-mide en tu máquina antes de citar un número en un informe.

## Actualizaciones retenidas por defecto (v4)

Desde `feat/paint-only-default`, `random_bench` y `deep_tree_bench` usan el
camino automático del motor: layout estable + bindings vivos
(`bind_text`/`bind_bounds`) sobre una `Signal<uint64_t>` de tick. El default
no llama a `set_paint_update`/`request_paint` ni necesita variables
`BENCH_PAINT_ONLY`. Para comparar contra el rebuild histórico queda
`BENCH_LEGACY_REBUILD=1`; para A/B del motor están `BAMBOO_PARTIAL=0`,
`BAMBOO_LAYOUT_REUSE=0` y `BAMBOO_LAYOUT_INCREMENTAL=0` (ver
[Actualizaciones retenidas y bindings](retained-updates.md)). La guía de
decisión entre los tres modos, con checklist de seguridad, está en
[Guía de decisión: default, bindings y paint-only manual](paint-only-guide.md).

### Tres categorías, siempre separadas

| Escena | BamboUI default automático (headline recomendado) | BamboUI paint-only manual estático (avanzado; requiere layout estático) | BamboUI legacy rebuild (control/fallback) |
| --- | ---: | ---: | ---: |
| Plana 25 tarjetas (`random_bench`, 276 nodos) | **14,0–14,2 % CPU** | 13,0–13,4 % (referencia histórica v2; 12,2 % en la corrida base de esta sesión) | 24,0 % |
| Árbol profundo layout estable (`deep_tree_bench`, 391 nodos) | **14,8–15,3 % CPU** (14,8–15,6 % en la corrida justa v4 con iced) | 13,6 % (referencia estática con paint-only manual) | 31,6 % |
| Árbol profundo dinámico v3 (`gap/grow` animados cada tick) | — (el default v4 mide layout estable; la v3 dinámica daba ~27,6–28,6 %) | — (no aplica: el paint-only manual exige layout estático) | 28–32 % (rebuild dinámico; v4 legacy 31,6 %) |

Lectura honesta:

- **Default automático** es el headline recomendado para toda app normal:
  misma carga visual que el manual estático, sin opt-in ni riesgo de layout
  obsoleto, ~1 punto porcentual por encima del manual histórico.
- **Paint-only manual estático** es un modo avanzado/legacy para hot paths ya
  perfilados con cajas fijas; no es el camino que usan los ejemplos actuales y
  requiere verificación con `BAMBOO_PAINT_AUDIT=1` y A/B. En la plana la
  referencia histórica v2 dio 13,0–13,4 % (12,2 % en la corrida base de esta
  sesión); en profundo estático 13,6 %.
- **Legacy rebuild** es el control/fallback de correctitud: reconstruye y hace
  layout en cada tick. En `deep_tree_bench`, `BENCH_LEGACY_REBUILD=1` también
  reactiva los gaps/pesos dinámicos de v3, así que su 31,6 % es la carga
  dinámica de control (no un solo-rebuild con escena estable). La comparativa
  contra iced y los detalles de escena están en
  [BamboUI vs iced — v4](../benchmarks/vs/iced/iced_04.md); las
  cifras v4 de default/legacy salen de la corrida local de benchmarks descrita
  en esa página, las del estático profundo manual de la medición base local
  histórica, y las de la plana manual de la página histórica v2
  [BamboUI vs iced (v2)](../benchmarks/vs/iced/iced_02.md). No se mezclan
  columnas de escenas distintas: el árbol dinámico v3 (gaps/pesos animados) es
  otra carga y se mide aparte (BamboUI ~28–32 % frente a iced ~12–13,8 %).

Las páginas v1/v2/v3 quedan como histórico sin modificar. El
resumen de los tres modos por escena está también en
[BamboUI v4: tres modos y escenas](../benchmarks/v4-modos.md).

> **Verificación final de la rama** (build actual, verificación local):
> `random_bench` default
> 13,4–13,8 % CPU (`BAMBOO_PARTIAL=0`: 14,4 %), legacy 23,0 %, idle 0,2 %;
> `deep_tree_bench` default 16,2–16,6 %, legacy 30,4 %, idle 0,0 %. La
> diferencia con la corrida v4 local (14,0–14,2 % y 14,8–15,3 %) es
> variación de carga de fondo en esta máquina; la comparación justa con iced
> en escena estable (misma sesión) está en
> [BamboUI vs iced — v4](../benchmarks/vs/iced/iced_04.md) y dio 15,6/14,8 %
> BamboUI frente a 13,6/12,4 % iced.

## Stress de efectos: effects_lab

`examples/effects_lab` es la app de estrés del renderer: usa todas las
familias de componentes y mantiene activos liquid glass, blur, vibrancy,
grain, border beam, sombras, animaciones y controles interactivos. No es un
benchmark de warm start (no usa `BAMBOO_BENCH`): su métrica es el ritmo
sostenido con `BAMBOO_FPS_LOG=1`:

```bash
BAMBOO_FPS_LOG=1 ./build/bamboo_effects_lab_example
# BAMBOO_VSYNC=0/1 y BAMBOO_LAB_W / BAMBOO_LAB_H para tamaño de ventana
```

En la máquina de referencia (Intel HD Graphics 2500, Vulkan Mesa, 1600×1000
lógicos) el pase de 15 muestras consecutivas de `[fps]` quedó en **60.0 fps
/ 16.67 ms** sin caídas, con blur y glass activos y la animación de fondo
actualizándose a 30 Hz mediante clips paint-only `paint_hz: 30`
(`animations/global/lab_drift*.json`) sin reconstruir el árbol por tick.
Los toggles de la UI permiten apagar efectos o la animación para comparar;
el objetivo de referencia es no sacrificar resolución ni kernels para
llegar a 60 fps.

## Nota de rendimiento: fase 2 CSS (pacing, runtime y renderer)

La fase 2 de animaciones CSS añadió filters/backdrop filters, clip-path,
gradientes extendidos y transforms 3D. Las mediciones de estrés en esta
máquina (i3-3240 / HD Graphics 2500, display `:1`, ventana 1320×900) mostraron
que el coste no estaba sólo en pintar efectos nuevos sino en el scheduling y
en el trabajo por nodo/frame. Tras el endurecimiento de esta rama:

| Escenario (galería, `BAMBOO_FRAME_LOG=1`) | Antes de la fase de pacing | Después |
| --- | ---: | ---: |
| Reposo «Todos», 3 s sin input | 0 frames (referencia) | **0 frames / 3 s**, ~1–2 % CPU |
| Pestaña `global` con loop ligero visible | 323 fps, 90 % CPU | **~59 fps, ~19 % CPU** |
| Clip `paint_hz: 30` (backdrop-filter) | 203 frames/3 s (67 fps) | **~27–30 actualizaciones/s** |
| «Reproducir» en `backdrop_filter_panel` | 271 fps, 87–98 % CPU, loop infinito | 1 pasada de ~1,8 s; al terminar sólo quedan los loops ligeros visibles (~57 fps, 25 % CPU) y 0 rebuilds |
| Hover de tarjeta pesada (`layout_height_tall`) | loop activo al hover sin pacing | **30 fps** (`paint_hz: 30`), ~9 % CPU |
| Scroll en `global` con 5 loops visibles | 28/143 frames full repaint, submit p90 19,6 ms, dt p90 37 ms | **0/85 full repaints**, dt med 16,66 / p90 16,84 ms, total p90 2,96 ms, submit p90 0,69 ms |
| Auto-play 5 s | ~70 rebuilds completos de 2170 nodos, 29 fps, 46 % CPU | **0 rebuilds** en 5 s de auto-play estable (113 frames, 16 % CPU; el toggle inicial sí reconstruye una vez) |
| Click checkbox/switch real | frame 32–46 ms | rebuild estructural/incremental ~6–8 ms (bajo carga de fondo variable) |
| `apply_css_layers_paint_only` + transform 2D | 46–65 allocs, 35–56 KB por nodo/frame | **0 allocs / 60 muestras** (test `perf_pacing`) |
| `Anim::tick()` + `sample()` paint-only | allocs por frame | **0 allocs / 60 frames** |

Cambios principales: deadlines propios (`Anim::due()`, `next_wake()`
combinado), cadencia base de 60 Hz y cuantización por `paint_hz`; comparación
por hash compacto del paint animado en vez de copiar `Style`/structs de
efectos; listas dispersas de nodos con motion/hover (no se recorre el árbol
completo por frame); runtime CSS paint-only con buffers fijos y transforms 2D
sin `std::vector`; `CssBasePaint` movido a un mapa lateral del host y
restauración selectiva por propiedades; snapshot/retenido con hashing sólo de
features activas, pool `pmr` para el mapa de paths, `string_view`/estamps en
vez de `unordered_map` por nodo para subtrees saltados, clustering de damage
en rejilla 8×8 sólo cuando hay >40 rects (sin colapsar todo a un rect que
dispare full repaint; umbral de área al 85 %) y fast-path de traslación de
scroll con loops dentro del contenido y overlays dañados. El fast-path tolera
descendientes animados/overlays fijos añadiéndolos como damage local en vez
de abortar a snapshot completo; con efectos presentes
(`frame_has_any_effect`) se desactiva la traslación y se usa el camino de daño
normal para no reprocesar píxeles ya filtrados (ver
[Efectos post-proceso](custom-effects.md)).

Tamaños medidos: `sizeof(Style)=2392 B` (1328 B en `fabe7de`) y
`sizeof(Node)=7160 B` (8176 B en `124b1db`, 4928 B en `fabe7de`). La captura
de paint CSS salió de `Node` (−1016 B), pero `Style` conserva los campos
extendidos embebidos para no romper la API pública de acceso directo; no se
alcanzó el objetivo de 1,3–1,6 KB / 5–5,5 KB. El pipeline de rects mantiene
sus 28 `vec4` por instancia (sin pipeline compacto separado).

A/B renderer con `bamboo_deep_tree_bench_example` (misma máquina; el worktree
temporal de `fabe7de` se eliminó al terminar). En la sesión de trabajo actual,
con el mismo ruido de fondo que el resto de mediciones:

| `deep_tree_bench` (391 nodos, 6 s) | `fabe7de` (worktree fresco) | Esta rama |
| --- | ---: | ---: |
| FPS (`BENCH_FPS`) | 53,5–59,7 | **53,9–59,8** |
| dt med / p99 | 16,73 / 54,06 ms | **16,72 / 19,45 ms** |
| `[render] snap` med / avg | 0,02 / 0,03 ms | **0,03 / 0,03 ms** |
| `[render] paint` med / avg | 0,31 / 0,40 ms | **0,39 / 0,47 ms** |
| `[render] total` med / avg | 0,85 / 1,50 ms | **0,92 / 1,18 ms** |
| `frame_cpu` med | 2,43 ms | **2,42 ms** |

Frente a las cifras del diagnóstico previo (`dtb_base`/`dtb_head`: fps 46–50
vs 38–39, snap 0,03 vs 0,04 ms, paint 0,39 vs 0,57 ms, total 1,12 vs 1,33 ms),
esta rama recupera el snap hasta el nivel base y el paint medido en 0,39 ms
(el mismo valor base del diagnóstico; ~100 % del delta antiguo), y baja el
total de 1,33 a 0,92 ms en mediana (recupera ~2/3 del delta frente a la base
fresca de 0,85 ms; el avg queda mejor que la base por menos picos). Queda un
residuo honesto de paint (~+0,08 ms med, +17 % avg frente a la base fresca)
por las instancias más grandes de 28 `vec4` y los chequeos de features
extendidas en el paint walk; no se implementó el pipeline compacto ni se
redujo `Style` a 1,3–1,6 KB.

## Verificación de la rama GPU / Canvas2D / Scene3D

Medición puntual de la rama `feat/gpu-shader-canvas-3d` en esta máquina
(Release, build `build/`, sesión con carga de fondo; los absolutos no son
comparables con las tablas v4 históricas, sirven para verificar que el camino
sin las features nuevas no cambia de orden y que los benches siguen pasando).
No se hizo un worktree A/B de la base en esta sesión, así que no se afirma una
mejora/regresión porcentual contra `51c8567`.

```text
./build/bamboo_layout_bench 300
layout_bench nodes=191 iterations=300 allocs_per_pass=0.0 bytes_per_pass=0 ms_per_pass=0.4474 total_ms=134.23

./build/bamboo_layout_anim_bench 300
layout_anim_bench nodes=5 iterations=300 anim_ms_per_pass=0.0054 allocs_per_pass=0.00 bytes_per_pass=0.0 full_layout_ms_per_pass=0.0011 noop_relayout_ms_per_pass=0.00003
```

`bamboo_deep_tree_bench_example` con `DISPLAY=:1 BENCH_FPS=1 BAMBOO_BENCH=1`
durante 6 s (escena de 391 nodos, 66 draw calls, 130 rects, 290 glifos; los
frames de animación usan el camino retenido por bindings):

| Corrida | `total_ms` arranque | `paint_ms` | `upload_ms` | FPS observados (`BENCH_FPS`) |
| --- | ---: | ---: | ---: | --- |
| default (parcial) | 380,47 | 3,98 | 48,73 | 27,6 · 41,8 · 41,8 · 39,8 (mediana ~39,8) |
| `BAMBOO_PARTIAL=0` | 272,58 | 2,54 | 31,67 | 35,5 · 40,4 · 41,0 · 42,0 (mediana ~40,4) |

El arranque incluye compilación perezosa de pipelines en la primera ventana
(las dos corridas son procesos nuevos); la diferencia entre ellas es ruido de
carga/compilación y no se usa como conclusión de rendimiento. `deep_tree_bench`
no contiene nodos `custom_paint`, efectos WGSL nuevos ni Canvas/Scene3D, y los
19 tests (13 previos + 6 nuevos) pasan con `ctest --test-dir build
--output-on-failure`.

## Siguientes pasos

- [Devtools](devtools.md) — inspeccionar el árbol que el benchmark midió.
- [Setup de desarrollo](../contributing/setup.md) — tests y targets disponibles.
- [BamboUI vs GPUI](../benchmarks/vs/gpui/gpui.md) — comparativa medida con apps idénticas: arranque, CPU y RAM completa.
- [BamboUI vs egui](../benchmarks/vs/egui/egui.md) — comparativa medida con apps idénticas: arranque, CPU en reposo y a 60 Hz, y RAM completa.
- [BamboUI vs iced](../benchmarks/vs/iced/iced.md) — comparativa medida con apps idénticas: arranque, CPU en reposo y a 60 Hz, y RAM completa (backend OpenGL documentado).
- [BamboUI vs Rune](../benchmarks/vs/rune/rune.md) — comparativa medida con apps idénticas: arranque, CPU en reposo y a 60 Hz, y RAM completa (pre-release, Vulkan).
