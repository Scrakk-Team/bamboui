---
title: "BamboUI vs iced — árbol profundo"
group: benchmarks
order: 31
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

> 🌐 [Read in English](../../../../en/benchmarks/vs/iced/iced_03.md)

# BamboUI vs iced — árbol profundo

Comparación real entre **BamboUI** (C++20, Dawn/WebGPU sobre Vulkan) y **iced**
corriendo **la misma app de árbol profundo** en la misma máquina y sesión X11.
Esta página es la continuación v3 de [BamboUI vs iced](iced.md): en lugar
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
| Tiempo hasta ventana visible | **BamboUI** | 309,8 ms vs 644,0 ms (iced usa 2,08× el tiempo de BamboUI) |
| Tiempo hasta primer render | **BamboUI** | 44,2 ms vs 155,9 ms (iced/BamboUI = 3,53×) |
| CPU de inicialización hasta visible | **BamboUI** | 0,13 s vs 0,44 s (iced/BamboUI = 3,38×) |
| CPU en reposo (verificación) | Empate | 0,0 % vs 0,0 % (medianas de 12 muestras; ambos casi nulos) |
| CPU animando a 60 Hz (traza) | **iced** | 27,5 % vs 12,0 % (traza 12 s; ratio 0,44×) |
| FPS animando (verificación) | Empate | 59,7 fps vs 60,0 fps (mediana de muestras en régimen) |
| RAM residente (RSS, animada) | **BamboUI** | 53,6 MiB vs 127,3 MiB (iced usa 2,38× el RSS de BamboUI) |
| RAM real compartida (PSS, animada) | **BamboUI** | 44,8 MiB vs 72,4 MiB (iced usa 1,62× el PSS de BamboUI) |
| RAM anónima / privada sucia | **BamboUI** | 25,1 vs 32,5 MiB anónima (1,29×); 25,3 vs 32,5 MiB sucia privada (1,28×) |
| Memoria virtual total (`VmSize`) | **BamboUI** | 737,8 vs 1069,9 MiB (iced usa 1,45×) |
| Tamaño en disco (app + librería) | **iced** | ~27,7 MiB vs ~23,4 MiB (iced/BamboUI = 0,85×) |
| Hilos del proceso | **BamboUI** | 8/8 vs 12/11 (reposo/animación) |

En esta escena de árbol profundo (383 elementos y layout dinámico por tick), **BamboUI** y **iced** quedan comparados con las mismas fórmulas y condiciones de sesión. La tabla superior resume los ganadores reales; el detalle de cada métrica está en las secciones siguientes y las diferencias de backend, tipografía e implementación se detallan en [Limitaciones](#limitaciones-y-honestidad-sobre-la-medición).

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
| Compilador Rust | rustc 1.97.0 (2d8144b78 2026-07-07) / cargo 1.97.0 (c980f4866 2026-06-30) |
| Build BamboUI | CMake `Release`, target `bamboo_deep_tree_bench_example` (rama `bench/deep-tree`, commit `27b6659`) |
| Build iced | `cargo build --release -p iced_deep_tree_bench` (commit `1778a67`) |
| Backend gráfico | OpenGL 4.2 hardware (Mesa 25.2.8, Intel HD Graphics 2500) vía `iced_wgpu` 0.15.0-dev con `Backend::Hardware(Api::OpenGL)`; MSAAx4 activo; BamboUI usa Dawn/WebGPU sobre Vulkan |
| Afinidad de CPU | Sin `taskset` |
| Carga de fondo | `loadavg` 1,97, 4,82, 6,50 al inicio y 1,59, 3,85, 5,97 al final (1/5/15 min: 1,97/4,82/6,50 → 1,59/3,85/5,97) |

La máquina es un escritorio activo (Xorg, Mutter y aplicaciones de fondo).
Las dos apps se midieron de forma secuencial en la misma sesión; los datos
sirven para comparar **BamboUI contra iced** en estas condiciones, no como
valores absolutos de una máquina aislada.

## Apps comparadas

Las dos apps renderizan la **misma escena determinista de árbol profundo**:

- Ventana de **1080×760** y título `"BamboUI Deep Tree Benchmark"` /
  `"iced Deep Tree Benchmark"`.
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
| iced | `iced/examples/deep_tree_bench/{Cargo.toml,src/main.rs}` (ejemplo nuevo, sin tocar el core) | Rust release, `cargo build --release -p iced_deep_tree_bench` | 23936,3 KB (23,4 MiB), enlazado estáticamente | 383 elementos de árbol · 13 niveles · **60,0 fps** (mediana) |

- **Implementación iced:** a diferencia del ejemplo plano anterior, esta app usa un árbol de widgets real construido recursivamente con `Container`/`Row`/`Column`/`Text`/`ProgressBar`, estilos `container::Style` (borde/radio/fondo) y pesos `Length::FillPortion`. No usa `canvas`. Cada tick reconstruye el `Element` completo de 383 elementos y iced aplica su diff/retained layout al árbol.

- **Backend elegido en iced:** `iced_wgpu` construye la instancia de `wgpu` 30 con `InstanceFlags::empty()` en `wgpu/src/window/compositor.rs` y no expone un ajuste público para `ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER`. En esta GPU, Mesa `hasvk` declara `conformanceVersion 0.0.0.0` y `wgpu` oculta el adaptador Vulkan hardware; forzar Vulkan solo dejaría `llvmpipe` (rasterizador software en CPU). Para no comparar hardware Vulkan contra software, la app selecciona `Backend::Hardware(Api::OpenGL)`, que usa el hardware Intel HD Graphics 2500 por OpenGL 4.2. Los logs de iced_wgpu muestran `Selected: AdapterInfo { name: "Mesa Intel(R) HD Graphics 2500 (IVB GT1)", driver_info: "4.2 (Core Profile) Mesa 25.2.8", backend: Gl }`.

- **Fuentes:** BamboUI usa Inter embebida con pesos reales. iced usa la fuente sans-serif del sistema vía cosmic-text/fontconfig (`Font::DEFAULT`), con pesos reales `Bold`/`Semibold`/`Medium`. La escena coincide en contenido, datos, colores y geometría, pero no es una comparación píxel a píxel del rasterizador de texto.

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

| Métrica | BamboUI | iced | Relación (iced/BamboUI) |
| --- | ---: | ---: | ---: |
| Spawn → ventana X visible (mediana) | 309,8 ms | 644,0 ms | 2,08× |
| Rango de 5 arranques | 284,2–395,7 ms | 618,8–682,2 ms | — |
| Primer render reportado (mediana) | 44,2 ms | 155,9 ms | 3,53× |
| Rango de primer render | 32,1–51,5 ms | 152,2–161,5 ms | — |
| CPU hasta ventana visible (mediana) | 0,13 s | 0,44 s | 3,38× |
| Rango CPU hasta visible | 0,12–0,14 s | 0,44–0,46 s | — |

### Muestras individuales

| Run | BamboUI visible | BamboUI primer render | BamboUI CPU | iced visible | iced primer render | iced CPU |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 395,7 ms | 32,1 ms | 0,12 s | 644,0 ms | 161,5 ms | 0,44 s |
| 2 | 319,8 ms | 48,4 ms | 0,12 s | 618,8 ms | 155,9 ms | 0,44 s |
| 3 | 300,3 ms | 44,2 ms | 0,13 s | 636,9 ms | 152,2 ms | 0,46 s |
| 4 | 309,8 ms | 43,2 ms | 0,13 s | 682,2 ms | 156,6 ms | 0,46 s |
| 5 | 284,2 ms | 51,5 ms | 0,14 s | 662,1 ms | 152,7 ms | 0,44 s |

En esta escena y máquina, BamboUI mostró la ventana visible en mediana 309,8 ms frente a 644,0 ms de iced (relación iced/BamboUI = 2,08×); el primer render marcó 44,2 ms frente a 155,9 ms (relación 3,53×), y la CPU hasta visible fue 0,13 s frente a 0,44 s (relación 3,38×). Los rangos de 5 arranques están en la tabla; el arranque es warm start.

## CPU

| Modo | BamboUI | iced |
| --- | ---: | ---: |
| Reposo, muestra de 5 s (corrida 1) | 0,0 % (0,00 s CPU) | 0,0 % (0,00 s CPU) |
| Reposo, muestra de 5 s (corrida 2) | 0,2 % (0,01 s CPU) | 0,0 % (0,00 s CPU) |
| CPU total desde el lanzamiento en reposo (corrida 1 / 2) | 0,15 s / 0,17 s | 0,52 s / 0,44 s |
| Animación 60 Hz, muestra de 5 s (corrida 1) | 28,6 % (1,43 s CPU) | 13,6 % (0,68 s CPU) |
| Animación 60 Hz, muestra de 5 s (corrida 2) | 27,6 % (1,38 s CPU) | 13,0 % (0,65 s CPU) |
| CPU total desde el lanzamiento en animación (corrida 1 / 2) | 2,50 s / 2,43 s | 1,55 s / 1,55 s |
| Hilos del proceso (reposo / animación) | 8 / 8 | 12 / 11 |

### Traza continua de 12 s a 60 Hz

Valores en % de un núcleo, una muestra por segundo:

- **BamboUI:** `29,0, 29,0, 26,0, 26,0, 29,0, 26,0, 27,0, 32,0, 28,0, 27,0, 30,0, 27,0` → rango 26,0–32,0 %, mediana 27,5 %.
- **iced:** `11,0, 13,0, 11,0, 12,0, 11,0, 12,0, 12,0, 12,0, 12,0, 11,0, 12,0, 12,0` → rango 11,0–13,0 %, mediana 12,0 %.

En la traza de 12 s, la mediana de CPU de iced fue 12,0 % frente a 27,5 % de BamboUI (relación iced/BamboUI = 0,44×). Las muestras de 5 s dieron 27,6–28,6 % en BamboUI y 13,0–13,6 % en iced. En reposo, la verificación de 12 muestras de 1 s dio mediana 0,0 % en BamboUI y 0,0 % en iced; las capturas al inicio y al final de esos 12 s fueron idénticas byte a byte en ambas apps (BamboUI: `True`, iced: `True`).

### FPS verificados (animación 60 Hz)

La verificación de FPS con `BENCH_ANIM=1 BENCH_FPS=1` (6 s, descartando la primera muestra de calentamiento) dio en BamboUI mediana 59,7 fps (rango 59,6–59,8; muestras en régimen: `59,7, 59,7, 59,8, 59,6, 59,8`) y en iced mediana 60,0 fps (rango 60,0–60,1; muestras en régimen: `60,0, 60,0, 60,1, 60,0, 60,0`). El objetivo de la escena era ~60 fps con 383 elementos; los valores reales están en esta tabla.

## Memoria RAM completa

Todos los valores están en **kB** y en **MiB** (`kB / 1024`) para la app
animada en régimen estable (corrida 1). La columna de relación es
`iced / BamboUI`.

### `/proc/<pid>/status`

| Métrica | BamboUI | iced | Relación | Qué mide |
| --- | ---: | ---: | ---: | --- |
| `VmPeak` | 737,8 MiB (755548 kB) | 1100,0 MiB (1126428 kB) | 1,49× | Pico de memoria virtual del proceso |
| `VmSize` | 737,8 MiB (755548 kB) | 1069,9 MiB (1095564 kB) | 1,45× | Tamaño actual de memoria virtual |
| `VmLck` | 0 kB | 0 kB | — | Páginas bloqueadas en RAM |
| `VmPin` | 0 kB | 0 kB | — | Páginas pinneadas |
| `VmHWM` | 53,6 MiB (54868 kB) | 127,3 MiB (130332 kB) | 2,38× | Pico de memoria residente (high-water mark) |
| `VmRSS` | 53,6 MiB (54868 kB) | 127,3 MiB (130332 kB) | 2,38× | Memoria residente actual |
| `RssAnon` | 25,1 MiB (25716 kB) | 32,5 MiB (33284 kB) | 1,29× | Páginas anónimas residentes (heap/stack) |
| `RssFile` | 27,2 MiB (27892 kB) | 94,8 MiB (97040 kB) | 3,48× | Páginas de archivos mapeados (código, libs, datos) |
| `RssShmem` | 1,2 MiB (1260 kB) | 8 kB | 0,01× | Páginas de memoria compartida (shmem) |
| `VmData` | 105,0 MiB (107548 kB) | 60,3 MiB (61780 kB) | 0,57× | Segmento de datos + heap + stack virtual |
| `VmStk` | 132 kB | 132 kB | 1,00× | Stack mapeado |
| `VmExe` | 12 kB | 11,8 MiB (12084 kB) | 1007,00× | Segmento de texto ejecutable del binario |
| `VmLib` | 42,0 MiB (42988 kB) | 226,3 MiB (231696 kB) | 5,39× | Código de librerías compartidas mapeadas |
| `VmPTE` | 336 kB | 728 kB | 2,17× | Page table entries |
| `VmSwap` | 0 kB | 0 kB | — | Memoria en swap |
| `HugetlbPages` | 0 kB | 0 kB | — | Páginas huge de hugetlbfs |

### `/proc/<pid>/smaps_rollup`

| Métrica | BamboUI | iced | Relación | Qué mide |
| --- | ---: | ---: | ---: | --- |
| `Rss` | 53,6 MiB (54868 kB) | 127,3 MiB (130332 kB) | 2,38× | Residente total |
| `Pss` | 44,8 MiB (45889 kB) | 72,4 MiB (74185 kB) | 1,62× | Residente proporcional (RAM real compartida) |
| `Pss_Dirty` | 25,4 MiB (25984 kB) | 32,5 MiB (33288 kB) | 1,28× | PSS de páginas sucias |
| `Pss_Anon` | 25,1 MiB (25716 kB) | 32,5 MiB (33284 kB) | 1,29× | PSS de memoria anónima |
| `Pss_File` | 18,7 MiB (19125 kB) | 39,9 MiB (40897 kB) | 2,14× | PSS de páginas de archivo |
| `Pss_Shmem` | 1,0 MiB (1047 kB) | 4 kB | 0,00× | PSS de memoria compartida |
| `Shared_Clean` | 9,4 MiB (9576 kB) | 75,3 MiB (77104 kB) | 8,05× | Páginas compartidas limpias |
| `Shared_Dirty` | 108 kB | 8 kB | 0,07× | Páginas compartidas sucias |
| `Private_Clean` | 18,8 MiB (19244 kB) | 19,5 MiB (19936 kB) | 1,04× | Páginas privadas limpias |
| `Private_Dirty` | 25,3 MiB (25940 kB) | 32,5 MiB (33284 kB) | 1,28× | Páginas privadas sucias |
| `Referenced` | 53,6 MiB (54868 kB) | 127,3 MiB (130332 kB) | 2,38× | Páginas referenciadas por la MMU |
| `Anonymous` | 25,1 MiB (25716 kB) | 32,5 MiB (33284 kB) | 1,29× | Memoria anónima residente |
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

| Campo | BamboUI | iced | Relación | Qué mide |
| --- | ---: | ---: | ---: | --- |
| `size` | 737,8 MiB (755548 kB) | 1069,9 MiB (1095564 kB) | 1,45× | Tamaño virtual total |
| `resident` | 53,6 MiB (54868 kB) | 127,3 MiB (130332 kB) | 2,38× | Residente |
| `shared` | 28,5 MiB (29152 kB) | 94,8 MiB (97048 kB) | 3,33× | Compartido |
| `text` | 12 kB | 11,8 MiB (12084 kB) | 1007,00× | Texto ejecutable |
| `lib` | 0 kB | 0 kB | — | Librerías |
| `data` | 105,2 MiB (107680 kB) | 60,5 MiB (61912 kB) | 0,57× | Datos + stack |
| `dt` | 0 kB | 0 kB | — | Páginas sucias |

**Variación entre las dos corridas animadas:** en la corrida 2, BamboUI movió `VmRSS` +64 kB, `Pss` +146 kB, `RssAnon` +136 kB, `Private_Dirty` +184 kB; iced movió `VmRSS` +272 kB, `Pss` +249 kB, `RssAnon` -40 kB, `Private_Dirty` -40 kB.

### Memoria en reposo

Medición con `BENCH_ANIM=0` tras 3 s de asentamiento:

| Métrica | BamboUI | iced |
| --- | ---: | ---: |
| `VmRSS` (corrida 1) | 35,8 MiB (36676 kB) | 127,7 MiB (130804 kB) |
| `Pss` (corrida 1) | 27,0 MiB (27672 kB) | 72,7 MiB (74445 kB) |
| `RssAnon` (corrida 1) | 7,3 MiB (7484 kB) | 32,5 MiB (33244 kB) |
| `Private_Dirty` (corrida 1) | 7,5 MiB (7656 kB) | 32,5 MiB (33244 kB) |
| Repetición `VmRSS` (corrida 2) | 35,8 MiB (36680 kB) | 127,3 MiB (130344 kB) |
| Repetición `Pss` (corrida 2) | 27,1 MiB (27705 kB) | 72,4 MiB (74150 kB) |
| Repetición `RssAnon` (corrida 2) | 7,4 MiB (7528 kB) | 32,5 MiB (33252 kB) |
| Repetición `Private_Dirty` (corrida 2) | 7,5 MiB (7700 kB) | 32,5 MiB (33252 kB) |
| Hilos (reposo) | 8 | 12 |

La verificación de capturas idle (12 s) confirmó que no hay repintados
periódicos: hashes inicial/final idénticos en BamboUI (True)
y iced (True); CPU mediana de la verificación
0,0 % y 0,0 %.

### Tamaño en disco y otros datos

| Dato | BamboUI | iced |
| --- | ---: | ---: |
| Ejecutable de la app | 28,0 KB (0,0 MiB) | 23936,3 KB (23,4 MiB) |
| Librería principal | `libbamboo.so` 28288,2 KB (27,6 MiB) | Enlazada estáticamente en el binario |
| App + librería principal | ~28316,2 KB (27,7 MiB) | 23936,3 KB (23,4 MiB) |
| Dependencias dinámicas (`ldd`) | `libbamboo.so`, `libstdc++`, `libssl`, `libcrypto`, `libicuuc`, `libicudata`, `libc` | `libgcc_s`, `libm`, `libc` (más libs GL/X11 del sistema en runtime) |
| Hilos (`Threads`) | 8 en reposo, 8 animando | 12 en reposo, 11 animando |

## Lectura de los resultados

- **Inicialización:** BamboUI marcó ventana visible en 309,8 ms (rango 284,2–395,7 ms) y primer render en 44,2 ms; iced marcó 644,0 ms y 155,9 ms respectivamente.
- **Reposo:** ambas apps son event-driven con `BENCH_ANIM=0`; medianas de CPU en la verificación de 12 s: 0,0 % (BamboUI) y 0,0 % (iced). Capturas inicial/final idénticas: BamboUI=True, iced=True.
- **Animación 60 Hz y FPS:** la traza de CPU da 27,5 % vs 12,0 % (BamboUI vs iced; relación 0,44×); la verificación de FPS da 59,7 fps vs 60,0 fps. BamboUI reconstruye y hace layout completo en cada tick (sin paint-only); iced reconstruye su árbol de la forma descrita arriba.
- **RAM:** BamboUI usa 53,6 MiB RSS animada frente a 127,3 MiB de iced (2,38×), y 44,8 MiB PSS frente a 72,4 MiB (1,62×). En memoria anónima: 25,1 vs 32,5 MiB (1,29×); `Private_Dirty`: 25,3 vs 32,5 MiB (1,28×).
- **Memoria virtual y disco:** `VmSize` 737,8 vs 1069,9 MiB (1,45×); app + librería ~27,7 MiB en BamboUI frente a ~23,4 MiB en iced (relación 0,85×).
- **Hilos:** 8 en reposo / 8 animando en BamboUI; 12 / 11 en iced.

## Limitaciones y honestidad sobre la medición

- **Escena y nodos:** ambos renderizan la misma escena semántica de 383 elementos de árbol (255 contenedores internos + 32 hojas con texto y barra, más 7 nodos de cabecera; BamboUI cuenta 391 nodos con su raíz interna). La profundidad es 12 aristas (13 niveles), con 5 niveles de ramificación binaria y 7 de cadena unaria. Los contenedores internos usan padding 1 px y gap dinámico 2–4 px; **solo las profundidades 0 y 6 (cada sexto nivel) llevan borde/radio sin relleno** y las hojas llevan fondo+borde+radio, para evitar que las capas apiladas de borde a pantalla completa saturen el GPU integrado (HD 2500) en Rune/iced/GPUI y bajen de 60 fps. El resto de contenedores son transparentes pero siguen participando en el layout flex.
- **Layout y animación:** en cada tick se incrementa `frame`; cambian los gaps de los contenedores binarios, los pesos `grow` 5↔6 de los hijos y el ancho de la barra de progreso (`progress` 0–100%) de las 32 hojas; además rotan 4 hojas activas por tick (`i % 8 == frame % 8`) cuyo texto `Lnnn vvv` avanza con `value += 1 + i%7` (las demás conservan su valor hasta que les toca). BamboUI lo hace con `request_repaint()` normal (rebuild + layout completo, sin `request_paint` ni updates paint-only); egui reconstruye su árbol inmediato con Uis/Frames/Labels/ProgressBar; iced aplica diff a su árbol de widgets; GPUI regenera sus `Div`; Rune reconstruye sus `El`. Las fórmulas de datos y colores son idénticas, pero los motores de layout/pintado y las fuentes difieren.
- **Ajuste de la escena (de 64 a 32 hojas):** antes de fijar la escena final se probó una variante de 64 hojas / 703 nodos con las 64 hojas cambiando texto en cada tick. BamboUI y egui sostenían ~60 fps, pero en esta i3-3240/HD2500 las apps idiomáticas de Rune/iced/GPUI quedaban muy por debajo de 60 fps en pruebas exploratorias (Rune ~10 fps por shaping de 64 textos dinámicos y bordes redondeados; iced/GPUI ~25 fps). Se redujo la ramificación a 32 hojas / 383 nodos (misma profundidad 12) y se limitó el cambio de texto a 4 hojas activas por tick (todas las barras de progreso, gaps y pesos grow siguen cambiando cada tick). La escena reportada en este documento es la de 383 nodos; no se debe leer como que el árbol de 703 nodos corre a 60 fps en todas las librerías.
- **Caché caliente:** los datos son warm start (shaders/pipelines y caché de fuentes calientes). La primera apertura en frío puede ser más lenta. Las tablas usan 5 corridas de arranque y muestras posteriores en régimen.
- **Carga de fondo y PSS compartido:** el escritorio tenía Xorg, Mutter y aplicaciones de fondo (Spotify, Discord, rustcord); el `loadavg` fue 1,97, 4,82, 6,50 al inicio y 1,59, 3,85, 5,97 al final (1/5/15 min: 1,97/4,82/6,50 → 1,59/3,85/5,97). Cada script de benchmark midió BamboUI y iced de forma secuencial dentro de la misma sesión; los scripts de las 4 librerías se ejecutaron uno a uno, nunca en paralelo. No se usó `taskset` ni entorno aislado. No mezcles PSS absolutos entre sesiones; dentro de cada par la comparación es válida.
- **Backend y APIs distintas:** OpenGL 4.2 hardware (Mesa 25.2.8, Intel HD Graphics 2500) vía `iced_wgpu` 0.15.0-dev con `Backend::Hardware(Api::OpenGL)`; MSAAx4 activo; BamboUI usa Dawn/WebGPU sobre Vulkan. Esto afecta CPU/GPU/RAM y FPS; no todo se puede atribuir al framework de UI.
- **Backend elegido en iced:** `iced_wgpu` construye la instancia de `wgpu` 30 con `InstanceFlags::empty()` en `wgpu/src/window/compositor.rs` y no expone un ajuste público para `ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER`. En esta GPU, Mesa `hasvk` declara `conformanceVersion 0.0.0.0` y `wgpu` oculta el adaptador Vulkan hardware; forzar Vulkan solo dejaría `llvmpipe` (rasterizador software en CPU). Para no comparar hardware Vulkan contra software, la app selecciona `Backend::Hardware(Api::OpenGL)`, que usa el hardware Intel HD Graphics 2500 por OpenGL 4.2. Los logs de iced_wgpu muestran `Selected: AdapterInfo { name: "Mesa Intel(R) HD Graphics 2500 (IVB GT1)", driver_info: "4.2 (Core Profile) Mesa 25.2.8", backend: Gl }`.
- **Fuentes:** BamboUI usa Inter embebida con pesos reales. iced usa la fuente sans-serif del sistema vía cosmic-text/fontconfig (`Font::DEFAULT`), con pesos reales `Bold`/`Semibold`/`Medium`. La escena coincide en contenido, datos, colores y geometría, pero no es una comparación píxel a píxel del rasterizador de texto.
- **Backend distinto en iced (OpenGL vs Vulkan):** BamboUI usa Dawn/WebGPU sobre Vulkan e iced usa `wgpu` sobre OpenGL; no es el mismo API ni el mismo driver, y iced mantiene MSAAx4 activo por defecto mientras BamboUI usa antialiasing analítico SDF. No se modificó el core de iced.
- **Coste del árbol de widgets iced:** esta escena iced reconstruye y hace diff de 383 widgets por frame (frente al canvas plano del benchmark anterior). El coste medido incluye ese trabajo de árbol de widgets real; un diseño con widgets persistentes/componentes o un canvas con layout propio sería otra comparativa.
- **Verificación de animación y FPS:** el script de verificación comprobó capturas idle idénticas al inicio/final (12 s) y tres capturas animadas separadas ~1 s; además ejecutó una corrida de 6 s con `BENCH_ANIM=1 BENCH_FPS=1`, descartó la primera muestra (calentamiento) y reportó la mediana del resto. El contador de frame visible en las capturas avanza en ambas apps. Las cifras de CPU son estables en las dos muestras de 5 s y en la traza de 12 s, con la variación de `loadavg` indicada.
- **Memoria y CPU instantáneas:** las cifras son muestras de régimen; se incluyen dos corridas animadas y dos en reposo, con la variación entre corridas reportada arriba. No hay interacción de usuario ni contenido externo.
- **VRAM:** no se midió memoria de GPU dedicada por proceso; en esta máquina Intel integrada no hay una métrica tipo `nvidia-smi`. El coste del driver que vive en buffers mapeados está dentro de RSS/PSS (parte puede quedar fuera en drivers GL).
- **Renders distintos:** BamboUI y iced tienen modelos de pintado, rasterizadores y runtimes distintos; esta comparativa mide el coste de la misma app en cada motor, no afirma cuál es universalmente mejor.


## Reproducir

```bash
# BamboUI (`bench/deep-tree`, commit 27b6659)
cd /home/julian/Documentos/Proyectos/BamboUI
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target bamboo_deep_tree_bench_example -j"$(nproc)"
BENCH_ANIM=1 ./build/bamboo_deep_tree_bench_example
BENCH_ANIM=0 ./build/bamboo_deep_tree_bench_example
BENCH_ANIM=1 BENCH_FPS=1 ./build/bamboo_deep_tree_bench_example

# iced (repo oficial; commit medido 1778a67)
cd /home/julian/Documentos/Proyectos/iced
cargo build --release -p iced_deep_tree_bench
BENCH_ANIM=1 ./target/release/iced_deep_tree_bench
BENCH_ANIM=0 ./target/release/iced_deep_tree_bench
```

El crate de iced vive en `examples/deep_tree_bench/` dentro del repo `https://github.com/iced-rs/iced.git` (no toca el core). Usa las features por defecto más `advanced` y `tokio`; el backend GL hardware (`Backend::Hardware(Api::OpenGL)`) está configurado en `examples/deep_tree_bench/src/main.rs`. El temporizador de 60 Hz usa `iced::time::every(16_667 µs)` como suscripción.

Las corridas automatizadas de medición y verificación usaron un harness de
benchmark local (no incluido en este repositorio). Los scripts se ejecutaron de
forma secuencial (nunca en paralelo).

## Ver también

- [Guía de benchmarks de BamboUI](../../../guides/benchmarks.md) — fases de
  arranque, `BAMBOO_BENCH` y cómo interpretar el warm start.
- [BamboUI vs iced](iced.md) — comparativa v1 con la escena de dashboard plano.
- [BamboUI vs iced (v2)](iced_02.md) — comparativa v2 con paint-only y
  selección de ICD Vulkan en BamboUI.
- [Arquitectura: Renderer](../../../architecture/renderer.md) — pipeline GPU de
  BamboUI.
