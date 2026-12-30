---
title: "BamboUI vs GPUI — árbol profundo"
group: benchmarks
order: 21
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

> 🌐 [Read in English](../../../../en/benchmarks/vs/gpui/gpui_03.md)

# BamboUI vs GPUI — árbol profundo

Comparación real entre **BamboUI** (C++20, Dawn/WebGPU sobre Vulkan) y **GPUI**
corriendo **la misma app de árbol profundo** en la misma máquina y sesión X11.
Esta página es la continuación v3 de [BamboUI vs GPUI](gpui.md): en lugar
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
| Tiempo hasta ventana visible | **BamboUI** | 306,7 ms vs 642,2 ms (GPUI usa 2,09× el tiempo de BamboUI) |
| Tiempo hasta primer render | **BamboUI** | 43,4 ms vs 409,3 ms (GPUI/BamboUI = 9,44×) |
| CPU de inicialización hasta visible | **BamboUI** | 0,13 s vs 0,51 s (GPUI/BamboUI = 3,92×) |
| CPU en reposo (verificación) | Empate | 0,0 % vs 0,0 % (medianas de 12 muestras; ambos casi nulos) |
| CPU animando a 60 Hz (traza) | **BamboUI** | 28,0 % vs 65,0 % (traza 12 s; ratio 2,32×) |
| FPS animando (verificación) | Empate | 59,8 fps vs 58,1 fps (mediana de muestras en régimen) |
| RAM residente (RSS, animada) | **BamboUI** | 53,8 MiB vs 167,7 MiB (GPUI usa 3,12× el RSS de BamboUI) |
| RAM real compartida (PSS, animada) | **BamboUI** | 45,0 MiB vs 109,1 MiB (GPUI usa 2,42× el PSS de BamboUI) |
| RAM anónima / privada sucia | **BamboUI** | 25,3 vs 45,0 MiB anónima (1,78×); 25,5 vs 45,0 MiB sucia privada (1,76×) |
| Memoria virtual total (`VmSize`) | **BamboUI** | 738,1 vs 1418,9 MiB (GPUI usa 1,92×) |
| Tamaño en disco (app + librería) | **BamboUI** | ~27,7 MiB vs ~163,0 MiB (GPUI/BamboUI = 5,90×) |
| Hilos del proceso | **BamboUI** | 8/8 vs 14/14 (reposo/animación) |

En esta escena de árbol profundo (383 elementos y layout dinámico por tick), **BamboUI** y **GPUI** quedan comparados con las mismas fórmulas y condiciones de sesión. La tabla superior resume los ganadores reales; el detalle de cada métrica está en las secciones siguientes y las diferencias de backend, tipografía e implementación se detallan en [Limitaciones](#limitaciones-y-honestidad-sobre-la-medición).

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
| Compilador Rust | rustc 1.100.0 (0ef1bc386 2026-11-09) / cargo 1.100.0 (3acc79c0c 2026-11-05) |
| Build BamboUI | CMake `Release`, target `bamboo_deep_tree_bench_example` (rama `bench/deep-tree`, commit `27b6659`) |
| Build GPUI | `cargo build --release -p gpui --example deep_tree_bench` (commit `edf25d5`) |
| Backend gráfico | Vulkan vía `wgpu` en GPUI; Dawn/WebGPU sobre Vulkan en BamboUI |
| Afinidad de CPU | Sin `taskset` |
| Carga de fondo | `loadavg` 1,26, 3,15, 5,51 al inicio y 1,95, 2,88, 5,17 al final (1/5/15 min: 1,26/3,15/5,51 → 1,95/2,88/5,17) |

La máquina es un escritorio activo (Xorg, Mutter y aplicaciones de fondo).
Las dos apps se midieron de forma secuencial en la misma sesión; los datos
sirven para comparar **BamboUI contra GPUI** en estas condiciones, no como
valores absolutos de una máquina aislada.

## Apps comparadas

Las dos apps renderizan la **misma escena determinista de árbol profundo**:

- Ventana de **1080×760** y título `"BamboUI Deep Tree Benchmark"` /
  `"GPUI Deep Tree Benchmark"`.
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
| BamboUI | `examples/deep_tree_bench/{main.cpp,view.cpp,view.hpp}` | C++20, CMake `Release`, target `bamboo_deep_tree_bench_example` | 28,0 KB + `libbamboo.so` 28288,2 KB (27,6 MiB) | 383 elementos de árbol (391 nodos BamboUI) · 13 niveles · **59,8 fps** (mediana) |
| GPUI | `gpui/crates/gpui/examples/deep_tree_bench.rs` (ejemplo nuevo, sin tocar el core) | Rust release, `cargo build --release -p gpui --example deep_tree_bench` | 166955,6 KB (163,0 MiB), enlazado estáticamente | 383 elementos de árbol · 13 niveles · **58,1 fps** (mediana) |

- **Implementación GPUI:** la app construye recursivamente un árbol de `Div` (`div().flex_row()/flex_col()`, `flex_grow(5/6)`, `gap`, `rounded`, `border_1`, `bg`) con texto y una barra de progreso hecha con dos `div` (track y fill `relative(progress/100)`). No hay pintado plano: el árbol retenido de GPUI se regenera en cada `render` con el frame actual.

- **Backend:** ambos usan Vulkan hardware; BamboUI vía Dawn/WebGPU y GPUI vía `wgpu`. La escena de GPUI se reconstruye con su modelo de elementos `div` y el mismo temporizador asíncrono de 60 Hz que las demás apps.

- **Tipografía:** BamboUI renderiza con Inter embebida y pesos reales; GPUI usa la fuente del sistema con `FontWeight` (BOLD/SEMIBOLD). La escena coincide en contenido, layout, colores y fórmulas, pero no es una comparación píxel a píxel del mismo rasterizador de texto.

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

| Métrica | BamboUI | GPUI | Relación (GPUI/BamboUI) |
| --- | ---: | ---: | ---: |
| Spawn → ventana X visible (mediana) | 306,7 ms | 642,2 ms | 2,09× |
| Rango de 5 arranques | 285,1–318,9 ms | 594,4–739,5 ms | — |
| Primer render reportado (mediana) | 43,4 ms | 409,3 ms | 9,44× |
| Rango de primer render | 35,9–48,3 ms | 389,9–505,2 ms | — |
| CPU hasta ventana visible (mediana) | 0,13 s | 0,51 s | 3,92× |
| Rango CPU hasta visible | 0,12–0,14 s | 0,49–0,54 s | — |

### Muestras individuales

| Run | BamboUI visible | BamboUI primer render | BamboUI CPU | GPUI visible | GPUI primer render | GPUI CPU |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 318,9 ms | 35,9 ms | 0,14 s | 594,4 ms | 409,3 ms | 0,51 s |
| 2 | 306,7 ms | 48,3 ms | 0,13 s | 603,3 ms | 390,9 ms | 0,50 s |
| 3 | 307,1 ms | 43,0 ms | 0,14 s | 739,5 ms | 389,9 ms | 0,49 s |
| 4 | 293,6 ms | 46,0 ms | 0,13 s | 719,5 ms | 505,2 ms | 0,54 s |
| 5 | 285,1 ms | 43,4 ms | 0,12 s | 642,2 ms | 417,5 ms | 0,52 s |

En esta escena y máquina, BamboUI mostró la ventana visible en mediana 306,7 ms frente a 642,2 ms de GPUI (relación GPUI/BamboUI = 2,09×); el primer render marcó 43,4 ms frente a 409,3 ms (relación 9,44×), y la CPU hasta visible fue 0,13 s frente a 0,51 s (relación 3,92×). Los rangos de 5 arranques están en la tabla; el arranque es warm start.

## CPU

| Modo | BamboUI | GPUI |
| --- | ---: | ---: |
| Reposo, muestra de 5 s (corrida 1) | 0,0 % (0,00 s CPU) | 0,4 % (0,02 s CPU) |
| Reposo, muestra de 5 s (corrida 2) | 0,0 % (0,00 s CPU) | 0,4 % (0,02 s CPU) |
| CPU total desde el lanzamiento en reposo (corrida 1 / 2) | 0,14 s / 0,13 s | 0,50 s / 0,52 s |
| Animación 60 Hz, muestra de 5 s (corrida 1) | 29,2 % (1,46 s CPU) | 67,4 % (3,37 s CPU) |
| Animación 60 Hz, muestra de 5 s (corrida 2) | 28,2 % (1,41 s CPU) | 69,4 % (3,47 s CPU) |
| CPU total desde el lanzamiento en animación (corrida 1 / 2) | 2,54 s / 2,48 s | 5,95 s / 6,07 s |
| Hilos del proceso (reposo / animación) | 8 / 8 | 14 / 14 |

### Traza continua de 12 s a 60 Hz

Valores en % de un núcleo, una muestra por segundo:

- **BamboUI:** `27,0, 29,0, 27,0, 28,0, 30,0, 28,0, 28,0, 32,0, 29,0, 30,0, 28,0, 27,0` → rango 27,0–32,0 %, mediana 28,0 %.
- **GPUI:** `65,0, 65,0, 65,0, 65,0, 66,0, 65,0, 64,0, 64,0, 65,0, 68,0, 67,0, 68,0` → rango 64,0–68,0 %, mediana 65,0 %.

En la traza de 12 s, la mediana de CPU de GPUI fue 65,0 % frente a 28,0 % de BamboUI (relación GPUI/BamboUI = 2,32×). Las muestras de 5 s dieron 28,2–29,2 % en BamboUI y 67,4–69,4 % en GPUI. En reposo, la verificación de 12 muestras de 1 s dio mediana 0,0 % en BamboUI y 0,0 % en GPUI; las capturas al inicio y al final de esos 12 s fueron idénticas byte a byte en ambas apps (BamboUI: `True`, GPUI: `True`).

### FPS verificados (animación 60 Hz)

La verificación de FPS con `BENCH_ANIM=1 BENCH_FPS=1` (6 s, descartando la primera muestra de calentamiento) dio en BamboUI mediana 59,8 fps (rango 59,4–59,8; muestras en régimen: `59,8, 59,8, 59,4, 59,8, 59,8`) y en GPUI mediana 58,1 fps (rango 57,1–59,1; muestras en régimen: `59,1, 58,1, 57,1, 59,1, 57,1`). El objetivo de la escena era ~60 fps con 383 elementos; los valores reales están en esta tabla.

## Memoria RAM completa

Todos los valores están en **kB** y en **MiB** (`kB / 1024`) para la app
animada en régimen estable (corrida 1). La columna de relación es
`GPUI / BamboUI`.

### `/proc/<pid>/status`

| Métrica | BamboUI | GPUI | Relación | Qué mide |
| --- | ---: | ---: | ---: | --- |
| `VmPeak` | 738,1 MiB (755792 kB) | 1428,9 MiB (1463228 kB) | 1,94× | Pico de memoria virtual del proceso |
| `VmSize` | 738,1 MiB (755780 kB) | 1418,9 MiB (1452952 kB) | 1,92× | Tamaño actual de memoria virtual |
| `VmLck` | 0 kB | 0 kB | — | Páginas bloqueadas en RAM |
| `VmPin` | 0 kB | 0 kB | — | Páginas pinneadas |
| `VmHWM` | 53,8 MiB (55044 kB) | 167,7 MiB (171696 kB) | 3,12× | Pico de memoria residente (high-water mark) |
| `VmRSS` | 53,8 MiB (55044 kB) | 167,7 MiB (171696 kB) | 3,12× | Memoria residente actual |
| `RssAnon` | 25,3 MiB (25888 kB) | 45,0 MiB (46052 kB) | 1,78× | Páginas anónimas residentes (heap/stack) |
| `RssFile` | 27,2 MiB (27896 kB) | 122,7 MiB (125640 kB) | 4,50× | Páginas de archivos mapeados (código, libs, datos) |
| `RssShmem` | 1,2 MiB (1260 kB) | 4 kB | 0,00× | Páginas de memoria compartida (shmem) |
| `VmData` | 105,2 MiB (107772 kB) | 80,2 MiB (82168 kB) | 0,76× | Segmento de datos + heap + stack virtual |
| `VmStk` | 132 kB | 172 kB | 1,30× | Stack mapeado |
| `VmExe` | 12 kB | 16,2 MiB (16600 kB) | 1383,33× | Segmento de texto ejecutable del binario |
| `VmLib` | 42,0 MiB (42988 kB) | 303,1 MiB (310420 kB) | 7,22× | Código de librerías compartidas mapeadas |
| `VmPTE` | 340 kB | 988 kB | 2,91× | Page table entries |
| `VmSwap` | 0 kB | 0 kB | — | Memoria en swap |
| `HugetlbPages` | 0 kB | 0 kB | — | Páginas huge de hugetlbfs |

### `/proc/<pid>/smaps_rollup`

| Métrica | BamboUI | GPUI | Relación | Qué mide |
| --- | ---: | ---: | ---: | --- |
| `Rss` | 53,8 MiB (55044 kB) | 167,7 MiB (171696 kB) | 3,12× | Residente total |
| `Pss` | 45,0 MiB (46064 kB) | 109,1 MiB (111712 kB) | 2,43× | Residente proporcional (RAM real compartida) |
| `Pss_Dirty` | 25,5 MiB (26156 kB) | 45,0 MiB (46054 kB) | 1,76× | PSS de páginas sucias |
| `Pss_Anon` | 25,3 MiB (25888 kB) | 45,0 MiB (46052 kB) | 1,78× | PSS de memoria anónima |
| `Pss_File` | 18,7 MiB (19128 kB) | 64,1 MiB (65658 kB) | 3,43× | PSS de páginas de archivo |
| `Pss_Shmem` | 1,0 MiB (1047 kB) | 2 kB | 0,00× | PSS de memoria compartida |
| `Shared_Clean` | 9,4 MiB (9576 kB) | 83,6 MiB (85636 kB) | 8,94× | Páginas compartidas limpias |
| `Shared_Dirty` | 108 kB | 4 kB | 0,04× | Páginas compartidas sucias |
| `Private_Clean` | 18,8 MiB (19248 kB) | 39,1 MiB (40004 kB) | 2,08× | Páginas privadas limpias |
| `Private_Dirty` | 25,5 MiB (26112 kB) | 45,0 MiB (46052 kB) | 1,76× | Páginas privadas sucias |
| `Referenced` | 53,8 MiB (55044 kB) | 167,7 MiB (171696 kB) | 3,12× | Páginas referenciadas por la MMU |
| `Anonymous` | 25,3 MiB (25888 kB) | 45,0 MiB (46052 kB) | 1,78× | Memoria anónima residente |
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

| Campo | BamboUI | GPUI | Relación | Qué mide |
| --- | ---: | ---: | ---: | --- |
| `size` | 738,1 MiB (755780 kB) | 1418,9 MiB (1452952 kB) | 1,92× | Tamaño virtual total |
| `resident` | 53,8 MiB (55044 kB) | 167,7 MiB (171696 kB) | 3,12× | Residente |
| `shared` | 28,5 MiB (29156 kB) | 122,7 MiB (125644 kB) | 4,31× | Compartido |
| `text` | 12 kB | 16,2 MiB (16600 kB) | 1383,33× | Texto ejecutable |
| `lib` | 0 kB | 0 kB | — | Librerías |
| `data` | 105,4 MiB (107904 kB) | 80,4 MiB (82340 kB) | 0,76× | Datos + stack |
| `dt` | 0 kB | 0 kB | — | Páginas sucias |

**Variación entre las dos corridas animadas:** en la corrida 2, BamboUI movió `VmRSS` -60 kB, `Pss` -60 kB, `RssAnon` -60 kB, `Private_Dirty` -60 kB; GPUI movió `VmRSS` -224 kB, `Pss` -155 kB, `RssAnon` +56 kB, `Private_Dirty` +56 kB.

### Memoria en reposo

Medición con `BENCH_ANIM=0` tras 3 s de asentamiento:

| Métrica | BamboUI | GPUI |
| --- | ---: | ---: |
| `VmRSS` (corrida 1) | 35,8 MiB (36628 kB) | 167,3 MiB (171316 kB) |
| `Pss` (corrida 1) | 27,0 MiB (27652 kB) | 108,7 MiB (111308 kB) |
| `RssAnon` (corrida 1) | 7,3 MiB (7472 kB) | 45,1 MiB (46156 kB) |
| `Private_Dirty` (corrida 1) | 7,5 MiB (7640 kB) | 45,1 MiB (46156 kB) |
| Repetición `VmRSS` (corrida 2) | 35,8 MiB (36664 kB) | 167,0 MiB (171004 kB) |
| Repetición `Pss` (corrida 2) | 27,0 MiB (27688 kB) | 108,5 MiB (111056 kB) |
| Repetición `RssAnon` (corrida 2) | 7,3 MiB (7508 kB) | 45,1 MiB (46152 kB) |
| Repetición `Private_Dirty` (corrida 2) | 7,5 MiB (7680 kB) | 45,1 MiB (46152 kB) |
| Hilos (reposo) | 8 | 14 |

La verificación de capturas idle (12 s) confirmó que no hay repintados
periódicos: hashes inicial/final idénticos en BamboUI (True)
y GPUI (True); CPU mediana de la verificación
0,0 % y 0,0 %.

### Tamaño en disco y otros datos

| Dato | BamboUI | GPUI |
| --- | ---: | ---: |
| Ejecutable de la app | 28,0 KB (0,0 MiB) | 166955,6 KB (163,0 MiB) |
| Librería principal | `libbamboo.so` 28288,2 KB (27,6 MiB) | Enlazada estáticamente en el binario |
| App + librería principal | ~28316,2 KB (27,7 MiB) | 166955,6 KB (163,0 MiB) |
| Dependencias dinámicas (`ldd`) | `libbamboo.so`, `libstdc++`, `libssl`, `libcrypto`, `libicuuc`, `libicudata`, `libc` | `libgcc_s`, `libm`, `libc`, `libxkbcommon`, GL/X11 del sistema |
| Hilos (`Threads`) | 8 en reposo, 8 animando | 14 en reposo, 14 animando |

## Lectura de los resultados

- **Inicialización:** BamboUI marcó ventana visible en 306,7 ms (rango 285,1–318,9 ms) y primer render en 43,4 ms; GPUI marcó 642,2 ms y 409,3 ms respectivamente.
- **Reposo:** ambas apps son event-driven con `BENCH_ANIM=0`; medianas de CPU en la verificación de 12 s: 0,0 % (BamboUI) y 0,0 % (GPUI). Capturas inicial/final idénticas: BamboUI=True, GPUI=True.
- **Animación 60 Hz y FPS:** la traza de CPU da 28,0 % vs 65,0 % (BamboUI vs GPUI; relación 2,32×); la verificación de FPS da 59,8 fps vs 58,1 fps. BamboUI reconstruye y hace layout completo en cada tick (sin paint-only); GPUI reconstruye su árbol de la forma descrita arriba.
- **RAM:** BamboUI usa 53,8 MiB RSS animada frente a 167,7 MiB de GPUI (3,12×), y 45,0 MiB PSS frente a 109,1 MiB (2,42×). En memoria anónima: 25,3 vs 45,0 MiB (1,78×); `Private_Dirty`: 25,5 vs 45,0 MiB (1,76×).
- **Memoria virtual y disco:** `VmSize` 738,1 vs 1418,9 MiB (1,92×); app + librería ~27,7 MiB en BamboUI frente a ~163,0 MiB en GPUI (relación 5,90×).
- **Hilos:** 8 en reposo / 8 animando en BamboUI; 14 / 14 en GPUI.

## Limitaciones y honestidad sobre la medición

- **Escena y nodos:** ambos renderizan la misma escena semántica de 383 elementos de árbol (255 contenedores internos + 32 hojas con texto y barra, más 7 nodos de cabecera; BamboUI cuenta 391 nodos con su raíz interna). La profundidad es 12 aristas (13 niveles), con 5 niveles de ramificación binaria y 7 de cadena unaria. Los contenedores internos usan padding 1 px y gap dinámico 2–4 px; **solo las profundidades 0 y 6 (cada sexto nivel) llevan borde/radio sin relleno** y las hojas llevan fondo+borde+radio, para evitar que las capas apiladas de borde a pantalla completa saturen el GPU integrado (HD 2500) en Rune/iced/GPUI y bajen de 60 fps. El resto de contenedores son transparentes pero siguen participando en el layout flex.
- **Layout y animación:** en cada tick se incrementa `frame`; cambian los gaps de los contenedores binarios, los pesos `grow` 5↔6 de los hijos y el ancho de la barra de progreso (`progress` 0–100%) de las 32 hojas; además rotan 4 hojas activas por tick (`i % 8 == frame % 8`) cuyo texto `Lnnn vvv` avanza con `value += 1 + i%7` (las demás conservan su valor hasta que les toca). BamboUI lo hace con `request_repaint()` normal (rebuild + layout completo, sin `request_paint` ni updates paint-only); egui reconstruye su árbol inmediato con Uis/Frames/Labels/ProgressBar; iced aplica diff a su árbol de widgets; GPUI regenera sus `Div`; Rune reconstruye sus `El`. Las fórmulas de datos y colores son idénticas, pero los motores de layout/pintado y las fuentes difieren.
- **Ajuste de la escena (de 64 a 32 hojas):** antes de fijar la escena final se probó una variante de 64 hojas / 703 nodos con las 64 hojas cambiando texto en cada tick. BamboUI y egui sostenían ~60 fps, pero en esta i3-3240/HD2500 las apps idiomáticas de Rune/iced/GPUI quedaban muy por debajo de 60 fps en pruebas exploratorias (Rune ~10 fps por shaping de 64 textos dinámicos y bordes redondeados; iced/GPUI ~25 fps). Se redujo la ramificación a 32 hojas / 383 nodos (misma profundidad 12) y se limitó el cambio de texto a 4 hojas activas por tick (todas las barras de progreso, gaps y pesos grow siguen cambiando cada tick). La escena reportada en este documento es la de 383 nodos; no se debe leer como que el árbol de 703 nodos corre a 60 fps en todas las librerías.
- **Caché caliente:** los datos son warm start (shaders/pipelines y caché de fuentes calientes). La primera apertura en frío puede ser más lenta. Las tablas usan 5 corridas de arranque y muestras posteriores en régimen.
- **Carga de fondo y PSS compartido:** el escritorio tenía Xorg, Mutter y aplicaciones de fondo (Spotify, Discord, rustcord); el `loadavg` fue 1,26, 3,15, 5,51 al inicio y 1,95, 2,88, 5,17 al final (1/5/15 min: 1,26/3,15/5,51 → 1,95/2,88/5,17). Cada script de benchmark midió BamboUI y GPUI de forma secuencial dentro de la misma sesión; los scripts de las 4 librerías se ejecutaron uno a uno, nunca en paralelo. No se usó `taskset` ni entorno aislado. No mezcles PSS absolutos entre sesiones; dentro de cada par la comparación es válida.
- **Backend y APIs distintas:** Vulkan vía `wgpu` en GPUI; Dawn/WebGPU sobre Vulkan en BamboUI. Esto afecta CPU/GPU/RAM y FPS; no todo se puede atribuir al framework de UI.
- **Backend:** ambos usan Vulkan hardware; BamboUI vía Dawn/WebGPU y GPUI vía `wgpu`. La escena de GPUI se reconstruye con su modelo de elementos `div` y el mismo temporizador asíncrono de 60 Hz que las demás apps.
- **Tipografía:** BamboUI renderiza con Inter embebida y pesos reales; GPUI usa la fuente del sistema con `FontWeight` (BOLD/SEMIBOLD). La escena coincide en contenido, layout, colores y fórmulas, pero no es una comparación píxel a píxel del mismo rasterizador de texto.
- **GPUI release con debuginfo:** el binario incluye debug info del perfil release; eso aumenta páginas de archivo mapeadas y puede afectar `RssFile`/`Private_Clean`.
- **Árbol GPUI:** la escena usa `flex_grow` en los hijos de los contenedores binarios y `h_full`/`w_full` en el eje cruzado, replicando el mismo reparto que el resto de apps; el layout corre en el motor Taffy de GPUI. Los nodos transparentes de niveles no múltiplos de 3 no pintan borde/fondo.
- **Verificación de animación y FPS:** el script de verificación comprobó capturas idle idénticas al inicio/final (12 s) y tres capturas animadas separadas ~1 s; además ejecutó una corrida de 6 s con `BENCH_ANIM=1 BENCH_FPS=1`, descartó la primera muestra (calentamiento) y reportó la mediana del resto. El contador de frame visible en las capturas avanza en ambas apps. Las cifras de CPU son estables en las dos muestras de 5 s y en la traza de 12 s, con la variación de `loadavg` indicada.
- **Memoria y CPU instantáneas:** las cifras son muestras de régimen; se incluyen dos corridas animadas y dos en reposo, con la variación entre corridas reportada arriba. No hay interacción de usuario ni contenido externo.
- **VRAM:** no se midió memoria de GPU dedicada por proceso; en esta máquina Intel integrada no hay una métrica tipo `nvidia-smi`. El coste del driver que vive en buffers mapeados está dentro de RSS/PSS (parte puede quedar fuera en drivers GL).
- **Renders distintos:** BamboUI y GPUI tienen modelos de pintado, rasterizadores y runtimes distintos; esta comparativa mide el coste de la misma app en cada motor, no afirma cuál es universalmente mejor.


## Reproducir

```bash
# BamboUI (`bench/deep-tree`, commit 27b6659)
cd /home/julian/Documentos/Proyectos/BamboUI
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target bamboo_deep_tree_bench_example -j"$(nproc)"
BENCH_ANIM=1 ./build/bamboo_deep_tree_bench_example
BENCH_ANIM=0 ./build/bamboo_deep_tree_bench_example
BENCH_ANIM=1 BENCH_FPS=1 ./build/bamboo_deep_tree_bench_example

# GPUI (repo oficial; commit medido edf25d5)
cd /home/julian/Documentos/Proyectos/gpui
cargo build --release -p gpui --example deep_tree_bench
BENCH_ANIM=1 ./target/release/examples/deep_tree_bench
BENCH_ANIM=0 ./target/release/examples/deep_tree_bench
```

El ejemplo vive en `crates/gpui/examples/deep_tree_bench.rs` y se registró como `[[example]]` en `crates/gpui/Cargo.toml` (no toca el core de GPUI). Si la distribución no trae el enlace de desarrollo de `libxkbcommon-x11`, el crate `xkbcommon` necesita poder enlazar `libxkbcommon-x11.so` (por ejemplo con un symlink local hacia `libxkbcommon-x11.so.0` y `RUSTFLAGS="-L native=<ruta>"`).

Las corridas automatizadas de medición y verificación usaron un harness de
benchmark local (no incluido en este repositorio). Los scripts se ejecutaron de
forma secuencial (nunca en paralelo).

## Ver también

- [Guía de benchmarks de BamboUI](../../../guides/benchmarks.md) — fases de
  arranque, `BAMBOO_BENCH` y cómo interpretar el warm start.
- [BamboUI vs GPUI](gpui.md) — comparativa v1 con la escena de dashboard plano.
- [BamboUI vs GPUI (v2)](gpui_02.md) — comparativa v2 con paint-only y
  selección de ICD Vulkan en BamboUI.
- [Arquitectura: Renderer](../../../architecture/renderer.md) — pipeline GPU de
  BamboUI.
