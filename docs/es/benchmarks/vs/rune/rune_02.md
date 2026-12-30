---
title: "BamboUI vs Rune"
group: benchmarks
order: 40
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

> 🌐 [Read in English](../../../../en/benchmarks/vs/rune/rune_02.md)

# BamboUI vs Rune

Comparación real entre **BamboUI** (C++20, Dawn/WebGPU sobre Vulkan) y **Rune**
(Rust, framework nativo GPU de anomalyco con renderer, texto, layout y
animaciones propios) corriendo **la misma app de escritorio** en la misma
máquina y sesión X11.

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
| Tiempo hasta ventana visible | **Rune** | 272,0 ms vs 332,0 ms (Rune 0,82× antes; rangos solapados) |
| Tiempo hasta primer render | **BamboUI** | 64,6 ms vs 94,5 ms (~1,46× más rápido) |
| CPU de inicialización hasta visible | **Rune** | 0,13 s vs 0,14 s (~1,08× menos) |
| CPU en reposo | **Empate** | 0,2–0,4 % vs 0,0 % (ambos casi nulos) |
| CPU animando a 60 Hz | **BamboUI** | 13,6–14,4 % vs 26,6–28,8 % (traza 14,0 vs 30,5 %, ~2,18× menos en BamboUI) |
| RAM residente (RSS, animada) | **BamboUI** | 39,5 MiB vs 55,6 MiB (Rune usa 1,41× el de BamboUI) |
| RAM real compartida (PSS, animada) | **BamboUI** | 26,8 MiB vs 45,3 MiB (Rune usa 1,69× el de BamboUI) |
| RAM anónima / privada sucia | **BamboUI** | 10,5 vs 16,9 MiB anónima (1,61×); 10,6 vs 17,0 MiB sucia privada (1,60×) |
| Memoria virtual total (`VmSize`) | **BamboUI** | 723,1 vs 1.014,6 MiB (Rune 1,40×) |
| Tamaño en disco (app + librería) | **BamboUI** | ~27,7 MiB vs ~34,7 MiB en Rune (~25 % más en Rune) |
| Hilos del proceso | **BamboUI** | 8 vs 12 |

BamboUI es más ligero que Rune en **todas las métricas de RAM** (RSS −29 %,
PSS −41 %, anónima −38 %, sucia privada −38 %), y también gana en **CPU
sostenida de animación** (~2,2× menos), **primer render**, **tamaño en disco**
e **hilos**. Rune mantiene una ligera ventaja en ventana visible (272 vs
332 ms) y en CPU hasta visible (0,13 vs 0,14 s).

## Selección de ICD Vulkan en BamboUI

La corrida anterior atribuía la diferencia de RAM a que Rune es un binario
estático y BamboUI arrastra `libbamboo.so`, `libicu`, `libssl` y librerías del
sistema. El desglose por mapeos de `/proc/<pid>/smaps` mostró otra causa
principal: al crear la instancia Vulkan, el loader precargaba **todos** los
ICD instalados en el sistema aunque la app acabe renderizando en la Intel HD
2500. En esta máquina eso incluía `libLLVM.so.20.1` (~45 MiB RSS, dependencia
de lavapipe/llvmpipe), la pila de NVIDIA (~35 MiB) y otros ICD Vulkan
(~15 MiB).

Rune evitaba ese coste cargando directamente solo el driver Vulkan de la GPU
del compositor. BamboUI incorpora ahora el mismo comportamiento
(`src/gpu/dawn/vulkan_icd.{hpp,cpp}`) mediante el loader estándar:

- Detecta las tarjetas DRM con algún conector `connected` en
  `/sys/class/drm` y resuelve su driver del kernel (`i915`, `amdgpu`,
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
| RSS (`VmRSS`) | 132,4 MiB | **39,5 MiB** |
| PSS | 82,1 MiB | **26,8 MiB** |
| RssAnon / anónima | 28,5 MiB | **10,5 MiB** |
| Dirty privada | 28,6 MiB | **10,6 MiB** |
| `VmSize` | 1.034,9 MiB | **723,1 MiB** |
| Primer render (mediana) | 66,8 ms | **64,6 ms** |
| Ventana visible (mediana) | 282,8 ms | **332,0 ms** |

En esta GPU solo se mapean ya `libvulkan_intel_hasvk.so` (3,5 MiB RSS) y
`libvulkan_intel.so` (2,5 MiB), en vez de los 9 ICD probados anteriormente.
`libicu`/`libcrypto` siguen pesando poco en RSS (~3 MiB entre ambos); el gran
ahorro es no cargar drivers ajenos. El RSS restante está dominado por
`libbamboo.so` (~13 MiB), las dependencias mínimas de Vulkan/Intel y el heap
anónimo (~10 MiB en animación).

## Entorno de pruebas

| Componente | Detalle |
| --- | --- |
| CPU | Intel Core i3-3240 @ 3.40 GHz (4 hilos) |
| GPU | Intel HD Graphics 2500 (IVB GT1, Ivy Bridge, integrada) |
| Driver gráfico | Mesa 25.2.8-0ubuntu0.24.04.4; Vulkan `hasvk` con aviso `MESA-INTEL: warning: Ivy Bridge Vulkan support is incomplete` |
| RAM del sistema | 15 GiB |
| Kernel | Linux 6.8.0-134-generic x86_64 |
| Sesión | X11 (`DISPLAY=:1`), escritorio con Mutter, 1920×1080, 96 DPI |
| Compilador C++ | GCC 13.3.0 (`-O3`, CMake `Release`) |
| Compilador Rust | rustc 1.99.1 (toolchain fijado por `rust-toolchain.toml` de Rune) |
| Build BamboUI | CMake `Release`, target `bamboo_random_bench_example` |
| Build Rune | `cargo build --release -p rune_random_bench` (perfil release del workspace: `opt-level = "s"`, `lto = "thin"`, `codegen-units = 1`, `strip = "symbols"`; build ~20 min) |
| Backend gráfico | Vulkan vía Dawn/WebGPU en BamboUI (loader restringido al ICD de Intel); `wgpu`/Vulkan hardware en Rune (`RUNE_GPU_LOG=1`: `rune: GPU "Intel(R) HD Graphics 2500 (IVB GT1)" (wgpu; Vulkan, IntegratedGpu, 0000:00:02.0)`) |
| Afinidad de CPU | Sin `taskset` en la corrida reportada |
| Carga de fondo | `loadavg` 2,01 al inicio y 2,25 al final (1/5/15 min: 2,01/2,69/2,85 → 2,25/2,52/2,77) |

La máquina es un escritorio activo (Xorg, Mutter y aplicaciones de fondo).
Las dos apps se midieron de forma secuencial en la misma sesión; los datos
sirven para comparar **BamboUI contra Rune** en estas condiciones, no como
valores absolutos de una máquina aislada.

> **Aviso sobre PSS:** en esta sesión había otros procesos del escritorio
> compartiendo páginas de archivo de librerías del sistema. PSS reparte esas
> páginas entre todos los procesos que las mapean; no mezcles PSS absolutos
> entre páginas medidas en sesiones distintas. La comparación válida es la de
> BamboUI frente a Rune medidas seguidas en esta misma sesión.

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
  desactiva el temporizador para medir reposo y arranque.
- Impresión única de `FIRST_RENDER_US <microsegundos>` al entrar en el primer
  frame/render.

| App | Código | Build | Binario / librería |
| --- | --- | --- | --- |
| BamboUI | `examples/random_bench/{main.cpp,view.cpp,view.hpp}` | C++20, CMake `Release`, target `bamboo_random_bench_example` | 36,6 KB + `libbamboo.so` 28.288,2 KB (27,6 MiB) |
| Rune | `rune/examples/random_bench/{Cargo.toml,src/main.rs,README.md}` (crate de ejemplo, sin tocar el core) | `cargo build --release -p rune_random_bench` | 35.554,8 KB (34,7 MiB), enlazado estáticamente (`libgcc_s`, `libm`, `libc`) |

- **BamboUI** se midió sobre el commit `a9c1119` con el cambio local de
  selección de ICD Vulkan en el árbol de trabajo. **Rune** se midió sobre el
  commit `9c66617` de la rama `dev` (proyecto **pre-release**, versión
  0.0.1). El ejemplo vive en
  `/home/julian/Documentos/Proyectos/rune/examples/random_bench`.
- **Backend elegido en Rune:** Rune usa su propio runtime sobre `wgpu`/Vulkan
  en Linux. Su selección de adaptador reintenta con
  `ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER` cuando el adaptador conforme no
  aparece; en esta máquina eligió el hardware **Intel HD Graphics 2500 (IVB
  GT1)** por **Vulkan**. Se configuró **`CpuFirst::Off`** explícitamente para
  comparar ambos motores con render GPU directo; un Rune por defecto en Linux
  abre antes la ventana con `CpuPainter` y hace handover a GPU en segundo
  plano.
- **Fuentes por defecto:** BamboUI usa **Inter embebida** con pesos reales
  (regular/medium/semibold/bold). Rune también embebe **Inter** por defecto
  (Regular/Medium/SemiBold) y usa pesos 400/500/600/700; el 700 se resuelve
  con la variante más cercana. La escena coincide en contenido, datos, colores
  y geometría, pero el rasterizado de glifos y la altura de línea (1,25× en
  Rune) no son idénticos píxel a píxel.
- **Implementación Rune:** la escena se construye con las APIs idiomáticas
  `col/row/el/text` y layout flex de Rune (`rune-layout`/Taffy), replicando
  padding, gaps, grow, `justify_between`, radios y bordes de BamboUI. El
  `view` reconstruye el árbol completo en cada tick; Rune aplica su pipeline
  retenido/commit, layout y paint. Usa las features **default** de Rune
  (`full-runtime`, `devtools`, `headless`, `tooling`, `embedded-fonts`,
  `x11`, `wayland`, códecs, etc.), por lo que el binario de 34,7 MiB incluye
  también tooling de desarrollo. Un build lean con `default-features = false`
  sería más pequeño, pero se midió el comportamiento por defecto.
## Metodología

1. **Arranque (`BENCH_ANIM=0`):** 5 lanzamientos por app con caché de
   shaders/discos caliente. Se mide:
   - **Spawn → ventana visible:** tiempo de reloj desde antes de `exec` hasta
     que aparece por X11 una ventana `IsViewable` con el título esperado.
     Incluye loader dinámico, creación de ventana, X11/WM y primer frame.
   - **Primer render (`FIRST_RENDER_US`):** marca que imprime cada app al
     entrar por primera vez en su función de render/construcción de vista (en
     BamboUI en el `build` de la vista; en Rune al entrar en el primer `view`
     que hace commit). No equivale al `present` de GPU, pero es comparable
     como marca de entrada al render.
   - **CPU hasta visible:** ticks de proceso (`utime + stime`) consumidos
     hasta que la ventana aparece.
2. **Reposo (`BENCH_ANIM=0`):** tras 3 s de asentamiento, muestra de 5 s sin
   animación, dos corridas por app. La app no programa repintados periódicos.
   Además se tomó una traza de 12 muestras de 1 s y capturas de la ventana al
   inicio y al final para comprobar que el contenido no cambiaba.
3. **Animación (`BENCH_ANIM=1`):** 60 ticks por segundo; 3 s de asentamiento,
   dos muestras de CPU de 5 s por app y una traza continua de 12 muestras de
   1 s. Se repitió la verificación de capturas animadas (tres capturas
   separadas ~1,06–1,07 s) para confirmar que ambas apps siguen animando.
4. **Memoria:** lectura de `/proc/<pid>/status`, `/proc/<pid>/smaps_rollup`
   y `/proc/<pid>/statm` con la app animada en régimen estable (tras 3 s de
   settle + 5 s de muestra). `MiB = kB / 1024`. La tabla completa usa la
   corrida 1; se documenta la variación de la corrida 2. También se midió
   memoria en reposo (`BENCH_ANIM=0`). PSS reparte la memoria compartida entre
   procesos y depende de cuántos procesos compartan cada página en ese
   momento.
5. **CPU:** porcentaje de **un núcleo** calculado con los ticks de
   `/proc/<pid>/stat` sobre el intervalo exacto de la muestra. Incluye
   todos los hilos del proceso (render, driver, worker, runtime, etc.).
6. **VRAM dedicada:** no hay una medición separada por proceso en esta GPU
   integrada; la memoria del driver que aparece en buffers mapeados queda
   incluida en RSS/PSS/RssFile, pero no se puede aislar VRAM dedicada.

## Inicialización

### Resumen

| Métrica | BamboUI | Rune | Relación |
| --- | ---: | ---: | ---: |
| Spawn → ventana X visible (mediana) | 332,0 ms | 272,0 ms | Rune 0,82× |
| Rango de 5 arranques | 275,0–356,7 ms | 245,0–316,5 ms | — |
| Primer render reportado (mediana) | 64,6 ms | 94,5 ms | Rune 1,46× |
| Rango de primer render | 38,7–69,1 ms | 85,1–121,2 ms | — |
| CPU hasta ventana visible (mediana) | 0,14 s | 0,13 s | 0,93× |
| Rango CPU hasta visible | 0,13–0,16 s | 0,12–0,14 s | — |

### Muestras individuales

| Run | BamboUI visible | BamboUI primer render | BamboUI CPU | Rune visible | Rune primer render | Rune CPU |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 275,0 ms | 38,7 ms | 0,13 s | 245,0 ms | 85,1 ms | 0,14 s |
| 2 | 308,4 ms | 46,0 ms | 0,15 s | 272,0 ms | 94,5 ms | 0,13 s |
| 3 | 332,0 ms | 64,6 ms | 0,14 s | 298,2 ms | 121,2 ms | 0,13 s |
| 4 | 356,7 ms | 68,4 ms | 0,16 s | 316,5 ms | 102,1 ms | 0,13 s |
| 5 | 332,0 ms | 69,1 ms | 0,13 s | 248,4 ms | 88,6 ms | 0,12 s |

En esta escena y máquina, Rune mostró la ventana visible ~60,0 ms antes
en la mediana (~0,82×; los rangos se solapan y BamboUI tiene un
arranque individual de 275,0 ms), mientras el CPU hasta visible fue de
0,13 s en Rune frente a 0,14 s en BamboUI. BamboUI entró al
primer render ~29,9 ms antes (~1,46×). La mayor parte del tiempo restante hasta la ventana visible es carga de proceso/GLFW/X11/WM, no la inicialización Vulkan: el log de arranque de BamboUI marca ~132–176 ms totales hasta el primer frame, con `device` ~31–44 ms y `pipelines` ~27–41 ms.

## CPU

| Modo | BamboUI | Rune |
| --- | ---: | ---: |
| Reposo, muestra de 5 s (corrida 1) | **0,4 % (0,02 s CPU)** | **0,0 % (0,00 s CPU)** |
| Reposo, muestra de 5 s (corrida 2) | **0,2 % (0,01 s CPU)** | **0,0 % (0,00 s CPU)** |
| CPU total desde el lanzamiento en reposo (corrida 1 / 2) | 0,17 s / 0,15 s | 0,12 s / 0,12 s |
| Animación 60 Hz, muestra de 5 s (corrida 1) | **13,6 % (0,68 s CPU)** | 26,6 % (1,33 s CPU) |
| Animación 60 Hz, muestra de 5 s (corrida 2) | **14,4 % (0,72 s CPU)** | 28,8 % (1,44 s CPU) |
| CPU total desde el lanzamiento en animación (corrida 1 / 2) | 1,30 s / 1,32 s | 2,31 s / 2,48 s |
| Hilos del proceso (reposo / animación) | **8 / 8** | 12 / 12 |

### Traza continua de 12 s a 60 Hz

Valores en % de un núcleo, una muestra por segundo:

- **BamboUI:** `13,00, 14,00, 13,99, 13,99, 14,00, 14,00, 14,00, 14,00, 12,00, 14,00, 13,00, 14,00`
  → rango 12,0–14,0 %, mediana 14,0 %.
- **Rune:** `31,00, 28,99, 28,99, 30,99, 30,99, 29,99, 30,95, 30,99, 29,99, 29,99, 31,99, 29,99`
  → rango 29,0–32,0 %, mediana 30,5 %.

BamboUI consumió **~2,18× menos CPU** que Rune en la traza
(mediana 14,0 % vs 30,5 %) y 13,6–14,4 % frente a 26,6–28,8 % en las dos
muestras de 5 s. Es coherente con un `view` de Rune que reconstruye las 25 tarjetas y el pie completo en cada tick y un commit de layout/paint de Rune en cada frame; BamboUI actualiza paint-only las 32 barras y las dos etiquetas de frame sobre un árbol ya construido y redibuja el frame. Rune usa 12 hilos frente a 8 de BamboUI.

En reposo ambas quedan en ~0 %: en la verificación de 12 muestras de 1 s la
mediana fue 0,0 % en ambas; Rune tuvo 0 muestra(s) positiva(s) de 12
(máximo 0,0 %) y BamboUI 1 (máximo 1,0 %). Las capturas al
inicio y al final de esos 12 s fueron **idénticas byte a byte** en ambas apps,
confirmando que no hay repintados periódicos en modo 0.

## Memoria RAM completa

Todos los valores están en **kB** y en **MiB** (`kB / 1024`) para la app
animada en régimen estable (corrida 1). La columna de relación es
`Rune / BamboUI`.

### `/proc/<pid>/status`

| Métrica | BamboUI | Rune | Relación | Qué mide |
| --- | ---: | ---: | ---: | --- |
| `VmPeak` | 735,7 MiB (753.320 kB) | 1.072,2 MiB (1.097.948 kB) | 1,46× | Pico de memoria virtual del proceso |
| `VmSize` | 723,1 MiB (740.480 kB) | 1.014,6 MiB (1.038.988 kB) | 1,40× | Tamaño actual de memoria virtual |
| `VmLck` | 0 kB | 0 kB | — | Páginas bloqueadas en RAM |
| `VmPin` | 0 kB | 0 kB | — | Páginas pinneadas |
| `VmHWM` | 39,5 MiB (40.432 kB) | 55,6 MiB (56.944 kB) | 1,41× | Pico de memoria residente (high-water mark) |
| `VmRSS` | 39,5 MiB (40.432 kB) | 55,6 MiB (56.944 kB) | 1,41× | Memoria residente actual |
| `RssAnon` | 10,5 MiB (10.744 kB) | 16,9 MiB (17.264 kB) | 1,61× | Páginas anónimas residentes (heap/stack) |
| `RssFile` | 27,8 MiB (28.428 kB) | 36,3 MiB (37.136 kB) | 1,31× | Páginas de archivos mapeados (código, libs, datos) |
| `RssShmem` | 1,2 MiB (1.260 kB) | 2,5 MiB (2.544 kB) | 2,02× | Páginas de memoria compartida (shmem) |
| `VmData` | 90,7 MiB (92.868 kB) | 89,2 MiB (91.368 kB) | 0,98× | Segmento de datos + heap + stack virtual |
| `VmStk` | 0,1 MiB (132 kB) | 0,3 MiB (352 kB) | 2,67× | Stack mapeado |
| `VmExe` | 16 kB | 25.356 kB | ≈1.585× | Segmento de texto ejecutable del binario |
| `VmLib` | 42,0 MiB (42.988 kB) | 20,7 MiB (21.232 kB) | 0,49× | Código de librerías compartidas mapeadas |
| `VmPTE` | 0,3 MiB (316 kB) | 0,3 MiB (356 kB) | 1,13× | Page table entries |
| `VmSwap` | 0 kB | 0 kB | — | Memoria en swap |
| `HugetlbPages` | 0 kB | 0 kB | — | Páginas huge de hugetlbfs |

### `/proc/<pid>/smaps_rollup`

| Métrica | BamboUI | Rune | Relación | Qué mide |
| --- | ---: | ---: | ---: | --- |
| `Rss` | 39,5 MiB (40.432 kB) | 55,6 MiB (56.944 kB) | 1,41× | Residente total |
| `Pss` | 26,8 MiB (27.402 kB) | 45,3 MiB (46.353 kB) | 1,69× | Residente proporcional (RAM real compartida) |
| `Pss_Dirty` | 10,7 MiB (10.932 kB) | 17,2 MiB (17.589 kB) | 1,61× | PSS de páginas sucias |
| `Pss_Anon` | 10,5 MiB (10.744 kB) | 16,9 MiB (17.264 kB) | 1,61× | PSS de memoria anónima |
| `Pss_File` | 15,2 MiB (15.610 kB) | 26,8 MiB (27.399 kB) | 1,76× | PSS de páginas de archivo |
| `Pss_Shmem` | 1,0 MiB (1.047 kB) | 1,6 MiB (1.689 kB) | 1,61× | PSS de memoria compartida |
| `Shared_Clean` | 15.604 kB | 12.836 kB | 0,82× | Páginas compartidas limpias |
| `Shared_Dirty` | 108 kB | 452 kB | 4,19× | Páginas compartidas sucias |
| `Private_Clean` | 13.832 kB | 26.260 kB | 1,90× | Páginas privadas limpias |
| `Private_Dirty` | 10.888 kB | 17.396 kB | 1,60× | Páginas privadas sucias |
| `Referenced` | 39,5 MiB (40.432 kB) | 55,6 MiB (56.944 kB) | 1,41× | Páginas referenciadas por la MMU |
| `Anonymous` | 10,5 MiB (10.744 kB) | 16,9 MiB (17.264 kB) | 1,61× | Memoria anónima residente |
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
| `size` | 723,1 MiB (740.480 kB) | 1.014,6 MiB (1.038.988 kB) | 1,40× | Tamaño virtual total |
| `resident` | 39,5 MiB (40.432 kB) | 55,6 MiB (56.952 kB) | 1,41× | Residente |
| `shared` | 29,0 MiB (29.688 kB) | 38,8 MiB (39.680 kB) | 1,34× | Compartido |
| `text` | 0,0 MiB (16 kB) | 24,8 MiB (25.356 kB) | ≈1.585× | Texto ejecutable |
| `lib` | 0 kB | 0 kB | — | Librerías |
| `data` | 90,8 MiB (93.000 kB) | 89,6 MiB (91.720 kB) | 0,99× | Datos + stack |
| `dt` | 0 kB | 0 kB | — | Páginas sucias |

**Variación entre las dos corridas animadas:** en la corrida 2, BamboUI movió `VmRSS` +16 kB, `Pss` +16 kB, `RssAnon` +16 kB, `Private_Dirty` +512 kB; Rune movió `VmRSS` -724 kB, `Pss` -744 kB, `RssAnon` -496 kB, `Private_Dirty` -488 kB. La memoria es estable entre corridas.

### Memoria en reposo

Medición con `BENCH_ANIM=0` tras 3 s de asentamiento:

| Métrica | BamboUI | Rune |
| --- | ---: | ---: |
| `VmRSS` (corrida 1) | 35,7 MiB (36.600 kB) | 48,2 MiB (49.332 kB) |
| `Pss` (corrida 1) | 23,1 MiB (23.692 kB) | 37,8 MiB (38.703 kB) |
| `RssAnon` (corrida 1) | 6,9 MiB (7.108 kB) | **10,5 MiB** |
| `Private_Dirty` (corrida 1) | 7,1 MiB (7.256 kB) | **10,6 MiB** |
| Repetición `VmRSS` (corrida 2) | 35,8 MiB (36.668 kB) | 47,9 MiB (49.100 kB) |
| Repetición `Pss` (corrida 2) | 23,2 MiB (23.710 kB) | 37,6 MiB (38.469 kB) |
| Repetición `RssAnon` (corrida 2) | 6,9 MiB (7.116 kB) | 9,4 MiB (9.656 kB) |
| Repetición `Private_Dirty` (corrida 2) | 7,1 MiB (7.264 kB) | **10,6 MiB** |
| Hilos (reposo) | 8 | 12 |

En reposo Rune usa 1,35× el `VmRSS` de BamboUI (48,2 vs 35,7 MiB), 1,63× el `Pss` (37,8 vs 23,1 MiB) y 1,33× la memoria anónima (9,3 vs 6,9 MiB).

### Tamaño en disco y otros datos

| Dato | BamboUI | Rune |
| --- | ---: | ---: |
| Ejecutable de la app | 36,6 KB (0,0 MiB) | 35.554,8 KB (34,7 MiB) |
| Librería principal | `libbamboo.so` 28.288,2 KB (27,6 MiB) | Enlazada estáticamente en el binario |
| App + librería principal | ~28.324,8 KB (27,7 MiB) | 35.554,8 KB (34,7 MiB) |
| Dependencias dinámicas (`ldd`) | `libbamboo.so`, `libstdc++`, `libssl`, `libcrypto`, `libicuuc`, `libicudata`, `libc` | `libgcc_s`, `libm`, `libc` (Vulkan/GL se cargan desde `wgpu`) |
| ICD Vulkan mapeados en ejecución | `libvulkan_intel.so`, `libvulkan_intel_hasvk.so` (~6 MiB RSS) | `libvulkan_intel.so`, `libvulkan_intel_hasvk.so` |
| Hilos (`Threads`) | 8 en reposo, 8 animando | 12 |

El binario de Rune en `target/release` está strippado (`strip = "symbols"`),
pero incluye las features default del proyecto (tooling/devtools/headless,
códecs, fuentes embebidas, etc.) y el runtime completo. Un build lean con
`default-features = false` sería más pequeño, pero se midió el
comportamiento por defecto para no alterar la app de referencia.

## Lectura de los resultados

- **Inicialización:** Rune abrió la ventana algo antes (272,0 vs 332,0 ms) y consumió algo
  menos CPU hasta visible (0,13 vs 0,14 s); BamboUI llegó antes al primer render
  (64,6 vs 94,5 ms) y consumió menos CPU que Rune en el arranque completo del
  benchmark (ver tabla). Al limitar el loader a los ICD de la GPU,
  BamboUI recortó drásticamente RAM y tiempo de arranque respecto a la corrida
  anterior. La mayor parte del tiempo restante hasta la ventana visible es carga de proceso/GLFW/X11/WM, no la inicialización Vulkan: el log de arranque de BamboUI marca ~132–176 ms totales hasta el primer frame, con `device` ~31–44 ms y `pipelines` ~27–41 ms.
- **Reposo:** las dos apps son event-driven cuando la animación está apagada;
  ambas quedaron en ~0 % de CPU en la traza de verificación (Rune con
  0 muestra(s) positiva(s) de 12, máximo 0,0 %; BamboUI con 1,
  máximo 1,0 %). Las capturas a 12 s fueron idénticas byte a byte en ambos
  casos: no hay repintados periódicos.
- **Animación 60 Hz:** BamboUI consumió ~2,18× menos CPU en la traza
  (mediana 14,0 % vs 30,5 %) y 13,6–14,4 % frente a 26,6–28,8 % en las
  muestras de 5 s. Es coherente con un `view` de Rune que reconstruye las 25 tarjetas y el pie completo en cada tick y un commit de layout/paint de Rune en cada frame; BamboUI actualiza paint-only las 32 barras y las dos etiquetas de frame sobre un árbol ya construido y redibuja el frame. Rune usa 12 hilos frente a 8 de BamboUI.
- **RAM:** BamboUI usa **~1,41× menos RSS** (39,5 vs 55,6 MiB),
  **~1,69× menos PSS** (26,8 vs 45,3 MiB), **~1,61× menos memoria anónima**
  (10,5 vs 16,9 MiB) y **~1,60× menos `Private_Dirty`**
  (10,6 vs 17,0 MiB). La diferencia que queda está sobre todo en `RssFile` y `RssAnon` (ver tabla): Rune no arrastra `libbamboo.so` ni `libicu`/`libssl`, pero a cambio su ejecutable estático ocupa 24,8 MiB de `VmExe` frente a 16 kB de BamboUI. En `RssShmem` Rune usa más que BamboUI (2,5 vs 1,2 MiB), una fracción pequeña del total.
- **Memoria virtual:** BamboUI tiene menos `VmSize` (723,1 vs 1.014,6 MiB,
  0,71×) y `VmPeak` (735,7 vs 1.072,2 MiB, 0,69×) al no mapear
  todos los ICD y sus dependencias. BamboUI tiene más `VmData` virtual (90,7 vs 89,2 MiB)
  y más `VmLib` (42,0 vs 20,7 MiB); Rune tiene `VmExe` de 24,8 MiB
  frente a 16 kB de BamboUI. Es memoria virtual, no residente.
- **Puntos en común:** ambas terminaron sin swap, sin hugepages, sin páginas
  bloqueadas/pinneadas y con 0 kB en KSM/LazyFree. `RssShmem` mide 1,2 MiB en
  BamboUI frente a 2,5 MiB en Rune (`Pss_Shmem` 1,0 vs 1,6 MiB), una fracción pequeña del total.
- **Tamaño en disco:** BamboUI ocupa ~27,7 MiB frente a 34,7 MiB de Rune (~25 % más en Rune). El binario de Rune incluye tooling/headless/codecs por sus features default; no se intentó minimizar su tamaño.
- **Hilos:** BamboUI usa 8 hilos; Rune usa 12 (incluye workers de su runtime, fuentes/GPU/tooling). El porcentaje de CPU incluye todos ellos.

## Limitaciones y honestidad sobre la medición

- **Caché caliente:** los datos son warm start; la primera apertura en frío
  de Rune tras compilar tardó ~1,99 s en `FIRST_RENDER_US` por la
  compilación/caché de pipelines Vulkan (luego la caché queda caliente).
  BamboUI también usa caché de shaders/pipelines/discos. Las tablas usan las
  corridas con caché caliente.
- **Carga de fondo y PSS compartido:** el escritorio tenía Xorg, Mutter y
  apps de fondo; el `loadavg` fue 2,01 al inicio y 2,25 al final (1/5/15 min: 2,01/2,69/2,85 → 2,25/2,52/2,77). No se usó entorno aislado ni `taskset`. No
  compares PSS absolutos entre páginas medidas en sesiones distintas; dentro
  de esta sesión la comparación relativa es válida.
- **Selección de ICD Vulkan:** la heurística de BamboUI usa el driver DRM de
  las tarjetas con un conector `connected`. En portátiles híbridos eso puede
  limitar Vulkan a la GPU del compositor (normalmente la integrada) aunque la
  app pida `HighPerformance`; para forzar la dGPU el usuario puede definir
  `VK_DRIVER_FILES`/`VK_ICD_FILENAMES` o `BAMBOO_VULKAN_ICD`. Si no hay
  conectores conectados, el driver es desconocido o falta el manifiesto, se
  usa el loader completo (comportamiento anterior). La duración de la
  mutación de entorno es breve y está serializada con un mutex, pero es una
  variable de proceso que se restaura tras pedir el adapter.
- **Rune es pre-release:** se midió la rama `dev` en el commit `9c66617`
  (versión 0.0.1; el proyecto no publica aún una release estable y
  recomienda fijar revs de `dev`). Los resultados pueden cambiar entre
  commits. Se usaron las features **default** de Rune y su perfil release.
- **`CpuFirst::Off` en Rune:** por defecto Rune en Linux abre ventanas opacas
  con `CpuPainter` y entrega a la GPU en segundo plano. Se forzó
  `CpuFirst::Off` para medir el primer frame y el render directamente en GPU
  contra BamboUI; un Rune por defecto podría mostrar ventana aún antes, pero
  con primeros frames pintados en CPU.
- **Tipografía:** BamboUI usa Inter embebida con pesos reales. Rune también
  embebe Inter por defecto (Regular/Medium/SemiBold) y usa pesos
  400/500/600/700; el 700 se resuelve con la variante más cercana. La altura
  de línea por defecto de Rune es 1,25× el tamaño, distinta de las métricas
  de BamboUI. La escena coincide en contenido, datos, colores, layout y
  fórmulas, pero el rasterizado de glifos no es idéntico píxel a píxel.
- **Implementación de la app Rune:** dibuja la escena con los builders
  idiomáticos `col/row/el/text` y reconstruye todo el árbol en cada `view`;
  no usa `memo`/caché de subtrees estáticos para las tarjetas. Un Rune
  optimizado con memoización o actualizaciones live-only podría consumir menos
  CPU en animación; se midió la app de referencia completa, no el mínimo
  teórico del framework. BamboUI también reconstruye su vista en cada tick.
- **Verificación de animación:** se repitieron las capturas de la ventana
  animada (tres por app, separadas ~1,04–1,06 s) y se comprobó que ambas
  avanzan; no se releyó manualmente el contador de frame en esta corrida.
  Las cifras de CPU de animación son estables en las dos muestras de 5 s y
  en la traza de 12 s.
- **Memoria y CPU instantáneas:** las cifras son muestras de régimen; se
  incluyen dos corridas animadas y dos en reposo, con variación pequeña (kB
  en RAM; décimas de punto porcentual en CPU de animación). El campo `code`
  de cada tarjeta se genera con el mismo xorshift32 pero no se dibuja. No hay
  interacción de usuario ni contenido externo.
- **VRAM:** no se midió memoria de GPU dedicada por proceso; en esta máquina
  Intel integrada no hay una métrica tipo `nvidia-smi`. El coste del driver
  que vive en buffers mapeados está dentro de RSS/PSS (y parte de las
  asignaciones GPU de Rune puede no reflejarse en esas métricas).
- **Renders distintos:** BamboUI y Rune tienen modelos de pintado,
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

# Rune (repo oficial; commit medido 9c66617, rama dev, pre-release)
cd /home/julian/Documentos/Proyectos/rune
cargo build --release -p rune_random_bench
BENCH_ANIM=1 ./target/release/rune_random_bench
BENCH_ANIM=0 ./target/release/rune_random_bench
```

El crate de Rune vive en `examples/random_bench/` dentro del repo
`https://github.com/anomalyco/rune.git` (crate de ejemplo añadido al
workspace; no toca el core de Rune). Usa `rust-toolchain.toml` (1.99.1), las
features default de Rune y configura `CpuFirst::Off` en
`examples/random_bench/src/main.rs` para render GPU directo. `RUNE_GPU_LOG=1`
muestra el adaptador Vulkan elegido. Todas las cifras (esta corrida y la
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
- [Arquitectura: Renderer](../../../architecture/renderer.md) — pipeline GPU de
  BamboUI.
- Repositorio de Rune: <https://github.com/anomalyco/rune>.
- Ejemplos usados: `examples/random_bench/` (BamboUI) y
  `examples/random_bench/` (repo Rune).
