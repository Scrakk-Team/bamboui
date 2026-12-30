---
title: "BamboUI vs Rune — árbol profundo"
group: benchmarks
order: 41
summary: "Comparativa medida con dos apps idénticas de árbol profundo (árbol recursivo de 12 niveles y 383 elementos, layout dinámico por tick a 60 Hz): inicialización, CPU en reposo/animación, FPS reales, RSS/PSS y desglose completo de RAM en Linux X11."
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

> 🌐 [Read in English](../../../../en/benchmarks/vs/rune/rune_03.md)

# BamboUI vs Rune — árbol profundo

Comparación real entre **BamboUI** (C++20, Dawn/WebGPU sobre Vulkan) y **Rune**
corriendo **la misma app de árbol profundo** en la misma máquina y sesión X11.
Esta página es la continuación v3 de [BamboUI vs Rune](rune.md): en lugar
del dashboard plano de 25 tarjetas, mide un árbol flex recursivo de
**profundidad 12** con **255 contenedores internos** y **32 hojas animadas**
(**383 elementos de árbol**), con gaps, pesos flex, textos y barras de progreso
que cambian en cada tick a 60 Hz y fuerzan rebuild/layout real.

> Fecha de la corrida: 19 de diciembre de 2026. Las cifras son relativas a
> este entorno concreto; no deben extrapolarse como valores universales.
> Las mediciones se tomaron localmente en esta sesión con un harness de benchmark.

## Resumen ejecutivo

| Aspecto | Ganador | Magnitud observada |
| --- | --- | --- |
| Tiempo hasta ventana visible | **Rune** | 299,1 ms vs 283,1 ms (BamboUI usa 1,06×) |
| Tiempo hasta primer render | **BamboUI** | 45,3 ms vs 84,2 ms (Rune/BamboUI = 1,86×) |
| CPU de inicialización hasta visible | **Rune** | 0,13 s vs 0,12 s (Rune/BamboUI = 0,92×) |
| CPU en reposo (verificación) | Empate | 0,0 % vs 0,0 % (medianas de 12 muestras; ambos casi nulos) |
| CPU animando a 60 Hz (traza) | **BamboUI** | 29,0 % vs 76,0 % (traza 12 s; ratio 2,62×) |
| FPS animando (verificación) | Empate | 59,7 fps vs 59,1 fps (mediana de muestras en régimen) |
| RAM residente (RSS, animada) | **Rune** | 53,6 MiB vs 48,7 MiB (Rune usa 0,91× el RSS de BamboUI) |
| RAM real compartida (PSS, animada) | **Rune** | 44,9 MiB vs 41,4 MiB (Rune usa 0,92× el PSS de BamboUI) |
| RAM anónima / privada sucia | **Rune** | 25,1 vs 10,4 MiB anónima (0,41×); 25,4 vs 10,6 MiB sucia privada (0,42×) |
| Memoria virtual total (`VmSize`) | **BamboUI** | 737,9 vs 944,5 MiB (Rune usa 1,28×) |
| Tamaño en disco (app + librería) | **BamboUI** | ~27,7 MiB vs ~34,7 MiB (Rune/BamboUI = 1,26×) |
| Hilos del proceso | **BamboUI** | 8/8 vs 12/12 (reposo/animación) |

En esta escena de árbol profundo (383 elementos y layout dinámico por tick), **BamboUI** y **Rune** quedan comparados con las mismas fórmulas y condiciones de sesión. La tabla superior resume los ganadores reales; el detalle de cada métrica está en las secciones siguientes y las diferencias de backend, tipografía e implementación se detallan en [Limitaciones](#limitaciones-y-honestidad-sobre-la-medición).

## Entorno de pruebas

| Componente | Detalle |
| --- | --- |
| CPU | Intel Core i3-3240 @ 3.40 GHz (4 hilos) |
| GPU | Intel HD Graphics 2500 (IVB GT1, Ivy Bridge, integrada) |
| Driver gráfico | Mesa 25.2.8-0ubuntu0.24.04.5; Vulkan `hasvk` con aviso `MESA-INTEL: warning: Ivy Bridge Vulkan support is incomplete`; OpenGL 4.2 Core Profile en iced |
| RAM del sistema | 15 GiB |
| Kernel | Linux 6.8.0-134-generic x86_64 |
| Sesión | X11 (`DISPLAY=:1`), escritorio con Mutter, 1920×1080, 96 DPI |
| Compilador C++ | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 (`-O3`, CMake `Release`) |
| Compilador Rust | rustc 1.99.1 (58cf8f9c3 2026-10-13) / cargo 1.99.1 (5f94df478 2026-08-27) |
| Build BamboUI | CMake `Release`, target `bamboo_deep_tree_bench_example` (rama `bench/deep-tree`, commit `27b6659`) |
| Build Rune | `cargo build --release -p rune_deep_tree_bench` (commit `9c66617`) |
| Backend gráfico | Vulkan vía `wgpu`/Vulkan hardware en Rune (`CpuFirst::Off`); Dawn/WebGPU sobre Vulkan en BamboUI |
| Afinidad de CPU | Sin `taskset` |
| Carga de fondo | `loadavg` 1,66, 2,60, 4,87 al inicio y 2,27, 2,56, 4,61 al final (1/5/15 min: 1,66/2,60/4,87 → 2,27/2,56/4,61) |

La máquina es un escritorio activo (Xorg, Mutter y aplicaciones de fondo).
Las dos apps se midieron de forma secuencial en la misma sesión; los datos
sirven para comparar **BamboUI contra Rune** en estas condiciones, no como
valores absolutos de una máquina aislada.

## Apps comparadas

Las dos apps renderizan la **misma escena determinista de árbol profundo**:

- Ventana de **1080×760** y título `"BamboUI Deep Tree Benchmark"` /
  `"Rune Deep Tree Benchmark"`.
- Semilla `0x5EED1234` con el mismo xorshift32 en C++ y Rust. Para cada hoja
  `i` (0..31) se generan `value = rand()%1000`, `progress = rand()%101` y
  `accent = rand()%8`.
- **Árbol recursivo de 12 aristas (13 niveles):** los 5 primeros niveles
  ramifican en binario (31 contenedores) y los 7 niveles inferiores son una
  cadena unaria por rama (224 contenedores), dando **255 contenedores internos
  flex** y **32 hojas** en una rejilla 8×4. Cada contenedor alterna fila
  (profundidad par) y columna (impar), con `padding = 1 px`, `gap =
  2 + ((frame + depth) % 3) px` (2–4 px) y dos hijos con `grow =
  5 + ((frame + depth + j) % 2)` (5 o 6; 1 en los unarios). Cada sexto
  nivel (profundidad 0 y 6) pinta borde 1 px `#1E2C3B` y radio 4 px
  **sin relleno**; el resto son contenedores transparentes con padding/gap.
- **Hojas (32 tarjetas):** columna flex con fondo `#111A24`, borde 1 px del
  color de acento, radio 4 px, padding 1 px, gap 1 px; texto
  `format!("L{:03} {:03}", idx, value)` a 8,5 px en negrita `#E8F1FA`;
  barra de progreso de 3 px de alto con track `#1C2836` y
  relleno rectangular del color de acento con ancho `progress%`.
- **Animación por tick (60 Hz, `BENCH_ANIM=1`):** cada tick se activan 4 hojas
  (`i % 8 == frame % 8`) y avanzan su valor `value = (value + 1 + i%7) % 1000`;
  las 32 hojas recalculan su progreso `progress = (base_progress + frame *
  (1 + i%5)) % 101` (ancho de barra), y cambian el gap de cada contenedor
  binario y los pesos `grow` 5↔6, por lo que el layout de todo el árbol se
  recalcula en cada frame. En BamboUI se reconstruye el árbol completo y se hace layout con
  `request_repaint()` (el camino normal, **sin** `request_paint` ni
  paint-only); en el resto también se actualiza el árbol/estado de forma
  idiomática normal por tick.
- **Cabecera (7 nodos):** título `"Deep Tree Benchmark"` (20 px bold),
  subtítulo `"seed 0x5EED1234 · depth 12 · 383 nodes · 32 leaves"` (10 px) y
  pill `"FRAME nnnn"` (11 px semibold, `#121B26` con borde `#243446` y
  radio 8 px).
- `BENCH_ANIM=0` desactiva el temporizador/suscripción (reposo event-driven);
  `BENCH_ANIM=1` es el modo animado. Impresión única de
  `FIRST_RENDER_US <microsegundos>` al entrar en el primer build/render.
  `BENCH_FPS=1` (opcional) imprime `BENCH_FPS <fps>` una vez por segundo.

| App | Código | Build | Binario / librería | Nodos / profundidad / FPS |
| --- | --- | --- | --- | --- |
| BamboUI | `examples/deep_tree_bench/{main.cpp,view.cpp,view.hpp}` | C++20, CMake `Release`, target `bamboo_deep_tree_bench_example` | 28,0 KB + `libbamboo.so` 28288,2 KB (27,6 MiB) | 383 elementos de árbol (391 nodos BamboUI) · 13 niveles · **59,7 fps** (mediana) |
| Rune | `rune/examples/deep_tree_bench/{Cargo.toml,src/main.rs}` (ejemplo nuevo, sin tocar el core) | Rust release, `cargo build --release -p rune_deep_tree_bench` | 35556,6 KB (34,7 MiB), enlazado estáticamente | 383 elementos de árbol · 13 niveles · **59,1 fps** (mediana) |

- **Implementación Rune:** la escena se construye recursivamente con los builders idiomáticos `col/row/el/text` y layout flex de Rune (`rune-layout`/Taffy), replicando padding, gaps, grow 5/6, radios y bordes. `view` reconstruye el árbol completo de 383 elementos en cada tick; Rune aplica su pipeline retenido/commit, layout y paint.

- **Backend elegido en Rune:** Rune usa su propio runtime sobre `wgpu`/Vulkan en Linux y reintenta con `ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER` cuando el adaptador conforme no aparece; en esta máquina eligió el hardware Intel HD Graphics 2500 (IVB GT1) por Vulkan. Se configuró `CpuFirst::Off` explícitamente para comparar ambos motores con render GPU directo; un Rune por defecto en Linux abre antes la ventana con `CpuPainter` y hace handover a GPU en segundo plano.

- **Tipografía:** BamboUI usa Inter embebida con pesos reales (regular/medium/semibold/bold). Rune también embebe Inter por defecto (Regular/Medium/SemiBold) y usa pesos 400/500/600/700; el 700 se resuelve con la variante más cercana. La altura de línea por defecto de Rune es 1,25× el tamaño. La escena coincide en contenido, datos, colores, layout y fórmulas, pero el rasterizado de glifos no es idéntico píxel a píxel.

## Metodología

1. **Arranque (`BENCH_ANIM=0`):** 5 lanzamientos por app con caché de
   shaders/discos caliente. Se mide:
   - **Spawn → ventana visible:** tiempo de reloj desde antes de `exec` hasta
     que aparece por X11 una ventana `IsViewable` con el título esperado
     (incluye loader dinámico, creación de ventana, X11/WM y primer frame).
   - **Primer render (`FIRST_RENDER_US`):** marca que imprime cada app al
     entrar por primera vez en su función de render/construcción de vista
     (en BamboUI en `build`). No equivale al `present` de GPU.
   - **CPU hasta visible:** ticks de proceso (`utime + stime`) consumidos
     hasta que la ventana aparece.
2. **Reposo (`BENCH_ANIM=0`):** tras 3 s de asentamiento, muestra de 5 s sin
   animación, dos corridas por app. La app no programa repintados periódicos.
   Además se tomó una traza de 12 muestras de 1 s y capturas de la ventana al
   inicio y al final para comprobar que el contenido no cambiaba.
3. **Animación (`BENCH_ANIM=1`):** 60 ticks por segundo; 3 s de asentamiento,
   dos muestras de CPU de 5 s por app y una traza continua de 12 muestras de
   1 s. Se verificaron tres capturas animadas por app separadas ~1,05 s para
   confirmar que ambas avanzan.
4. **FPS reales:** ejecución adicional de 6 s con `BENCH_ANIM=1 BENCH_FPS=1`
   tras el asentamiento; cada app contabiliza sus propios frames/render calls y
   emite `BENCH_FPS` cada ~1 s. Se descarta la primera muestra (calentamiento)
   y se reporta mediana y rango de las muestras restantes.
5. **Memoria:** lectura de `/proc/<pid>/status`, `/proc/<pid>/smaps_rollup`
   y `/proc/<pid>/statm` con la app animada en régimen estable (3 s de
   settle + 5 s de muestra). `MiB = kB / 1024`. La tabla completa usa la
   corrida 1; se documenta la variación de la corrida 2. También se midió
   memoria en reposo (`BENCH_ANIM=0`). PSS reparte la memoria compartida
   entre procesos y depende de cuántos procesos compartan páginas en ese
   momento.
6. **CPU:** porcentaje de **un núcleo** calculado con los ticks de
   `/proc/<pid>/stat` sobre el intervalo exacto de la muestra. Incluye todos
   los hilos del proceso (render, driver, worker, runtime, temporizador, etc.).
7. **VRAM dedicada:** no hay una medición separada por proceso en esta GPU
   integrada; la memoria del driver que aparece en buffers mapeados queda
   incluida en RSS/PSS/RssFile, pero no se puede aislar VRAM dedicada.

## Inicialización

### Resumen

| Métrica | BamboUI | Rune | Relación (Rune/BamboUI) |
| --- | ---: | ---: | ---: |
| Spawn → ventana X visible (mediana) | 299,1 ms | 283,1 ms | 0,95× |
| Rango de 5 arranques | 296,8–335,2 ms | 242,0–311,8 ms | — |
| Primer render reportado (mediana) | 45,3 ms | 84,2 ms | 1,86× |
| Rango de primer render | 36,2–56,4 ms | 78,8–93,2 ms | — |
| CPU hasta ventana visible (mediana) | 0,13 s | 0,12 s | 0,92× |
| Rango CPU hasta visible | 0,12–0,14 s | 0,12–0,12 s | — |

### Muestras individuales

| Run | BamboUI visible | BamboUI primer render | BamboUI CPU | Rune visible | Rune primer render | Rune CPU |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 296,8 ms | 45,9 ms | 0,12 s | 283,3 ms | 93,2 ms | 0,12 s |
| 2 | 335,2 ms | 56,4 ms | 0,14 s | 242,0 ms | 82,2 ms | 0,12 s |
| 3 | 299,1 ms | 45,3 ms | 0,13 s | 261,6 ms | 86,4 ms | 0,12 s |
| 4 | 297,5 ms | 38,2 ms | 0,13 s | 283,1 ms | 78,8 ms | 0,12 s |
| 5 | 318,6 ms | 36,2 ms | 0,13 s | 311,8 ms | 84,2 ms | 0,12 s |

En esta escena y máquina, BamboUI mostró la ventana visible en mediana 299,1 ms frente a 283,1 ms de Rune (relación Rune/BamboUI = 0,95×); el primer render marcó 45,3 ms frente a 84,2 ms (relación 1,86×), y la CPU hasta visible fue 0,13 s frente a 0,12 s (relación 0,92×). Los rangos de 5 arranques están en la tabla; el arranque es warm start.

## CPU

| Modo | BamboUI | Rune |
| --- | ---: | ---: |
| Reposo, muestra de 5 s (corrida 1) | 0,2 % (0,01 s CPU) | 0,0 % (0,00 s CPU) |
| Reposo, muestra de 5 s (corrida 2) | 0,0 % (0,00 s CPU) | 0,0 % (0,00 s CPU) |
| CPU total desde el lanzamiento en reposo (corrida 1 / 2) | 0,15 s / 0,14 s | 0,11 s / 0,11 s |
| Animación 60 Hz, muestra de 5 s (corrida 1) | 28,8 % (1,44 s CPU) | 75,6 % (3,78 s CPU) |
| Animación 60 Hz, muestra de 5 s (corrida 2) | 28,4 % (1,42 s CPU) | 75,2 % (3,76 s CPU) |
| CPU total desde el lanzamiento en animación (corrida 1 / 2) | 2,47 s / 2,48 s | 6,39 s / 6,37 s |
| Hilos del proceso (reposo / animación) | 8 / 8 | 12 / 12 |

### Traza continua de 12 s a 60 Hz

Valores en % de un núcleo, una muestra por segundo:

- **BamboUI:** `27,0, 28,0, 30,0, 27,0, 31,0, 29,0, 27,0, 31,0, 28,0, 30,0, 29,0, 32,0` → rango 27,0–32,0 %, mediana 29,0 %.
- **Rune:** `76,0, 77,0, 78,0, 74,0, 77,0, 75,0, 76,0, 76,0, 77,0, 75,0, 77,0, 76,0` → rango 74,0–78,0 %, mediana 76,0 %.

En la traza de 12 s, la mediana de CPU de Rune fue 76,0 % frente a 29,0 % de BamboUI (relación Rune/BamboUI = 2,62×). Las muestras de 5 s dieron 28,4–28,8 % en BamboUI y 75,2–75,6 % en Rune. En reposo, la verificación de 12 muestras de 1 s dio mediana 0,0 % en BamboUI y 0,0 % en Rune; las capturas al inicio y al final de esos 12 s fueron idénticas byte a byte en ambas apps (BamboUI: `True`, Rune: `True`).

### FPS verificados (animación 60 Hz)

La verificación de FPS con `BENCH_ANIM=1 BENCH_FPS=1` (6 s, descartando la primera muestra de calentamiento) dio en BamboUI mediana 59,7 fps (rango 59,4–59,8; muestras en régimen: `59,6, 59,7, 59,4, 59,8, 59,8`) y en Rune mediana 59,1 fps (rango 53,0–60,0; muestras en régimen: `60,0, 59,1, 53,0, 59,1, 60,0`). El objetivo de la escena era ~60 fps con 383 elementos; los valores reales están en esta tabla.

## Memoria RAM completa

Todos los valores están en **kB** y en **MiB** (`kB / 1024`) para la app
animada en régimen estable (corrida 1). La columna de relación es
`Rune / BamboUI`.

### `/proc/<pid>/status`

| Métrica | BamboUI | Rune | Relación | Qué mide |
| --- | ---: | ---: | ---: | --- |
| `VmPeak` | 737,9 MiB (755636 kB) | 944,5 MiB (967212 kB) | 1,28× | Pico de memoria virtual del proceso |
| `VmSize` | 737,9 MiB (755624 kB) | 944,5 MiB (967212 kB) | 1,28× | Tamaño actual de memoria virtual |
| `VmLck` | 0 kB | 0 kB | — | Páginas bloqueadas en RAM |
| `VmPin` | 0 kB | 0 kB | — | Páginas pinneadas |
| `VmHWM` | 53,6 MiB (54888 kB) | 48,7 MiB (49864 kB) | 0,91× | Pico de memoria residente (high-water mark) |
| `VmRSS` | 53,6 MiB (54888 kB) | 48,7 MiB (49864 kB) | 0,91× | Memoria residente actual |
| `RssAnon` | 25,1 MiB (25748 kB) | 10,4 MiB (10612 kB) | 0,41× | Páginas anónimas residentes (heap/stack) |
| `RssFile` | 27,2 MiB (27880 kB) | 35,9 MiB (36716 kB) | 1,32× | Páginas de archivos mapeados (código, libs, datos) |
| `RssShmem` | 1,2 MiB (1260 kB) | 2,5 MiB (2536 kB) | 2,01× | Páginas de memoria compartida (shmem) |
| `VmData` | 105,1 MiB (107616 kB) | 82,7 MiB (84700 kB) | 0,79× | Segmento de datos + heap + stack virtual |
| `VmStk` | 132 kB | 348 kB | 2,64× | Stack mapeado |
| `VmExe` | 12 kB | 24,8 MiB (25360 kB) | 2113,33× | Segmento de texto ejecutable del binario |
| `VmLib` | 42,0 MiB (42988 kB) | 20,7 MiB (21232 kB) | 0,49× | Código de librerías compartidas mapeadas |
| `VmPTE` | 336 kB | 356 kB | 1,06× | Page table entries |
| `VmSwap` | 0 kB | 0 kB | — | Memoria en swap |
| `HugetlbPages` | 0 kB | 0 kB | — | Páginas huge de hugetlbfs |

### `/proc/<pid>/smaps_rollup`

| Métrica | BamboUI | Rune | Relación | Qué mide |
| --- | ---: | ---: | ---: | --- |
| `Rss` | 53,6 MiB (54888 kB) | 48,7 MiB (49864 kB) | 0,91× | Residente total |
| `Pss` | 44,9 MiB (45949 kB) | 41,4 MiB (42410 kB) | 0,92× | Residente proporcional (RAM real compartida) |
| `Pss_Dirty` | 25,4 MiB (26016 kB) | 10,7 MiB (10999 kB) | 0,42× | PSS de páginas sucias |
| `Pss_Anon` | 25,1 MiB (25748 kB) | 10,4 MiB (10612 kB) | 0,41× | PSS de memoria anónima |
| `Pss_File` | 18,7 MiB (19153 kB) | 29,4 MiB (30112 kB) | 1,57× | PSS de páginas de archivo |
| `Pss_Shmem` | 1,0 MiB (1047 kB) | 1,6 MiB (1685 kB) | 1,61× | PSS de memoria compartida |
| `Shared_Clean` | 9,3 MiB (9528 kB) | 7,9 MiB (8056 kB) | 0,85× | Páginas compartidas limpias |
| `Shared_Dirty` | 108 kB | 444 kB | 4,11× | Páginas compartidas sucias |
| `Private_Clean` | 18,8 MiB (19280 kB) | 29,8 MiB (30552 kB) | 1,58× | Páginas privadas limpias |
| `Private_Dirty` | 25,4 MiB (25972 kB) | 10,6 MiB (10812 kB) | 0,42× | Páginas privadas sucias |
| `Referenced` | 53,6 MiB (54888 kB) | 48,7 MiB (49864 kB) | 0,91× | Páginas referenciadas por la MMU |
| `Anonymous` | 25,1 MiB (25748 kB) | 10,4 MiB (10612 kB) | 0,41× | Memoria anónima residente |
| `KSM` | 0 kB | 0 kB | — | Páginas deduplicadas por KSM |
| `LazyFree` | 0 kB | 0 kB | — | Páginas marcadas para liberación perezosa |
| `AnonHugePages` | 0 kB | 0 kB | — | Hugepages anónimas (THP) |
| `ShmemPmdMapped` | 0 kB | 0 kB | — | PMD mapeados de shmem |
| `FilePmdMapped` | 0 kB | 0 kB | — | PMD mapeados de archivos |
| `Shared_Hugetlb` | 0 kB | 0 kB | — | Hugepages compartidas (hugetlbfs) |
| `Private_Hugetlb` | 0 kB | 0 kB | — | Hugepages privadas (hugetlbfs) |
| `Swap` | 0 kB | 0 kB | — | Memoria en swap |
| `SwapPss` | 0 kB | 0 kB | — | PSS de páginas en swap |
| `Locked` | 0 kB | 0 kB | — | Páginas bloqueadas (mlock) |

### `/proc/<pid>/statm`

| Campo | BamboUI | Rune | Relación | Qué mide |
| --- | ---: | ---: | ---: | --- |
| `size` | 737,9 MiB (755624 kB) | 944,5 MiB (967212 kB) | 1,28× | Tamaño virtual total |
| `resident` | 53,6 MiB (54888 kB) | 48,7 MiB (49864 kB) | 0,91× | Residente |
| `shared` | 28,5 MiB (29140 kB) | 38,3 MiB (39252 kB) | 1,35× | Compartido |
| `text` | 12 kB | 24,8 MiB (25360 kB) | 2113,33× | Texto ejecutable |
| `lib` | 0 kB | 0 kB | — | Librerías |
| `data` | 105,2 MiB (107748 kB) | 83,1 MiB (85048 kB) | 0,79× | Datos + stack |
| `dt` | 0 kB | 0 kB | — | Páginas sucias |

**Variación entre las dos corridas animadas:** en la corrida 2, BamboUI movió `VmRSS` +208 kB, `Pss` +171 kB, `RssAnon` +192 kB, `Private_Dirty` +196 kB; Rune movió `VmRSS` +556 kB, `Pss` +560 kB, `RssAnon` -124 kB, `Private_Dirty` -124 kB.

### Memoria en reposo

Medición con `BENCH_ANIM=0` tras 3 s de asentamiento:

| Métrica | BamboUI | Rune |
| --- | ---: | ---: |
| `VmRSS` (corrida 1) | 35,6 MiB (36496 kB) | 47,2 MiB (48296 kB) |
| `Pss` (corrida 1) | 27,0 MiB (27659 kB) | 39,9 MiB (40858 kB) |
| `RssAnon` (corrida 1) | 7,3 MiB (7464 kB) | 8,1 MiB (8324 kB) |
| `Private_Dirty` (corrida 1) | 7,5 MiB (7632 kB) | 8,3 MiB (8452 kB) |
| Repetición `VmRSS` (corrida 2) | 35,8 MiB (36628 kB) | 47,0 MiB (48156 kB) |
| Repetición `Pss` (corrida 2) | 27,0 MiB (27653 kB) | 39,8 MiB (40707 kB) |
| Repetición `RssAnon` (corrida 2) | 7,3 MiB (7472 kB) | 8,5 MiB (8692 kB) |
| Repetición `Private_Dirty` (corrida 2) | 7,5 MiB (7640 kB) | 8,6 MiB (8820 kB) |
| Hilos (reposo) | 8 | 12 |

La verificación de capturas idle (12 s) confirmó que no hay repintados
periódicos: hashes inicial/final idénticos en BamboUI (True)
y Rune (True); CPU mediana de la verificación
0,0 % y 0,0 %.

### Tamaño en disco y otros datos

| Dato | BamboUI | Rune |
| --- | ---: | ---: |
| Ejecutable de la app | 28,0 KB (0,0 MiB) | 35556,6 KB (34,7 MiB) |
| Librería principal | `libbamboo.so` 28288,2 KB (27,6 MiB) | Enlazada estáticamente en el binario |
| App + librería principal | ~28316,2 KB (27,7 MiB) | 35556,6 KB (34,7 MiB) |
| Dependencias dinámicas (`ldd`) | `libbamboo.so`, `libstdc++`, `libssl`, `libcrypto`, `libicuuc`, `libicudata`, `libc` | `libgcc_s`, `libm`, `libc` (Vulkan se carga desde `wgpu`) |
| Hilos (`Threads`) | 8 en reposo, 8 animando | 12 en reposo, 12 animando |

## Lectura de los resultados

- **Inicialización:** BamboUI marcó ventana visible en 299,1 ms (rango 296,8–335,2 ms) y primer render en 45,3 ms; Rune marcó 283,1 ms y 84,2 ms respectivamente.
- **Reposo:** ambas apps son event-driven con `BENCH_ANIM=0`; medianas de CPU en la verificación de 12 s: 0,0 % (BamboUI) y 0,0 % (Rune). Capturas inicial/final idénticas: BamboUI=True, Rune=True.
- **Animación 60 Hz y FPS:** la traza de CPU da 29,0 % vs 76,0 % (BamboUI vs Rune; relación 2,62×); la verificación de FPS da 59,7 fps vs 59,1 fps. BamboUI reconstruye y hace layout completo en cada tick (sin paint-only); Rune reconstruye su árbol de la forma descrita arriba.
- **RAM:** BamboUI usa 53,6 MiB RSS animada frente a 48,7 MiB de Rune (0,91×), y 44,9 MiB PSS frente a 41,4 MiB (0,92×). En memoria anónima: 25,1 vs 10,4 MiB (0,41×); `Private_Dirty`: 25,4 vs 10,6 MiB (0,42×).
- **Memoria virtual y disco:** `VmSize` 737,9 vs 944,5 MiB (1,28×); app + librería ~27,7 MiB en BamboUI frente a ~34,7 MiB en Rune (relación 1,26×).
- **Hilos:** 8 en reposo / 8 animando en BamboUI; 12 / 12 en Rune.

## Limitaciones y honestidad sobre la medición

- **Escena y nodos:** ambos renderizan la misma escena semántica de 383 elementos de árbol (255 contenedores internos + 32 hojas con texto y barra, más 7 nodos de cabecera; BamboUI cuenta 391 nodos con su raíz interna). La profundidad es 12 aristas (13 niveles), con 5 niveles de ramificación binaria y 7 de cadena unaria. Los contenedores internos usan padding 1 px y gap dinámico 2–4 px; **solo las profundidades 0 y 6 (cada sexto nivel) llevan borde/radio sin relleno** y las hojas llevan fondo+borde+radio, para evitar que las capas apiladas de borde a pantalla completa saturen el GPU integrado (HD 2500) en Rune/iced/GPUI y bajen de 60 fps. El resto de contenedores son transparentes pero siguen participando en el layout flex.
- **Layout y animación:** en cada tick se incrementa `frame`; cambian los gaps de los contenedores binarios, los pesos `grow` 5↔6 de los hijos y el ancho de la barra de progreso (`progress` 0–100%) de las 32 hojas; además rotan 4 hojas activas por tick (`i % 8 == frame % 8`) cuyo texto `Lnnn vvv` avanza con `value += 1 + i%7` (las demás conservan su valor hasta que les toca). BamboUI lo hace con `request_repaint()` normal (rebuild + layout completo, sin `request_paint` ni updates paint-only); egui reconstruye su árbol inmediato con Uis/Frames/Labels/ProgressBar; iced aplica diff a su árbol de widgets; GPUI regenera sus `Div`; Rune reconstruye sus `El`. Las fórmulas de datos y colores son idénticas, pero los motores de layout/pintado y las fuentes difieren.
- **Ajuste de la escena (de 64 a 32 hojas):** antes de fijar la escena final se probó una variante de 64 hojas / 703 nodos con las 64 hojas cambiando texto en cada tick. BamboUI y egui sostenían ~60 fps, pero en esta i3-3240/HD2500 las apps idiomáticas de Rune/iced/GPUI quedaban muy por debajo de 60 fps en pruebas exploratorias (Rune ~10 fps por shaping de 64 textos dinámicos y bordes redondeados; iced/GPUI ~25 fps). Se redujo la ramificación a 32 hojas / 383 nodos (misma profundidad 12) y se limitó el cambio de texto a 4 hojas activas por tick (todas las barras de progreso, gaps y pesos grow siguen cambiando cada tick). La escena reportada en este documento es la de 383 nodos; no se debe leer como que el árbol de 703 nodos corre a 60 fps en todas las librerías.
- **Caché caliente:** los datos son warm start (shaders/pipelines y caché de fuentes calientes). La primera apertura en frío puede ser más lenta. Las tablas usan 5 corridas de arranque y muestras posteriores en régimen.
- **Carga de fondo y PSS compartido:** el escritorio tenía Xorg, Mutter y aplicaciones de fondo (Spotify, Discord, rustcord); el `loadavg` fue 1,66, 2,60, 4,87 al inicio y 2,27, 2,56, 4,61 al final (1/5/15 min: 1,66/2,60/4,87 → 2,27/2,56/4,61). Cada script de benchmark midió BamboUI y Rune de forma secuencial dentro de la misma sesión; los scripts de las 4 librerías se ejecutaron uno a uno, nunca en paralelo. No se usó `taskset` ni entorno aislado. No mezcles PSS absolutos entre sesiones; dentro de cada par la comparación es válida.
- **Backend y APIs distintas:** Vulkan vía `wgpu`/Vulkan hardware en Rune (`CpuFirst::Off`); Dawn/WebGPU sobre Vulkan en BamboUI. Esto afecta CPU/GPU/RAM y FPS; no todo se puede atribuir al framework de UI.
- **Backend elegido en Rune:** Rune usa su propio runtime sobre `wgpu`/Vulkan en Linux y reintenta con `ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER` cuando el adaptador conforme no aparece; en esta máquina eligió el hardware Intel HD Graphics 2500 (IVB GT1) por Vulkan. Se configuró `CpuFirst::Off` explícitamente para comparar ambos motores con render GPU directo; un Rune por defecto en Linux abre antes la ventana con `CpuPainter` y hace handover a GPU en segundo plano.
- **Tipografía:** BamboUI usa Inter embebida con pesos reales (regular/medium/semibold/bold). Rune también embebe Inter por defecto (Regular/Medium/SemiBold) y usa pesos 400/500/600/700; el 700 se resuelve con la variante más cercana. La altura de línea por defecto de Rune es 1,25× el tamaño. La escena coincide en contenido, datos, colores, layout y fórmulas, pero el rasterizado de glifos no es idéntico píxel a píxel.
- **Rune es pre-release:** se midió la rama `dev` (versión 0.0.1); el proyecto no publica aún una release estable y recomienda fijar revs de `dev`. Los resultados pueden cambiar entre commits. Se usaron las features default de Rune y su perfil release (`opt-level = "s"`, `lto = "thin"`, `strip = "symbols"`).
- **`CpuFirst::Off` en Rune:** por defecto Rune en Linux puede abrir ventanas con `CpuPainter` y entregar a la GPU después; se forzó `CpuFirst::Off` para medir el primer frame y el render directamente en GPU contra BamboUI.
- **Verificación de animación y FPS:** el script de verificación comprobó capturas idle idénticas al inicio/final (12 s) y tres capturas animadas separadas ~1 s; además ejecutó una corrida de 6 s con `BENCH_ANIM=1 BENCH_FPS=1`, descartó la primera muestra (calentamiento) y reportó la mediana del resto. El contador de frame visible en las capturas avanza en ambas apps. Las cifras de CPU son estables en las dos muestras de 5 s y en la traza de 12 s, con la variación de `loadavg` indicada.
- **Memoria y CPU instantáneas:** las cifras son muestras de régimen; se incluyen dos corridas animadas y dos en reposo, con la variación entre corridas reportada arriba. No hay interacción de usuario ni contenido externo.
- **VRAM:** no se midió memoria de GPU dedicada por proceso; en esta máquina Intel integrada no hay una métrica tipo `nvidia-smi`. El coste del driver que vive en buffers mapeados está dentro de RSS/PSS (parte puede quedar fuera en drivers GL).
- **Renders distintos:** BamboUI y Rune tienen modelos de pintado, rasterizadores y runtimes distintos; esta comparativa mide el coste de la misma app en cada motor, no afirma cuál es universalmente mejor.


## Reproducir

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

El crate de Rune vive en `examples/deep_tree_bench/` dentro del repo `https://github.com/anomalyco/rune.git` (crate de ejemplo añadido al workspace; no toca el core de Rune). Usa `rust-toolchain.toml`, las features default de Rune y configura `CpuFirst::Off` en `examples/deep_tree_bench/src/main.rs`. `RUNE_GPU_LOG=1` muestra el adaptador Vulkan elegido.

Las corridas automatizadas de medición y verificación usaron un harness de
benchmark local (no incluido en este repositorio). Los scripts se ejecutaron de
forma secuencial (nunca en paralelo).

## Ver también

- [Guía de benchmarks de BamboUI](../../../guides/benchmarks.md) — fases de
  arranque, `BAMBOO_BENCH` y cómo interpretar el warm start.
- [BamboUI vs Rune](rune.md) — comparativa v1 con la escena de dashboard plano.
- [BamboUI vs Rune (v2)](rune_02.md) — comparativa v2 con paint-only y
  selección de ICD Vulkan en BamboUI.
- [Arquitectura: Renderer](../../../architecture/renderer.md) — pipeline GPU de
  BamboUI.
