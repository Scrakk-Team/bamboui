---
title: "BamboUI vs GPUI"
group: benchmarks
order: 10
summary: "Comparativa medida con dos apps idénticas (misma escena, mismo seed y mismo layout): inicialización, CPU en reposo y a 60 Hz, RSS/PSS y desglose completo de tipos de RAM en Linux X11, tras limitar BamboUI el loader Vulkan a los ICD de la GPU del compositor."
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

> 🌐 [Read in English](../../../../en/benchmarks/vs/gpui/gpui_02.md)

# BamboUI vs GPUI

Comparación real entre **BamboUI** (C++20, Dawn/WebGPU sobre Vulkan) y
**GPUI** (Rust, `wgpu`/Vulkan, repo standalone de Zed Industries) corriendo
**la misma app de escritorio** en la misma máquina y sesión X11.

No es un microbenchmark del renderer aislado: mide el coste de abrir y
mantener viva una escena de dashboard con tarjetas, texto, barras y una
animación continua a 60 Hz, que es lo que percibe el usuario.

> Fecha de la corrida: 19 de diciembre de 2026. Las cifras son relativas a
> este entorno concreto; no deben extrapolarse como valores universales.
> Esta corrida repite la comparativa después de que BamboUI limitara en Linux
> el loader Vulkan a los ICD que corresponden a la GPU que conduce la pantalla
> (ver [Selección de ICD Vulkan en BamboUI](#selección-de-icd-vulkan-en-bamboui)).
> Los datos anteriores a ese cambio están en el historial del documento.

## Resumen ejecutivo

| Aspecto | Ganador | Magnitud observada |
| --- | --- | --- |
| Tiempo hasta ventana visible | **BamboUI** | 318,3 ms vs 691,1 ms (~2,17× más rápido) |
| Tiempo hasta primer render | **BamboUI** | 61,7 ms vs 463,1 ms (~7,51× más rápido) |
| CPU de inicialización hasta visible | **BamboUI** | 0,15 s vs 0,54 s (~3,60× menos) |
| CPU en reposo | **Empate** | 0,2 % vs 0,4–0,6 % (ambos casi nulos) |
| CPU animando a 60 Hz | **BamboUI** | 13,2–13,4 % vs 14,4–15,2 % (traza 12,0 vs 15,5 %, ~1,29× menos en BamboUI) |
| RAM residente (RSS, animada) | **BamboUI** | 39,5 MiB vs 166,2 MiB (GPUI usa 4,21× el de BamboUI) |
| RAM real compartida (PSS, animada) | **BamboUI** | 26,7 MiB vs 100,4 MiB (GPUI usa 3,76× el de BamboUI) |
| RAM anónima / privada sucia | **BamboUI** | 10,5 vs 44,8 MiB anónima (4,28×); 10,6 vs 44,8 MiB sucia privada (4,22×) |
| Memoria virtual total (`VmSize`) | **BamboUI** | 723,0 vs 1.419,3 MiB (GPUI 1,96×) |
| Tamaño en disco (app + librería) | **BamboUI** | ~27,7 MiB vs ~163,1 MiB en GPUI (GPUI ~5,9× más; incluye debug info) |
| Hilos del proceso | **BamboUI** | 8 vs 14 |

BamboUI arranca mucho antes, consume menos CPU de inicialización y ahora
también menos CPU de animación (~12 % frente a ~15,5 % de mediana de traza
en GPUI), además de usar mucho menos RAM (~4,2× menos RSS, ~3,7× menos PSS y
~4,3× menos memoria anónima) y pesar menos en disco.

## Selección de ICD Vulkan en BamboUI

La corrida anterior atribuía la diferencia de RAM a que las apps Rust son
binarios estáticos más ligeros y BamboUI arrastra `libbamboo.so`, `libicu`,
`libssl` y librerías del sistema. El desglose por mapeos de
`/proc/<pid>/smaps` mostró otra causa principal: al crear la instancia
Vulkan, el loader precargaba **todos** los ICD instalados en el sistema
aunque la app acabe renderizando en la Intel HD 2500. En esta máquina eso
incluía `libLLVM.so.20.1` (~45 MiB RSS, dependencia de lavapipe/llvmpipe),
la pila de NVIDIA (~35 MiB) y otros ICD Vulkan (~15 MiB).

Rune evitaba ese coste cargando directamente solo el driver Vulkan de la GPU
del compositor. BamboUI incorpora ahora el mismo comportamiento
(`src/gpu/dawn/vulkan_icd.{hpp,cpp}`) mediante el loader estándar:

- Detecta las tarjetas DRM con algún conector `connected` en
  `/sys/class/drm` y resuelve su driver del kernel (`i915`, `xe`, `amdgpu`,
  `nvidia`, `nouveau`, `msm`, `panfrost`, `v3d`, `asahi`, `virtio_gpu`, …).
- Busca los manifiestos ICD cuyo nombre coincide con ese driver en los
  directorios estándar de Vulkan (incluidos NixOS y Flatpak) y fija
  temporalmente `VK_DRIVER_FILES` y `VK_ICD_FILENAMES` solo con ellos durante
  la creación de la instancia y la petición de adapter de Dawn.
- Restaura el entorno al terminar y verifica que el adapter sea realmente
  Vulkan; si no lo es, destruye la instancia restringida y reintenta con el
  loader completo.
- Respeta cualquier override estándar del usuario (`VK_DRIVER_FILES`,
  `VK_ICD_FILENAMES`, `VK_ADD_DRIVER_FILES`, `VK_LOADER_DRIVERS_SELECT`,
  `VK_LOADER_DRIVERS_DISABLE`, `VK_INSTANCE_LAYERS`, etc.), ofrece
  `BAMBOO_VULKAN_ICD=0` para desactivar la selección y permite forzar una
  lista explícita con `BAMBOO_VULKAN_ICD=/ruta/icd.json[:...]`.
- Si no hay conectores conectados, el driver es desconocido, falta el
  manifiesto o falla el adapter restringido, cae al loader completo de antes.

| Métrica (BamboUI animada) | Antes (loader completo) | Ahora (ICD de la GPU del compositor) |
| --- | ---: | ---: |
| RSS (`VmRSS`) | 132,0 MiB | **39,5 MiB** |
| PSS | 121,9 MiB | **26,7 MiB** |
| RssAnon / anónima | 28,5 MiB | **10,5 MiB** |
| Dirty privada | 28,6 MiB | **10,6 MiB** |
| `VmSize` | 1.034,9 MiB | **723,0 MiB** |
| Primer render (mediana) | 126,6 ms | **61,7 ms** |
| Ventana visible (mediana) | 435,1 ms | **318,3 ms** |

En esta GPU solo se mapean ya `libvulkan_intel_hasvk.so` (~3,5 MiB RSS) y
`libvulkan_intel.so` (~2,5 MiB), en vez de los 9 ICD instalados. El gran
ahorro es no cargar drivers ajenos; el detalle completo de la causa y del
mecanismo está en [BamboUI vs Rune](../rune/rune.md#selección-de-icd-vulkan-en-bamboui).

GPUI usa `wgpu` sobre el loader Vulkan completo: en esta máquina sigue precargando lavapipe/libLLVM y la pila NVIDIA (~90 MiB de RSS), lo que explica buena parte de su `RssFile` y de la diferencia de RSS/PSS frente a BamboUI.

## Entorno de pruebas

| Componente | Detalle |
| --- | --- |
| CPU | Intel Core i3-3240 @ 3.40 GHz (4 hilos) |
| GPU | Intel HD Graphics 2500 (IVB GT1, Ivy Bridge, integrada) |
| Driver gráfico | Mesa 25.2.8-0ubuntu0.24.04.4; Vulkan `hasvk` con aviso `MESA-INTEL: warning: Ivy Bridge Vulkan support is incomplete` |
| RAM del sistema | 15 GiB |
| Kernel | Linux 6.8.0-134-generic x86_64 |
| Sesión | X11 (`DISPLAY=:1`), escritorio con Mutter, 1920×1080 |
| Compilador C++ | GCC 13.3.0 (`-O3`, CMake `Release`) |
| Compilador Rust | rustc 1.100.0 (0ef1bc386 2026-11-09) / cargo 1.100.0 (3acc79c0c 2026-11-05) |
| Build BamboUI | CMake `Release`, target `bamboo_random_bench_example` (commit `a9c1119` + selección de ICD Vulkan y paint-only) |
| Build GPUI | `cargo build --release -p gpui --example random_bench` (commit `edf25d5`) |
| Backend gráfico | Vulkan vía Dawn/WebGPU en BamboUI (loader restringido al ICD de Intel); Vulkan vía `wgpu` en GPUI |
| Afinidad de CPU | Sin `taskset` en la corrida reportada |
| Carga de fondo | `loadavg` 2,65 al inicio y 2,44 al final (1/5/15 min: 2,65/3,08/2,99 → 2,44/2,86/2,92) |

La máquina es un escritorio activo (Xorg, Mutter y aplicaciones de fondo).
Las dos apps se midieron de forma secuencial en la misma sesión; los datos
sirven para comparar **BamboUI contra GPUI** en estas condiciones,
no como valores absolutos de una máquina aislada.

GPUI se midió sobre el mismo adaptador Vulkan hardware (Intel HD Graphics 2500)
que BamboUI. No se mezclan PSS absolutos con páginas medidas en otras sesiones.

## Apps comparadas

Las dos apps renderizan la **misma escena determinista**:

- Ventana de **1080×760**.
- Semilla `0x5EED1234`.
- **25 tarjetas** (5×5) generadas con el mismo xorshift32 en C++ y Rust:
  valor `000..999`, progreso `000..100`, código `1000..9999` y color de una
  paleta de 8 tonos.
- **32 barras** en el pie con alturas calculadas por la misma fórmula
  entera a partir del frame.
- Mismos colores, radios, gaps, paddings, textos y layout flex.
- Animación a **60 Hz** (`BENCH_ANIM=1`, por defecto); `BENCH_ANIM=0`
  desactiva el temporizador/suscripción para medir reposo y arranque.
- Impresión única de `FIRST_RENDER_US <microsegundos>` al entrar en el primer
  frame/render.

| App | Código | Build | Binario / librería |
| --- | --- | --- | --- |
| BamboUI | `examples/random_bench/{main.cpp,view.cpp,view.hpp}` | C++20, CMake `Release`, target `bamboo_random_bench_example` | 36,6 KB + `libbamboo.so` 28.288,2 KB (27,6 MiB) |
| GPUI | `crates/gpui/examples/random_bench.rs` | Rust release, `cargo build --release -p gpui --example random_bench` | 166.987,6 KB (163,1 MiB), enlazado estáticamente (incluye debug info del perfil release) |

- **BamboUI** se midió sobre el commit `a9c1119` con el ejemplo local
  `examples/random_bench` añadido y las mejoras de selección de ICD Vulkan y
  actualizaciones paint-only. **GPUI** se midió en el commit `edf25d5`, el mismo repo
  `https://github.com/zed-industries/gpui.git`; el ejemplo vive en
  `crates/gpui/examples/random_bench.rs`.
- **GPU y rasterizado:** la GPU dibuja la misma geometría y los mismos
  colores, pero cada motor usa su propio rasterizador de texto y su propia
  fuente por defecto (BamboUI usa Inter embebida; GPUI usa la fuente del
  sistema), por lo que puede haber pequeñas diferencias de tipografía, no de
  contenido ni de layout.
- **Backend:** ambos usan Vulkan hardware; BamboUI vía Dawn/WebGPU y GPUI vía
  `wgpu`. La escena de GPUI se reconstruye con su modelo retenido de GPUI y
  el mismo temporizador de 60 Hz que en las demás apps.
## Metodología

1. **Arranque (`BENCH_ANIM=0`):** 5 lanzamientos por app con caché de
   shaders/discos caliente. Se mide:
   - **Spawn → ventana visible:** tiempo de reloj desde antes de `exec` hasta
     que aparece por X11 una ventana `IsViewable` con el título esperado.
     Incluye loader dinámico, creación de ventana, X11/WM y primer frame.
   - **Primer render (`FIRST_RENDER_US`):** marca que imprime cada app al
     entrar por primera vez en su función de render/construcción de vista.
     En BamboUI se imprime en la construcción de la vista (`build`); en GPUI al entrar
     en su función de render/construcción de vista. No equivale al `present` de GPU, pero es
     comparable como marca de entrada al render.
   - **CPU hasta visible:** ticks de proceso (`utime + stime`) consumidos
     hasta que la ventana aparece.
2. **Reposo (`BENCH_ANIM=0`):** tras 3 s de asentamiento, muestra de 5 s sin
   animación, dos corridas por app. La app no programa repintados periódicos.
   Además se tomó una traza de 12 muestras de 1 s y capturas de la ventana al
   inicio y al final para comprobar que el contenido no cambiaba.
3. **Animación (`BENCH_ANIM=1`):** 60 ticks por segundo; 3 s de asentamiento,
   dos muestras de CPU de 5 s por app y una traza continua de 12 muestras de
   1 s. Se repitió la verificación de capturas animadas (tres capturas por
   app, separadas ~1,05–1,08 s) para confirmar que ambas apps siguen
   avanzando.
4. **Memoria:** lectura de `/proc/<pid>/status`, `/proc/<pid>/smaps_rollup`
   y `/proc/<pid>/statm` con la app animada en régimen estable (tras 3 s de
   settle + 5 s de muestra). `MiB = kB / 1024`. La tabla completa usa la
   corrida 1; se documenta la variación de la corrida 2. También se midió
   memoria en reposo (`BENCH_ANIM=0`). PSS reparte la memoria compartida entre
   procesos y depende de cuántos procesos compartan cada página en ese
   momento.
5. **CPU:** porcentaje de **un núcleo** calculado con los ticks de
   `/proc/<pid>/stat` sobre el intervalo exacto de la muestra. Incluye
   todos los hilos del proceso (render, driver, worker, runtime, temporizador,
   etc.).
6. **VRAM dedicada:** no hay una medición separada por proceso en esta GPU
   integrada; la memoria del driver que aparece en buffers mapeados queda
   incluida en RSS/PSS/RssFile, pero no se puede aislar VRAM dedicada.

## Inicialización

### Resumen

| Métrica | BamboUI | GPUI | Relación |
| --- | ---: | ---: | ---: |
| Spawn → ventana X visible (mediana) | 318,3 ms | 691,1 ms | GPUI 2,17× |
| Rango de 5 arranques | 257,1–357,0 ms | 655,3–734,0 ms | — |
| Primer render reportado (mediana) | 61,7 ms | 463,1 ms | GPUI 7,51× |
| Rango de primer render | 33,2–63,2 ms | 445,4–494,7 ms | — |
| CPU hasta ventana visible (mediana) | 0,15 s | 0,54 s | 3,60× |
| Rango CPU hasta visible | 0,13–0,16 s | 0,53–0,56 s | — |

### Muestras individuales

| Run | BamboUI visible | BamboUI primer render | BamboUI CPU | GPUI visible | GPUI primer render | GPUI CPU |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 257,1 ms | 33,2 ms | 0,14 s | 734,0 ms | 494,7 ms | 0,56 s |
| 2 | 353,5 ms | 63,1 ms | 0,15 s | 667,0 ms | 461,7 ms | 0,54 s |
| 3 | 357,0 ms | 63,2 ms | 0,16 s | 703,2 ms | 476,4 ms | 0,54 s |
| 4 | 292,0 ms | 57,7 ms | 0,13 s | 655,3 ms | 445,4 ms | 0,54 s |
| 5 | 318,3 ms | 61,7 ms | 0,15 s | 691,1 ms | 463,1 ms | 0,53 s |

En esta escena y máquina, BamboUI mostró la ventana visible ~372,8 ms antes
(~2,17×) y entró al primer render ~401,4 ms antes (~7,51×),
consumiendo ~3,60× menos CPU hasta visible (0,15 s frente a 0,54 s). BamboUI también tiene menos dispersión en esta
muestra (visible 257,1–357,0 ms frente a 655,3–734,0 ms de
GPUI, y primer render 33,2–63,2 ms frente a 445,4–494,7 ms). En GPUI el coste extra está repartido entre la carga del binario más grande (163,1 MiB con debug info), el runtime de Rust y la creación del renderer `wgpu`.

## CPU

| Modo | BamboUI | GPUI |
| --- | ---: | ---: |
| Reposo, muestra de 5 s (corrida 1) | **0,2 % (0,01 s CPU)** | **0,4 % (0,02 s CPU)** |
| Reposo, muestra de 5 s (corrida 2) | **0,2 % (0,01 s CPU)** | **0,6 % (0,03 s CPU)** |
| CPU total desde el lanzamiento en reposo (corrida 1 / 2) | 0,16 s / 0,15 s | 0,55 s / 0,57 s |
| Animación 60 Hz, muestra de 5 s (corrida 1) | **13,4 % (0,67 s CPU)** | 15,2 % (0,76 s CPU) |
| Animación 60 Hz, muestra de 5 s (corrida 2) | **13,2 % (0,66 s CPU)** | 14,4 % (0,72 s CPU) |
| CPU total desde el lanzamiento en animación (corrida 1 / 2) | 1,24 s / 1,25 s | 1,78 s / 1,71 s |
| Hilos del proceso (reposo / animación) | **8 / 8** | 14 / 14 |

### Traza continua de 12 s a 60 Hz

Valores en % de un núcleo, una muestra por segundo:

- **BamboUI:** `12,00, 14,00, 12,00, 13,00, 12,00, 14,00, 12,00, 12,00, 12,00, 12,00, 12,99, 11,00`
  → rango 11,0–14,0 %, mediana 12,0 %.
- **GPUI:** `16,00, 14,99, 14,99, 16,00, 15,99, 16,00, 14,99, 14,00, 15,99, 14,99, 15,00, 15,99`
  → rango 14,0–16,0 %, mediana 15,5 %.

BamboUI consumió **~1,29× menos CPU** que GPUI en la traza
(mediana 12,0 % vs 15,5 %) y 13,2–13,4 % frente a 14,4–15,2 % en las dos
muestras de 5 s. El consumo de CPU de GPUI en animación es coherente con su modelo retenido, que mantiene más estado entre frames; BamboUI actualiza paint-only las 32 barras y las dos etiquetas de frame sobre un árbol ya construido. GPUI usa 14 hilos frente a 8 de BamboUI.

En reposo ambas quedan en ~0 %: en la verificación de 12 muestras de 1 s la
mediana fue 0,0 % en ambas; GPUI tuvo 4 muestra(s) positiva(s) de 12
(máximo 1,0 %) y BamboUI 1 (máximo 2,0 %). Las capturas al
inicio y al final de esos 12 s fueron **idénticas byte a byte** en ambas apps,
confirmando que no hay repintados periódicos en modo 0.

## Memoria RAM completa

Todos los valores están en **kB** y en **MiB** (`kB / 1024`) para la app
animada en régimen estable (corrida 1). La columna de relación es
`GPUI / BamboUI`.

### `/proc/<pid>/status`

| Métrica | BamboUI | GPUI | Relación | Qué mide |
| --- | ---: | ---: | ---: | --- |
| `VmPeak` | 735,7 MiB (753.316 kB) | 1.428,8 MiB (1.463.100 kB) | 1,94× | Pico de memoria virtual del proceso |
| `VmSize` | 723,0 MiB (740.372 kB) | 1.419,3 MiB (1.453.340 kB) | 1,96× | Tamaño actual de memoria virtual |
| `VmLck` | 0 kB | 0 kB | — | Páginas bloqueadas en RAM |
| `VmPin` | 0 kB | 0 kB | — | Páginas pinneadas |
| `VmHWM` | 39,5 MiB (40.436 kB) | 166,2 MiB (170.176 kB) | 4,21× | Pico de memoria residente (high-water mark) |
| `VmRSS` | 39,5 MiB (40.436 kB) | 166,2 MiB (170.176 kB) | 4,21× | Memoria residente actual |
| `RssAnon` | 10,5 MiB (10.716 kB) | 44,8 MiB (45.876 kB) | 4,28× | Páginas anónimas residentes (heap/stack) |
| `RssFile` | 27,8 MiB (28.460 kB) | 121,4 MiB (124.296 kB) | 4,37× | Páginas de archivos mapeados (código, libs, datos) |
| `RssShmem` | 1,2 MiB (1.260 kB) | 0,0 MiB (4 kB) | 0,00× | Páginas de memoria compartida (shmem) |
| `VmData` | 90,6 MiB (92.760 kB) | 80,5 MiB (82.416 kB) | 0,89× | Segmento de datos + heap + stack virtual |
| `VmStk` | 0,1 MiB (132 kB) | 0,2 MiB (176 kB) | 1,33× | Stack mapeado |
| `VmExe` | 16 kB | 16.612 kB | ≈1.038× | Segmento de texto ejecutable del binario |
| `VmLib` | 42,0 MiB (42.988 kB) | 303,0 MiB (310.292 kB) | 7,22× | Código de librerías compartidas mapeadas |
| `VmPTE` | 0,3 MiB (316 kB) | 1,0 MiB (992 kB) | 3,14× | Page table entries |
| `VmSwap` | 0 kB | 0 kB | — | Memoria en swap |
| `HugetlbPages` | 0 kB | 0 kB | — | Páginas huge de hugetlbfs |

### `/proc/<pid>/smaps_rollup`

| Métrica | BamboUI | GPUI | Relación | Qué mide |
| --- | ---: | ---: | ---: | --- |
| `Rss` | 39,5 MiB (40.436 kB) | 166,2 MiB (170.176 kB) | 4,21× | Residente total |
| `Pss` | 26,7 MiB (27.379 kB) | 100,4 MiB (102.835 kB) | 3,76× | Residente proporcional (RAM real compartida) |
| `Pss_Dirty` | 10,6 MiB (10.904 kB) | 44,8 MiB (45.878 kB) | 4,21× | PSS de páginas sucias |
| `Pss_Anon` | 10,5 MiB (10.716 kB) | 44,8 MiB (45.876 kB) | 4,28× | PSS de memoria anónima |
| `Pss_File` | 15,2 MiB (15.615 kB) | 55,6 MiB (56.957 kB) | 3,65× | PSS de páginas de archivo |
| `Pss_Shmem` | 1,0 MiB (1.047 kB) | 0,0 MiB (2 kB) | 0,00× | PSS de memoria compartida |
| `Shared_Clean` | 15.644 kB | 107.168 kB | 6,85× | Páginas compartidas limpias |
| `Shared_Dirty` | 108 kB | 4 kB | 0,04× | Páginas compartidas sucias |
| `Private_Clean` | 13.824 kB | 17.128 kB | 1,24× | Páginas privadas limpias |
| `Private_Dirty` | 10.860 kB | 45.876 kB | 4,22× | Páginas privadas sucias |
| `Referenced` | 39,5 MiB (40.436 kB) | 146,6 MiB (150.156 kB) | 3,71× | Páginas referenciadas por la MMU |
| `Anonymous` | 10,5 MiB (10.716 kB) | 44,8 MiB (45.876 kB) | 4,28× | Memoria anónima residente |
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
| `size` | 723,0 MiB (740.372 kB) | 1.419,3 MiB (1.453.340 kB) | 1,96× | Tamaño virtual total |
| `resident` | 39,5 MiB (40.444 kB) | 166,2 MiB (170.176 kB) | 4,21× | Residente |
| `shared` | 29,0 MiB (29.720 kB) | 121,4 MiB (124.300 kB) | 4,18× | Compartido |
| `text` | 0,0 MiB (16 kB) | 16,2 MiB (16.612 kB) | ≈1.038× | Texto ejecutable |
| `lib` | 0 kB | 0 kB | — | Librerías |
| `data` | 90,7 MiB (92.892 kB) | 80,7 MiB (82.592 kB) | 0,89× | Datos + stack |
| `dt` | 0 kB | 0 kB | — | Páginas sucias |

**Variación entre las dos corridas animadas:** en la corrida 2, BamboUI movió `VmRSS` -116 kB, `Pss` +18 kB, `RssAnon` +32 kB, `Private_Dirty` +32 kB; GPUI movió `VmRSS` -124 kB, `Pss` +10 kB, `RssAnon` +88 kB, `Private_Dirty` +88 kB. La memoria es estable entre corridas.

### Memoria en reposo

Medición con `BENCH_ANIM=0` tras 3 s de asentamiento:

| Métrica | BamboUI | GPUI |
| --- | ---: | ---: |
| `VmRSS` (corrida 1) | 35,9 MiB (36.728 kB) | 166,3 MiB (170.300 kB) |
| `Pss` (corrida 1) | 23,2 MiB (23.743 kB) | 100,6 MiB (102.990 kB) |
| `RssAnon` (corrida 1) | 7,0 MiB (7.152 kB) | **10,5 MiB** |
| `Private_Dirty` (corrida 1) | 7,1 MiB (7.300 kB) | **10,6 MiB** |
| Repetición `VmRSS` (corrida 2) | 35,8 MiB (36.676 kB) | 166,0 MiB (169.948 kB) |
| Repetición `Pss` (corrida 2) | 23,1 MiB (23.695 kB) | 100,3 MiB (102.699 kB) |
| Repetición `RssAnon` (corrida 2) | 6,9 MiB (7.100 kB) | 44,8 MiB (45.924 kB) |
| Repetición `Private_Dirty` (corrida 2) | 7,1 MiB (7.244 kB) | **10,6 MiB** |
| Hilos (reposo) | 8 | 14 |

En reposo GPUI usa 4,64× el `VmRSS` de BamboUI (166,3 vs 35,9 MiB), 4,34× el `Pss` (100,6 vs 23,2 MiB) y 6,43× la memoria anónima (44,9 vs 7,0 MiB).

### Tamaño en disco y otros datos

| Dato | BamboUI | GPUI |
| --- | ---: | ---: |
| Ejecutable de la app | 36,6 KB (0,0 MiB) | 166.987,6 KB (163,1 MiB) |
| Librería principal | `libbamboo.so` 28.288,2 KB (27,6 MiB) | Enlazada estáticamente en el binario |
| App + librería principal | ~28.324,8 KB (27,7 MiB) | 166.987,6 KB (163,1 MiB) |
| Dependencias dinámicas (`ldd`) | `libbamboo.so`, `libstdc++`, `libssl`, `libcrypto`, `libicuuc`, `libicudata`, `libc` | `libgcc_s`, `libm`, `libc` (Vulkan se carga desde `wgpu`) |
| ICD Vulkan mapeados en ejecución | `libvulkan_intel.so`, `libvulkan_intel_hasvk.so` (~6 MiB RSS) | Loader Vulkan completo vía `wgpu` (todos los ICD, incluidos libLLVM/lavapipe y NVIDIA: ~90 MiB RSS) |
| Hilos (`Threads`) | 8 en reposo, 8 animando | 14 (incluye runtime/workers de renderer y fuentes) |

El binario de 163,1 MiB de GPUI incluye debug info del perfil release; eso
aumenta páginas de archivo mapeadas y puede afectar `RssFile`/`Private_Clean`.
Un build sin debug info sería más pequeño, pero se midió el comportamiento
por defecto.

## Lectura de los resultados

- **Inicialización:** BamboUI abrió la ventana ~2,17× antes y alcanzó el primer
  render ~7,51× antes, con ~3,60× menos CPU de arranque
  (0,15 s vs 0,54 s). En GPUI el coste extra está repartido entre la carga del binario más grande (163,1 MiB con debug info), el runtime de Rust y la creación del renderer `wgpu`.
- **Reposo:** las dos apps son event-driven cuando la animación está apagada;
  ambas quedaron en ~0 % de CPU en la traza de verificación (GPUI con
  4 muestra(s) positiva(s) de 12, máximo 1,0 %; BamboUI con 1,
  máximo 2,0 %). Las capturas a 12 s fueron idénticas byte a byte en ambos
  casos: no hay repintados periódicos.
- **Animación 60 Hz:** BamboUI consumió ~1,29× menos CPU en la traza
  (mediana 12,0 % vs 15,5 %) y 13,2–13,4 % frente a 14,4–15,2 % en las
  muestras de 5 s. El consumo de CPU de GPUI en animación es coherente con su modelo retenido, que mantiene más estado entre frames; BamboUI actualiza paint-only las 32 barras y las dos etiquetas de frame sobre un árbol ya construido. GPUI usa 14 hilos frente a 8 de BamboUI.
- **RAM:** BamboUI usa **~4,21× menos RSS** (39,5 vs 166,2 MiB),
  **~3,76× menos PSS** (26,7 vs 100,4 MiB), **~4,28× menos memoria anónima**
  (10,5 vs 44,8 MiB) y **~4,22× menos `Private_Dirty`**
  (10,6 vs 44,8 MiB). La diferencia más marcada está en memoria anónima/privada sucia, la parte realmente atribuible al runtime de cada app. La memoria de archivos mapeados también es mucho mayor en GPUI, influida por un binario de 163,1 MiB frente a 36,6 KB + `libbamboo.so` de 27,7 MiB.
- **Memoria virtual:** BamboUI tiene menos `VmSize` (723,0 vs 1.419,3 MiB,
  0,51×) y `VmPeak` (735,7 vs 1.428,8 MiB, 0,51×) al no mapear
  todos los ICD y sus dependencias. BamboUI tiene más `VmData` virtual (90,6 vs 80,5 MiB)
  y menos `VmLib` (42,0 vs 303,0 MiB); GPUI tiene `VmExe` de 16,2 MiB
  frente a 16 kB de BamboUI. Es memoria virtual, no residente.
- **Puntos en común:** ambas terminaron sin swap, sin hugepages, sin páginas
  bloqueadas/pinneadas y con 0 kB en KSM/LazyFree. `RssShmem` mide 1,2 MiB en
  BamboUI frente a 0,0 MiB en GPUI (`Pss_Shmem` 1,0 vs 0,0 MiB), una fracción pequeña del total.
- **Tamaño en disco:** BamboUI ocupa ~27,7 MiB frente a ~163,1 MiB de GPUI (~5,9× menos), aunque el binario de GPUI incluye debug info del perfil release; aun así BamboUI también gana en RSS/PSS en ejecución.
- **Hilos:** BamboUI usa 8 hilos; GPUI usa 14 (incluye su runtime y workers de renderer/fuentes). El porcentaje de CPU incluye todos ellos.

## Limitaciones y honestidad sobre la medición

- **Caché caliente:** los datos son warm start; la primera ejecución en frío de cada binario puede ser más lenta
  (compilación inicial de shaders, carga de libs desde disco). En BamboUI la
  primera apertura manual llegó a ~1,2 s de log de startup; en GPUI la primera
  apertura manual mostró `FIRST_RENDER_US` de ~2,5 s. Las tablas usan las
  5 corridas de arranque y las muestras posteriores con caché caliente.
- **Carga de fondo y PSS compartido:** el escritorio tenía Xorg, Mutter y
  apps de fondo; el `loadavg` fue 2,65 al inicio y 2,44 al final (1/5/15 min: 2,65/3,08/2,99 → 2,44/2,86/2,92). No se usó entorno aislado ni
  `taskset`. No compares PSS absolutos entre páginas medidas en sesiones
  distintas; dentro de esta sesión la comparación relativa es válida.
- **Selección de ICD Vulkan:** la heurística de BamboUI usa el driver DRM de
  las tarjetas con un conector `connected`. En portátiles híbridos eso puede
  limitar Vulkan a la GPU del compositor (normalmente la integrada) aunque la
  app pida `HighPerformance`; para forzar la dGPU el usuario puede definir
  `VK_DRIVER_FILES`/`VK_ICD_FILENAMES` o `BAMBOO_VULKAN_ICD`. Si no hay
  conectores conectados, el driver es desconocido o falta el manifiesto, se
  usa el loader completo (comportamiento anterior). La mutación de entorno es
  breve, está serializada con un mutex y se restaura tras pedir el adapter.
- **Tipografía:** BamboUI renderiza con Inter embebida y GPUI con la fuente
  del sistema; la escena es idéntica en contenido, layout y colores, pero
  no es una comparación píxel a píxel del mismo rasterizador de texto.
- **GPUI release con debuginfo:** el binario de 163,1 MiB incluye debug info
  del perfil release; eso aumenta páginas de archivo mapeadas y puede
  afectar `RssFile`/`Private_Clean`. Aun así, la memoria anónima (heap y
  runtime) sigue siendo ~4,3× mayor en GPUI.
- **Picos y variaciones:** memoria y CPU son instantáneas de régimen; el
  pico `VmHWM` se incluye en la tabla, pero la carga de trabajo no incluía
  efectos pesados (blur, glass, sombras) ni contenido externo.
- **Verificación de animación:** se repitieron las capturas de la ventana
  animada (tres por app, separadas ~1,04–1,05 s) y se comprobó que ambas
  avanzan; no se releyó manualmente el contador de frame en esta corrida.
  Las cifras de CPU de animación son estables en las dos muestras de 5 s y
  en la traza de 12 s.
- **Memoria y CPU instantáneas:** las cifras son muestras de régimen; se
  incluyen dos corridas animadas y dos en reposo, con variación pequeña (kB
  en RAM; décimas de punto porcentual en CPU de animación). El campo `code`
  de cada tarjeta se genera con el mismo xorshift32 pero no se dibuja, igual
  que en las otras apps. No hay interacción de usuario ni contenido externo.
- **VRAM:** no se midió memoria de GPU dedicada por proceso; en esta máquina
  Intel integrada no hay una métrica tipo `nvidia-smi`. El coste del driver
  que vive en buffers mapeados está dentro de RSS/PSS.
- **Renders distintos:** BamboUI y GPUI tienen modelos de pintado,
  rasterizadores y runtimes distintos; esta comparativa mide el **coste de la
  misma app** en cada motor, no afirma cuál es universalmente mejor.

## Reproducir

```bash
# BamboUI
cd /home/julian/Documentos/Proyectos/BamboUI
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target bamboo_random_bench_example -j"$(nproc)"
BENCH_ANIM=1 ./build/bamboo_random_bench_example
BENCH_ANIM=0 ./build/bamboo_random_bench_example

# Ver el efecto de un ICD manualmente (equivale a la selección automática)
BAMBOO_VULKAN_ICD=/usr/share/vulkan/icd.d/intel_hasvk_icd.json \
BENCH_ANIM=1 ./build/bamboo_random_bench_example
# Desactivar la selección automática y usar el loader completo
BAMBOO_VULKAN_ICD=0 BENCH_ANIM=1 ./build/bamboo_random_bench_example

# GPUI
git clone https://github.com/zed-industries/gpui.git
cd gpui
cargo build --release -p gpui --example random_bench
BENCH_ANIM=1 ./target/release/examples/random_bench
BENCH_ANIM=0 ./target/release/examples/random_bench
```

En esta corrida GPUI se verificó en el commit `edf25d5`. Si la distribución
no trae el enlace de desarrollo de `libxkbcommon-x11`, el crate `xkbcommon`
necesita poder enlazar `libxkbcommon-x11.so` (por ejemplo, un symlink local
hacia `libxkbcommon-x11.so.0` y `RUSTFLAGS="-L native=<ruta>"`). Todas las cifras (esta corrida y la
anterior con el loader completo) se midieron localmente con un harness de
benchmark no incluido en este repositorio.

## Ver también

- [Guía de benchmarks de BamboUI](../../../guides/benchmarks.md) — fases de
  arranque, `BAMBOO_BENCH` y cómo interpretar el warm start.
- [BamboUI vs GPUI](../gpui/gpui.md) — comparativa medida con apps idénticas:
  arranque, CPU y RAM completa.
- [BamboUI vs egui](../egui/egui.md) — comparativa medida con apps idénticas:
  arranque, CPU y RAM completa (wgpu/Vulkan hardware).
- [BamboUI vs iced](../iced/iced.md) — comparativa medida con apps idénticas:
  arranque, CPU y RAM completa (backend OpenGL documentado).
- [BamboUI vs Rune](../rune/rune.md) — comparativa medida con apps idénticas:
  arranque, CPU y RAM completa (Vulkan hardware, selección de ICD documentada).
- [Arquitectura: Renderer](../../../architecture/renderer.md) — pipeline GPU de
  BamboUI.
- Repositorio de GPUI: <https://github.com/zed-industries/gpui>.
- Ejemplos usados: `examples/random_bench/` (BamboUI) y `crates/gpui/examples/random_bench.rs` (GPUI).
