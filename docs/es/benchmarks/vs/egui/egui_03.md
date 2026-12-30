---
title: "BamboUI vs egui — árbol profundo"
group: benchmarks
order: 11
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

> 🌐 [Read in English](../../../../en/benchmarks/vs/egui/egui_03.md)

# BamboUI vs egui — árbol profundo

Comparación real entre **BamboUI** (C++20, Dawn/WebGPU sobre Vulkan) y **egui**
corriendo **la misma app de árbol profundo** en la misma máquina y sesión X11.
Esta página es la continuación v3 de [BamboUI vs egui](egui.md): en lugar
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
| Tiempo hasta ventana visible | **BamboUI** | 292,2 ms vs 436,1 ms (egui usa 1,49× el tiempo de BamboUI) |
| Tiempo hasta primer render | **BamboUI** | 41,7 ms vs 156,8 ms (egui/BamboUI = 3,76×) |
| CPU de inicialización hasta visible | **BamboUI** | 0,13 s vs 0,33 s (egui/BamboUI = 2,54×) |
| CPU en reposo (verificación) | Empate | 0,0 % vs 0,0 % (medianas de 12 muestras; ambos casi nulos) |
| CPU animando a 60 Hz (traza) | Empate | 28,5 % vs 28,0 % (traza 12 s; ratio 0,98×) |
| FPS animando (verificación) | Empate | 59,7 fps vs 60,0 fps (mediana de muestras en régimen) |
| RAM residente (RSS, animada) | **BamboUI** | 53,6 MiB vs 139,8 MiB (egui usa 2,61× el RSS de BamboUI) |
| RAM real compartida (PSS, animada) | **BamboUI** | 44,8 MiB vs 80,4 MiB (egui usa 1,79× el PSS de BamboUI) |
| RAM anónima / privada sucia | **BamboUI** | 25,1 vs 29,7 MiB anónima (1,18×); 25,3 vs 29,9 MiB sucia privada (1,18×) |
| Memoria virtual total (`VmSize`) | **BamboUI** | 737,9 vs 1330,8 MiB (egui usa 1,80×) |
| Tamaño en disco (app + librería) | **egui** | ~27,7 MiB vs ~21,0 MiB (egui/BamboUI = 0,76×) |
| Hilos del proceso | **BamboUI** | 8/8 vs 9/10 (reposo/animación) |

En esta escena de árbol profundo (383 elementos y layout dinámico por tick), **BamboUI** y **egui** quedan comparados con las mismas fórmulas y condiciones de sesión. La tabla superior resume los ganadores reales; el detalle de cada métrica está en las secciones siguientes y las diferencias de backend, tipografía e implementación se detallan en [Limitaciones](#limitaciones-y-honestidad-sobre-la-medición).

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
| Compilador Rust | rustc 1.95.0 (59807616e 2026-04-14) / cargo 1.95.0 (f2d3ce0bd 2026-03-21) |
| Build BamboUI | CMake `Release`, target `bamboo_deep_tree_bench_example` (rama `bench/deep-tree`, commit `27b6659`) |
| Build egui | `cargo build --release -p egui_deep_tree_bench` (commit `74e4dac`) |
| Backend gráfico | Vulkan vía `wgpu` 30 en egui/eframe (con `Backends::VULKAN` y `ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER` para Ivy Bridge); Dawn/WebGPU sobre Vulkan en BamboUI |
| Afinidad de CPU | Sin `taskset` |
| Carga de fondo | `loadavg` 3,16, 6,89, 7,38 al inicio y 2,43, 5,64, 6,88 al final (1/5/15 min: 3,16/6,89/7,38 → 2,43/5,64/6,88) |

La máquina es un escritorio activo (Xorg, Mutter y aplicaciones de fondo).
Las dos apps se midieron de forma secuencial en la misma sesión; los datos
sirven para comparar **BamboUI contra egui** en estas condiciones, no como
valores absolutos de una máquina aislada.

## Apps comparadas

Las dos apps renderizan la **misma escena determinista de árbol profundo**:

- Ventana de **1080×760** y título `"BamboUI Deep Tree Benchmark"` /
  `"egui Deep Tree Benchmark"`.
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
| egui | `egui/examples/deep_tree_bench/{Cargo.toml,src/main.rs}` (ejemplo nuevo, sin tocar el core) | Rust release, `cargo build --release -p egui_deep_tree_bench` | 21538,9 KB (21,0 MiB), enlazado estáticamente | 383 elementos de árbol · 13 niveles · **60,0 fps** (mediana) |

- **Implementación egui:** la app usa widgets y layout idiomáticos de egui: `egui::Frame` anidados (padding, borde, radio), `Ui::allocate_ui_with_layout` para repartir los hijos con los mismos pesos flex, `Label` con `RichText` y `ProgressBar` por hoja. No hay una escena plana de `Painter`; solo se pinta el fondo de la ventana con `rect_filled`. El árbol completo de 383 elementos se reconstruye en cada frame en modo inmediato.

- **Backend elegido en egui:** `eframe` con el renderer `wgpu` por defecto. En esta GPU, `wgpu` oculta el adaptador Vulkan de Ivy Bridge porque Mesa `hasvk` declara `conformanceVersion 0.0.0.0`; sin configuración adicional caería a OpenGL o a llvmpipe (Vulkan software). La app fuerza `Backends::VULKAN` y `InstanceFlags::ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER` en `examples/deep_tree_bench/src/main.rs` para usar el mismo hardware Vulkan que BamboUI (Intel HD Graphics 2500, Mesa 25.2.8). Los logs de arranque muestran `BENCH_BACKEND` con el adaptador Intel Vulkan.

- **Tipografía:** BamboUI renderiza con Inter embebida y pesos reales; egui usa su fuente proporcional embebida por defecto (Ubuntu-Light) más fallback del sistema. En egui 0.38 `FontId` no lleva eje de peso, así que los estilos `strong`/`semibold` se aproximan con el estilo de texto de egui. La escena coincide en contenido, datos, colores, geometría y fórmulas, pero no es una comparación píxel a píxel del rasterizador de texto.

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

| Métrica | BamboUI | egui | Relación (egui/BamboUI) |
| --- | ---: | ---: | ---: |
| Spawn → ventana X visible (mediana) | 292,2 ms | 436,1 ms | 1,49× |
| Rango de 5 arranques | 275,9–295,3 ms | 386,2–464,9 ms | — |
| Primer render reportado (mediana) | 41,7 ms | 156,8 ms | 3,76× |
| Rango de primer render | 40,9–47,7 ms | 134,4–185,4 ms | — |
| CPU hasta ventana visible (mediana) | 0,13 s | 0,33 s | 2,54× |
| Rango CPU hasta visible | 0,13–0,14 s | 0,31–0,34 s | — |

### Muestras individuales

| Run | BamboUI visible | BamboUI primer render | BamboUI CPU | egui visible | egui primer render | egui CPU |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 282,5 ms | 41,3 ms | 0,13 s | 464,9 ms | 185,4 ms | 0,34 s |
| 2 | 292,9 ms | 47,7 ms | 0,13 s | 440,9 ms | 134,4 ms | 0,31 s |
| 3 | 292,2 ms | 44,1 ms | 0,13 s | 436,1 ms | 156,8 ms | 0,33 s |
| 4 | 295,3 ms | 41,7 ms | 0,14 s | 404,9 ms | 161,0 ms | 0,33 s |
| 5 | 275,9 ms | 40,9 ms | 0,13 s | 386,2 ms | 143,7 ms | 0,33 s |

En esta escena y máquina, BamboUI mostró la ventana visible en mediana 292,2 ms frente a 436,1 ms de egui (relación egui/BamboUI = 1,49×); el primer render marcó 41,7 ms frente a 156,8 ms (relación 3,76×), y la CPU hasta visible fue 0,13 s frente a 0,33 s (relación 2,54×). Los rangos de 5 arranques están en la tabla; el arranque es warm start.

## CPU

| Modo | BamboUI | egui |
| --- | ---: | ---: |
| Reposo, muestra de 5 s (corrida 1) | 0,2 % (0,01 s CPU) | 0,0 % (0,00 s CPU) |
| Reposo, muestra de 5 s (corrida 2) | 0,0 % (0,00 s CPU) | 0,0 % (0,00 s CPU) |
| CPU total desde el lanzamiento en reposo (corrida 1 / 2) | 0,14 s / 0,14 s | 0,32 s / 0,32 s |
| Animación 60 Hz, muestra de 5 s (corrida 1) | 27,6 % (1,38 s CPU) | 28,0 % (1,40 s CPU) |
| Animación 60 Hz, muestra de 5 s (corrida 2) | 28,0 % (1,40 s CPU) | 28,4 % (1,42 s CPU) |
| CPU total desde el lanzamiento en animación (corrida 1 / 2) | 2,45 s / 2,44 s | 2,65 s / 2,58 s |
| Hilos del proceso (reposo / animación) | 8 / 8 | 9 / 10 |

### Traza continua de 12 s a 60 Hz

Valores en % de un núcleo, una muestra por segundo:

- **BamboUI:** `29,0, 27,0, 26,0, 30,0, 28,0, 27,0, 30,0, 29,0, 26,0, 30,0, 29,0, 27,0` → rango 26,0–30,0 %, mediana 28,5 %.
- **egui:** `29,0, 26,0, 27,0, 30,0, 30,0, 27,0, 27,0, 30,0, 28,0, 27,0, 28,0, 32,0` → rango 26,0–32,0 %, mediana 28,0 %.

En la traza de 12 s, la mediana de CPU de egui fue 28,0 % frente a 28,5 % de BamboUI (relación egui/BamboUI = 0,98×). Las muestras de 5 s dieron 27,6–28,0 % en BamboUI y 28,0–28,4 % en egui. En reposo, la verificación de 12 muestras de 1 s dio mediana 0,0 % en BamboUI y 0,0 % en egui; las capturas al inicio y al final de esos 12 s fueron idénticas byte a byte en ambas apps (BamboUI: `True`, egui: `True`).

### FPS verificados (animación 60 Hz)

La verificación de FPS con `BENCH_ANIM=1 BENCH_FPS=1` (6 s, descartando la primera muestra de calentamiento) dio en BamboUI mediana 59,7 fps (rango 59,5–59,8; muestras en régimen: `59,8, 59,7, 59,7, 59,5, 59,8`) y en egui mediana 60,0 fps (rango 59,9–60,0; muestras en régimen: `60,0, 60,0, 60,0, 60,0, 59,9`). El objetivo de la escena era ~60 fps con 383 elementos; los valores reales están en esta tabla.

## Memoria RAM completa

Todos los valores están en **kB** y en **MiB** (`kB / 1024`) para la app
animada en régimen estable (corrida 1). La columna de relación es
`egui / BamboUI`.

### `/proc/<pid>/status`

| Métrica | BamboUI | egui | Relación | Qué mide |
| --- | ---: | ---: | ---: | --- |
| `VmPeak` | 737,9 MiB (755580 kB) | 1330,8 MiB (1362720 kB) | 1,80× | Pico de memoria virtual del proceso |
| `VmSize` | 737,9 MiB (755580 kB) | 1330,8 MiB (1362720 kB) | 1,80× | Tamaño actual de memoria virtual |
| `VmLck` | 0 kB | 0 kB | — | Páginas bloqueadas en RAM |
| `VmPin` | 0 kB | 0 kB | — | Páginas pinneadas |
| `VmHWM` | 53,6 MiB (54860 kB) | 139,8 MiB (143116 kB) | 2,61× | Pico de memoria residente (high-water mark) |
| `VmRSS` | 53,6 MiB (54860 kB) | 139,8 MiB (143116 kB) | 2,61× | Memoria residente actual |
| `RssAnon` | 25,1 MiB (25704 kB) | 29,7 MiB (30432 kB) | 1,18× | Páginas anónimas residentes (heap/stack) |
| `RssFile` | 27,2 MiB (27896 kB) | 107,3 MiB (109884 kB) | 3,94× | Páginas de archivos mapeados (código, libs, datos) |
| `RssShmem` | 1,2 MiB (1260 kB) | 2,7 MiB (2800 kB) | 2,22× | Páginas de memoria compartida (shmem) |
| `VmData` | 105,1 MiB (107584 kB) | 77,8 MiB (79628 kB) | 0,74× | Segmento de datos + heap + stack virtual |
| `VmStk` | 132 kB | 132 kB | 1,00× | Stack mapeado |
| `VmExe` | 12 kB | 12,0 MiB (12244 kB) | 1020,33× | Segmento de texto ejecutable del binario |
| `VmLib` | 42,0 MiB (42988 kB) | 266,0 MiB (272336 kB) | 6,34× | Código de librerías compartidas mapeadas |
| `VmPTE` | 344 kB | 908 kB | 2,64× | Page table entries |
| `VmSwap` | 0 kB | 0 kB | — | Memoria en swap |
| `HugetlbPages` | 0 kB | 0 kB | — | Páginas huge de hugetlbfs |

### `/proc/<pid>/smaps_rollup`

| Métrica | BamboUI | egui | Relación | Qué mide |
| --- | ---: | ---: | ---: | --- |
| `Rss` | 53,6 MiB (54860 kB) | 139,8 MiB (143116 kB) | 2,61× | Residente total |
| `Pss` | 44,8 MiB (45880 kB) | 80,4 MiB (82292 kB) | 1,79× | Residente proporcional (RAM real compartida) |
| `Pss_Dirty` | 25,4 MiB (25972 kB) | 29,9 MiB (30651 kB) | 1,18× | PSS de páginas sucias |
| `Pss_Anon` | 25,1 MiB (25704 kB) | 29,7 MiB (30432 kB) | 1,18× | PSS de memoria anónima |
| `Pss_File` | 18,7 MiB (19128 kB) | 48,9 MiB (50042 kB) | 2,62× | PSS de páginas de archivo |
| `Pss_Shmem` | 1,0 MiB (1047 kB) | 1,8 MiB (1817 kB) | 1,74× | PSS de memoria compartida |
| `Shared_Clean` | 9,4 MiB (9576 kB) | 80,4 MiB (82304 kB) | 8,59× | Páginas compartidas limpias |
| `Shared_Dirty` | 108 kB | 192 kB | 1,78× | Páginas compartidas sucias |
| `Private_Clean` | 18,8 MiB (19248 kB) | 29,3 MiB (30028 kB) | 1,56× | Páginas privadas limpias |
| `Private_Dirty` | 25,3 MiB (25928 kB) | 29,9 MiB (30592 kB) | 1,18× | Páginas privadas sucias |
| `Referenced` | 53,6 MiB (54860 kB) | 139,8 MiB (143116 kB) | 2,61× | Páginas referenciadas por la MMU |
| `Anonymous` | 25,1 MiB (25704 kB) | 29,7 MiB (30432 kB) | 1,18× | Memoria anónima residente |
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

| Campo | BamboUI | egui | Relación | Qué mide |
| --- | ---: | ---: | ---: | --- |
| `size` | 737,9 MiB (755580 kB) | 1330,8 MiB (1362720 kB) | 1,80× | Tamaño virtual total |
| `resident` | 53,6 MiB (54860 kB) | 139,8 MiB (143116 kB) | 2,61× | Residente |
| `shared` | 28,5 MiB (29156 kB) | 110,0 MiB (112684 kB) | 3,86× | Compartido |
| `text` | 12 kB | 12,0 MiB (12244 kB) | 1020,33× | Texto ejecutable |
| `lib` | 0 kB | 0 kB | — | Librerías |
| `data` | 105,2 MiB (107716 kB) | 77,9 MiB (79760 kB) | 0,74× | Datos + stack |
| `dt` | 0 kB | 0 kB | — | Páginas sucias |

**Variación entre las dos corridas animadas:** en la corrida 2, BamboUI movió `VmRSS` +104 kB, `Pss` +101 kB, `RssAnon` +112 kB, `Private_Dirty` +112 kB; egui movió `VmRSS` +68 kB, `Pss` +48 kB, `RssAnon` -84 kB, `Private_Dirty` -124 kB.

### Memoria en reposo

Medición con `BENCH_ANIM=0` tras 3 s de asentamiento:

| Métrica | BamboUI | egui |
| --- | ---: | ---: |
| `VmRSS` (corrida 1) | 35,7 MiB (36536 kB) | 138,8 MiB (142128 kB) |
| `Pss` (corrida 1) | 27,0 MiB (27680 kB) | 79,4 MiB (81292 kB) |
| `RssAnon` (corrida 1) | 7,3 MiB (7480 kB) | 28,6 MiB (29300 kB) |
| `Private_Dirty` (corrida 1) | 7,5 MiB (7648 kB) | 28,7 MiB (29388 kB) |
| Repetición `VmRSS` (corrida 2) | 35,8 MiB (36644 kB) | 138,7 MiB (142012 kB) |
| Repetición `Pss` (corrida 2) | 27,0 MiB (27668 kB) | 79,3 MiB (81200 kB) |
| Repetición `RssAnon` (corrida 2) | 7,3 MiB (7488 kB) | 28,6 MiB (29316 kB) |
| Repetición `Private_Dirty` (corrida 2) | 7,5 MiB (7660 kB) | 28,7 MiB (29404 kB) |
| Hilos (reposo) | 8 | 9 |

La verificación de capturas idle (12 s) confirmó que no hay repintados
periódicos: hashes inicial/final idénticos en BamboUI (True)
y egui (True); CPU mediana de la verificación
0,0 % y 0,0 %.

### Tamaño en disco y otros datos

| Dato | BamboUI | egui |
| --- | ---: | ---: |
| Ejecutable de la app | 28,0 KB (0,0 MiB) | 21538,9 KB (21,0 MiB) |
| Librería principal | `libbamboo.so` 28288,2 KB (27,6 MiB) | Enlazada estáticamente en el binario |
| App + librería principal | ~28316,2 KB (27,7 MiB) | 21538,9 KB (21,0 MiB) |
| Dependencias dinámicas (`ldd`) | `libbamboo.so`, `libstdc++`, `libssl`, `libcrypto`, `libicuuc`, `libicudata`, `libc` | `libgcc_s`, `libm`, `libc` (Vulkan se carga desde `wgpu`) |
| Hilos (`Threads`) | 8 en reposo, 8 animando | 9 en reposo, 10 animando |

## Lectura de los resultados

- **Inicialización:** BamboUI marcó ventana visible en 292,2 ms (rango 275,9–295,3 ms) y primer render en 41,7 ms; egui marcó 436,1 ms y 156,8 ms respectivamente.
- **Reposo:** ambas apps son event-driven con `BENCH_ANIM=0`; medianas de CPU en la verificación de 12 s: 0,0 % (BamboUI) y 0,0 % (egui). Capturas inicial/final idénticas: BamboUI=True, egui=True.
- **Animación 60 Hz y FPS:** la traza de CPU da 28,5 % vs 28,0 % (BamboUI vs egui; relación 0,98×); la verificación de FPS da 59,7 fps vs 60,0 fps. BamboUI reconstruye y hace layout completo en cada tick (sin paint-only); egui reconstruye su árbol de la forma descrita arriba.
- **RAM:** BamboUI usa 53,6 MiB RSS animada frente a 139,8 MiB de egui (2,61×), y 44,8 MiB PSS frente a 80,4 MiB (1,79×). En memoria anónima: 25,1 vs 29,7 MiB (1,18×); `Private_Dirty`: 25,3 vs 29,9 MiB (1,18×).
- **Memoria virtual y disco:** `VmSize` 737,9 vs 1330,8 MiB (1,80×); app + librería ~27,7 MiB en BamboUI frente a ~21,0 MiB en egui (relación 0,76×).
- **Hilos:** 8 en reposo / 8 animando en BamboUI; 9 / 10 en egui.

## Limitaciones y honestidad sobre la medición

- **Escena y nodos:** ambos renderizan la misma escena semántica de 383 elementos de árbol (255 contenedores internos + 32 hojas con texto y barra, más 7 nodos de cabecera; BamboUI cuenta 391 nodos con su raíz interna). La profundidad es 12 aristas (13 niveles), con 5 niveles de ramificación binaria y 7 de cadena unaria. Los contenedores internos usan padding 1 px y gap dinámico 2–4 px; **solo las profundidades 0 y 6 (cada sexto nivel) llevan borde/radio sin relleno** y las hojas llevan fondo+borde+radio, para evitar que las capas apiladas de borde a pantalla completa saturen el GPU integrado (HD 2500) en Rune/iced/GPUI y bajen de 60 fps. El resto de contenedores son transparentes pero siguen participando en el layout flex.
- **Layout y animación:** en cada tick se incrementa `frame`; cambian los gaps de los contenedores binarios, los pesos `grow` 5↔6 de los hijos y el ancho de la barra de progreso (`progress` 0–100%) de las 32 hojas; además rotan 4 hojas activas por tick (`i % 8 == frame % 8`) cuyo texto `Lnnn vvv` avanza con `value += 1 + i%7` (las demás conservan su valor hasta que les toca). BamboUI lo hace con `request_repaint()` normal (rebuild + layout completo, sin `request_paint` ni updates paint-only); egui reconstruye su árbol inmediato con Uis/Frames/Labels/ProgressBar; iced aplica diff a su árbol de widgets; GPUI regenera sus `Div`; Rune reconstruye sus `El`. Las fórmulas de datos y colores son idénticas, pero los motores de layout/pintado y las fuentes difieren.
- **Ajuste de la escena (de 64 a 32 hojas):** antes de fijar la escena final se probó una variante de 64 hojas / 703 nodos con las 64 hojas cambiando texto en cada tick. BamboUI y egui sostenían ~60 fps, pero en esta i3-3240/HD2500 las apps idiomáticas de Rune/iced/GPUI quedaban muy por debajo de 60 fps en pruebas exploratorias (Rune ~10 fps por shaping de 64 textos dinámicos y bordes redondeados; iced/GPUI ~25 fps). Se redujo la ramificación a 32 hojas / 383 nodos (misma profundidad 12) y se limitó el cambio de texto a 4 hojas activas por tick (todas las barras de progreso, gaps y pesos grow siguen cambiando cada tick). La escena reportada en este documento es la de 383 nodos; no se debe leer como que el árbol de 703 nodos corre a 60 fps en todas las librerías.
- **Caché caliente:** los datos son warm start (shaders/pipelines y caché de fuentes calientes). La primera apertura en frío puede ser más lenta. Las tablas usan 5 corridas de arranque y muestras posteriores en régimen.
- **Carga de fondo y PSS compartido:** el escritorio tenía Xorg, Mutter y aplicaciones de fondo (Spotify, Discord, rustcord); el `loadavg` fue 3,16, 6,89, 7,38 al inicio y 2,43, 5,64, 6,88 al final (1/5/15 min: 3,16/6,89/7,38 → 2,43/5,64/6,88). Cada script de benchmark midió BamboUI y egui de forma secuencial dentro de la misma sesión; los scripts de las 4 librerías se ejecutaron uno a uno, nunca en paralelo. No se usó `taskset` ni entorno aislado. No mezcles PSS absolutos entre sesiones; dentro de cada par la comparación es válida.
- **Backend y APIs distintas:** Vulkan vía `wgpu` 30 en egui/eframe (con `Backends::VULKAN` y `ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER` para Ivy Bridge); Dawn/WebGPU sobre Vulkan en BamboUI. Esto afecta CPU/GPU/RAM y FPS; no todo se puede atribuir al framework de UI.
- **Backend elegido en egui:** `eframe` con el renderer `wgpu` por defecto. En esta GPU, `wgpu` oculta el adaptador Vulkan de Ivy Bridge porque Mesa `hasvk` declara `conformanceVersion 0.0.0.0`; sin configuración adicional caería a OpenGL o a llvmpipe (Vulkan software). La app fuerza `Backends::VULKAN` y `InstanceFlags::ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER` en `examples/deep_tree_bench/src/main.rs` para usar el mismo hardware Vulkan que BamboUI (Intel HD Graphics 2500, Mesa 25.2.8). Los logs de arranque muestran `BENCH_BACKEND` con el adaptador Intel Vulkan.
- **Tipografía:** BamboUI renderiza con Inter embebida y pesos reales; egui usa su fuente proporcional embebida por defecto (Ubuntu-Light) más fallback del sistema. En egui 0.38 `FontId` no lleva eje de peso, así que los estilos `strong`/`semibold` se aproximan con el estilo de texto de egui. La escena coincide en contenido, datos, colores, geometría y fórmulas, pero no es una comparación píxel a píxel del rasterizador de texto.
- **Layout en egui:** egui no tiene un reparto `flex-grow` con pesos por widget equivalente a CSS/Taffy; la app crea Uis hijas con `allocate_ui_with_layout` y calcula el tamaño de los hijos a partir del área disponible y de los mismos pesos 5/6 y gaps 2–4 px que las demás apps. Sigue siendo un árbol de Uis/Frames/etiquetas real de egui, pero no el mismo motor de layout que BamboUI/GPUI/Rune/iced.
- **Verificación de animación y FPS:** el script de verificación comprobó capturas idle idénticas al inicio/final (12 s) y tres capturas animadas separadas ~1 s; además ejecutó una corrida de 6 s con `BENCH_ANIM=1 BENCH_FPS=1`, descartó la primera muestra (calentamiento) y reportó la mediana del resto. El contador de frame visible en las capturas avanza en ambas apps. Las cifras de CPU son estables en las dos muestras de 5 s y en la traza de 12 s, con la variación de `loadavg` indicada.
- **Memoria y CPU instantáneas:** las cifras son muestras de régimen; se incluyen dos corridas animadas y dos en reposo, con la variación entre corridas reportada arriba. No hay interacción de usuario ni contenido externo.
- **VRAM:** no se midió memoria de GPU dedicada por proceso; en esta máquina Intel integrada no hay una métrica tipo `nvidia-smi`. El coste del driver que vive en buffers mapeados está dentro de RSS/PSS (parte puede quedar fuera en drivers GL).
- **Renders distintos:** BamboUI y egui tienen modelos de pintado, rasterizadores y runtimes distintos; esta comparativa mide el coste de la misma app en cada motor, no afirma cuál es universalmente mejor.


## Reproducir

```bash
# BamboUI (`bench/deep-tree`, commit 27b6659)
cd /home/julian/Documentos/Proyectos/BamboUI
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target bamboo_deep_tree_bench_example -j"$(nproc)"
BENCH_ANIM=1 ./build/bamboo_deep_tree_bench_example
BENCH_ANIM=0 ./build/bamboo_deep_tree_bench_example
BENCH_ANIM=1 BENCH_FPS=1 ./build/bamboo_deep_tree_bench_example

# egui (repo oficial; commit medido 74e4dac)
cd /home/julian/Documentos/Proyectos/egui
cargo build --release -p egui_deep_tree_bench
BENCH_ANIM=1 ./target/release/egui_deep_tree_bench
BENCH_ANIM=0 ./target/release/egui_deep_tree_bench
```

El crate de egui vive en `examples/deep_tree_bench/` dentro del repo `https://github.com/emilk/egui.git` (no toca el core). Usa el `rust-toolchain` del repo (1.95.0) y `eframe` con features por defecto; la app configura `wgpu` con backend Vulkan y `ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER` en `examples/deep_tree_bench/src/main.rs` para esta GPU.

Las corridas automatizadas de medición y verificación usaron un harness de
benchmark local (no incluido en este repositorio). Los scripts se ejecutaron de
forma secuencial (nunca en paralelo).

## Ver también

- [Guía de benchmarks de BamboUI](../../../guides/benchmarks.md) — fases de
  arranque, `BAMBOO_BENCH` y cómo interpretar el warm start.
- [BamboUI vs egui](egui.md) — comparativa v1 con la escena de dashboard plano.
- [BamboUI vs egui (v2)](egui_02.md) — comparativa v2 con paint-only y
  selección de ICD Vulkan en BamboUI.
- [Arquitectura: Renderer](../../../architecture/renderer.md) — pipeline GPU de
  BamboUI.
