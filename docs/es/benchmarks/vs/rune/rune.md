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

> 🌐 [Read in English](../../../../en/benchmarks/vs/rune/rune.md)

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
| Tiempo hasta ventana visible | **Rune** | 191,5 ms vs 212,0 ms (~1,11× antes; rangos solapados) |
| Tiempo hasta primer render | **BamboUI** | 39,7 ms vs 68,7 ms (~1,73× más rápido) |
| CPU de inicialización hasta visible | **Empate** | 0,13 s vs 0,13 s |
| CPU en reposo | **Empate** | ~0 % ambos; capturas idénticas tras 12 s |
| CPU animando a 60 Hz | **BamboUI** | 22,8–23,4 % vs 33,4–34,4 % (traza 25,0 vs 34,0 %, ~1,36×) |
| RAM residente (RSS, animada) | **BamboUI** | 39,5 MiB vs 55,2 MiB (Rune 1,40×; ~40 % más) |
| RAM real compartida (PSS, animada) | **BamboUI** | 27,6 MiB vs 45,6 MiB (Rune 1,65×; ~65 % más) |
| RAM anónima / privada sucia | **BamboUI** | 10,4 vs 16,6 MiB anónima (1,60×); 10,5 vs 16,7 MiB sucia privada (1,59×) |
| Memoria virtual (`VmSize`) | **BamboUI** | 651,2 vs 950,7 MiB (Rune 1,46×) |
| Tamaño en disco (app + librería) | **BamboUI** | ~27,6 MiB vs ~34,7 MiB en Rune (Rune ~26 % más) |
| Hilos del proceso | **BamboUI** | 8 (7–8 en una muestra animada) vs 12 |

Tras restringir BamboUI el loader Vulkan a los ICD de la GPU del compositor,
BamboUI es más ligero que Rune en **todas las métricas de RAM** (RSS −28 %,
PSS −39 %, anónima −37 %, sucia privada −37 %), y también en **CPU sostenida
de animación** (Rune consume ~1,4–1,5× más CPU), **primer render**,
**tamaño en disco** e **hilos**. Rune aún abre la ventana visible unos 20 ms
antes en la mediana (con rangos solapados) y empata en CPU hasta visible.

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
| PSS | 82,1 MiB | **27,6 MiB** |
| RssAnon / anónima | 28,5 MiB | **10,4 MiB** |
| Dirty privada | 28,6 MiB | **10,5 MiB** |
| `VmSize` | 1.034,9 MiB | **651,2 MiB** |
| Primer render (mediana) | 66,8 ms | **39,7 ms** |
| Ventana visible (mediana) | 282,8 ms | **212,0 ms** |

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
| Carga de fondo | `loadavg` 2,74 al inicio y 1,88 al final (5/15 min: 1,99/1,44 → 1,93/1,47) |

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
| BamboUI | `examples/random_bench/{main.cpp,view.cpp,view.hpp}` | C++20, CMake `Release`, target `bamboo_random_bench_example` | 27,4 KB + `libbamboo.so` 28.278,3 KB (27,6 MiB) |
| Rune | `rune/examples/random_bench/{Cargo.toml,src/main.rs,README.md}` (crate de ejemplo, sin tocar el core) | `cargo build --release -p rune_random_bench` | 35.554,8 KB (34,7 MiB), enlazado estáticamente (`libgcc_s`, `libm`, `libc`) |

- **BamboUI** se midió sobre el commit `404f626` con el cambio local de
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
   separadas ~1,04–1,06 s) para confirmar que ambas apps siguen animando.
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
| Spawn → ventana X visible (mediana) | 212,0 ms | **191,5 ms** | Rune 0,90× |
| Rango de 5 arranques | 185,5–240,9 ms | 185,9–198,5 ms | — |
| Primer render reportado (mediana) | **39,7 ms** | 68,7 ms | Rune 1,73× |
| Rango de primer render | 28,6–45,5 ms | 62,2–77,6 ms | — |
| CPU hasta ventana visible (mediana) | 0,13 s | 0,13 s | 1,00× |
| Rango CPU hasta visible | 0,12–0,13 s | 0,12–0,13 s | — |

### Muestras individuales

| Run | BamboUI visible | BamboUI primer render | BamboUI CPU | Rune visible | Rune primer render | Rune CPU |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 185,5 ms | 28,6 ms | 0,12 s | 187,5 ms | 77,6 ms | 0,12 s |
| 2 | 240,9 ms | 45,5 ms | 0,13 s | 185,9 ms | 75,5 ms | 0,13 s |
| 3 | 212,0 ms | 39,7 ms | 0,13 s | 198,5 ms | 67,2 ms | 0,13 s |
| 4 | 225,0 ms | 41,8 ms | 0,13 s | 192,8 ms | 68,7 ms | 0,12 s |
| 5 | 204,5 ms | 33,9 ms | 0,13 s | 191,5 ms | 62,2 ms | 0,13 s |

En esta escena y máquina, Rune mostró la ventana visible ~20 ms antes en la
mediana (~1,11×; los rangos se solapan y BamboUI tiene un arranque individual
de 185,5 ms), mientras el CPU hasta visible quedó empatado (0,13 s). BamboUI
entró al primer render ~29 ms antes (~1,73×). La mayor parte del tiempo
restante hasta la ventana visible es carga de proceso/GLFW/X11/WM, no la
inicialización Vulkan: el log de arranque de BamboUI marca ~94–112 ms totales
hasta el primer frame, con `device` ~22–25 ms y `pipelines` ~19–26 ms.

## CPU

| Modo | BamboUI | Rune |
| --- | ---: | ---: |
| Reposo, muestra de 5 s (corrida 1) | **0,2 %** (0,01 s CPU) | 0,0 % (0,00 s CPU) |
| Reposo, muestra de 5 s (corrida 2) | **0,0 %** (0,00 s CPU) | **0,0 %** (0,00 s CPU) |
| CPU total desde el lanzamiento en reposo (corrida 1 / 2) | 0,14 / 0,15 s | 0,12 / 0,13 s |
| Animación 60 Hz, muestra de 5 s (corrida 1) | **22,8 %** (1,14 s CPU) | 33,4 % (1,67 s CPU) |
| Animación 60 Hz, muestra de 5 s (corrida 2) | **23,4 %** (1,17 s CPU) | 34,4 % (1,72 s CPU) |
| CPU total desde el lanzamiento en animación (corrida 1 / 2) | **2,04 / 2,04 s** | 2,93 / 2,89 s |
| Hilos del proceso (reposo / animación) | **8 / 7–8** | 12 / 12 |

### Traza continua de 12 s a 60 Hz

Valores en % de un núcleo, una muestra por segundo:

- **BamboUI:** `24,00, 27,99, 24,99, 23,99, 28,98, 24,99, 24,99, 26,99, 22,99, 25,99, 27,99, 22,99`
  → rango 23,0–29,0 %, mediana 25,0 %.
- **Rune:** `34,00, 36,99, 32,98, 33,99, 34,99, 27,99, 33,99, 34,98, 33,99, 33,99, 37,98, 33,99`
  → rango 28,0–38,0 %, mediana 34,0 %.

En CPU sostenida BamboUI consume bastante menos: **25,0 % vs 34,0 %** de
mediana en la traza (~1,36× más CPU en Rune; en las muestras de 5 s, Rune
33,4–34,4 % frente a BamboUI 22,8–23,4 %, ~1,4–1,5×). Rune usa 12 hilos
frente a 7–8 de BamboUI. En reposo ambas quedan en ~0 %: la verificación de
12 muestras de 1 s dio 0,0 % en Rune en las 12 y 0,0 % en BamboUI con un único
tick de 2 % en una muestra; las capturas al inicio y al final de esos 12 s
fueron **idénticas byte a byte** en ambas apps, confirmando que no hay
repintados periódicos en modo 0.

## Memoria RAM completa

Todos los valores están en **kB** y en **MiB** (`kB / 1024`) para la app
animada en régimen estable (corrida 1). La columna de relación es
`Rune / BamboUI`.

### `/proc/<pid>/status`

| Métrica | BamboUI | Rune | Relación | Qué mide |
| --- | ---: | ---: | ---: | --- |
| `VmPeak` | 689,5 MiB (706.004 kB) | 1008,2 MiB (1.032.380 kB) | 1,46× | Pico de memoria virtual del proceso |
| `VmSize` | 651,2 MiB (666.800 kB) | 950,7 MiB (973.520 kB) | 1,46× | Tamaño actual de memoria virtual |
| `VmLck` | 0 kB | 0 kB | — | Páginas bloqueadas en RAM |
| `VmPin` | 0 kB | 0 kB | — | Páginas pinneadas |
| `VmHWM` | 39,5 MiB (40.488 kB) | 55,2 MiB (56.556 kB) | 1,40× | Pico de memoria residente (high-water mark) |
| `VmRSS` | 39,5 MiB (40.488 kB) | 55,2 MiB (56.556 kB) | 1,40× | Memoria residente actual |
| `RssAnon` | 10,4 MiB (10.620 kB) | 16,6 MiB (16.968 kB) | 1,60× | Páginas anónimas residentes (heap/stack) |
| `RssFile` | 27,9 MiB (28.608 kB) | 36,2 MiB (37.044 kB) | 1,29× | Páginas de archivos mapeados (código, libs, datos) |
| `RssShmem` | 1,2 MiB (1260 kB) | 2,5 MiB (2544 kB) | 2,02× | Páginas de memoria compartida (shmem) |
| `VmData` | 82,6 MiB (84.544 kB) | 88,8 MiB (90.956 kB) | 1,08× | Segmento de datos + heap + stack virtual |
| `VmStk` | 0,1 MiB (132 kB) | 0,3 MiB (348 kB) | 2,64× | Stack mapeado |
| `VmExe` | 12 kB | 25.356 kB | ≈2113× | Segmento de texto ejecutable del binario |
| `VmLib` | 42,0 MiB (42.980 kB) | 20,7 MiB (21.232 kB) | 0,49× | Código de librerías compartidas mapeadas |
| `VmPTE` | 0,3 MiB (308 kB) | 0,3 MiB (340 kB) | 1,10× | Page table entries |
| `VmSwap` | 0 kB | 0 kB | — | Memoria en swap |
| `HugetlbPages` | 0 kB | 0 kB | — | Páginas huge de hugetlbfs |

### `/proc/<pid>/smaps_rollup`

| Métrica | BamboUI | Rune | Relación | Qué mide |
| --- | ---: | ---: | ---: | --- |
| `Rss` | 39,5 MiB (40.496 kB) | 55,2 MiB (56.564 kB) | 1,40× | Residente total |
| `Pss` | 27,6 MiB (28.280 kB) | 45,6 MiB (46.649 kB) | 1,65× | Residente proporcional (RAM real compartida) |
| `Pss_Dirty` | 10,6 MiB (10.816 kB) | 16,9 MiB (17.315 kB) | 1,60× | PSS de páginas sucias |
| `Pss_Anon` | 10,4 MiB (10.628 kB) | 16,6 MiB (16.976 kB) | 1,60× | PSS de memoria anónima |
| `Pss_File` | 16,2 MiB (16.604 kB) | 27,3 MiB (27.983 kB) | 1,69× | PSS de páginas de archivo |
| `Pss_Shmem` | 1,0 MiB (1047 kB) | 1,6 MiB (1689 kB) | 1,61× | PSS de memoria compartida |
| `Shared_Clean` | 15.648 kB | 13.000 kB | 0,83× | Páginas compartidas limpias |
| `Shared_Dirty` | 108 kB | 456 kB | 4,22× | Páginas compartidas sucias |
| `Private_Clean` | 13.968 kB | 25.988 kB | 1,86× | Páginas privadas limpias |
| `Private_Dirty` | 10.772 kB | 17.120 kB | 1,59× | Páginas privadas sucias |
| `Referenced` | 39,5 MiB (40.496 kB) | 55,2 MiB (56.564 kB) | 1,40× | Páginas referenciadas por la MMU |
| `Anonymous` | 10,4 MiB (10.628 kB) | 16,6 MiB (16.976 kB) | 1,60× | Memoria anónima residente |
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
| `size` | 651,2 MiB (666.800 kB) | 950,7 MiB (973.520 kB) | 1,46× | Tamaño virtual total |
| `resident` | 39,5 MiB (40.496 kB) | 55,2 MiB (56.564 kB) | 1,40× | Residente |
| `shared` | 29,2 MiB (29.868 kB) | 38,7 MiB (39.588 kB) | 1,33× | Compartido |
| `text` | 0,0 MiB (12 kB) | 24,8 MiB (25.356 kB) | ≈2113× | Texto ejecutable |
| `lib` | 0 kB | 0 kB | — | Librerías |
| `data` | 82,7 MiB (84.676 kB) | 89,2 MiB (91.304 kB) | 1,08× | Datos + stack |
| `dt` | 0 kB | 0 kB | — | Páginas sucias |

**Variación entre las dos corridas animadas:** en la corrida 2, BamboUI movió
`VmRSS` +88 kB, `Pss` +21 kB, `RssAnon` +20 kB y `Private_Dirty`
+508 kB respecto a la corrida 1; Rune movió `VmRSS` +440 kB, `Pss`
+477 kB, `RssAnon` 0 kB y `Private_Dirty` −4 kB. La memoria es estable
entre corridas.

### Memoria en reposo

Medición con `BENCH_ANIM=0` tras 3 s de asentamiento:

| Métrica | BamboUI | Rune |
| --- | ---: | ---: |
| `VmRSS` (corrida 1) | 36,2 MiB (37.036 kB) | 48,0 MiB (49.164 kB) |
| `Pss` (corrida 1) | 24,2 MiB (24.803 kB) | 38,3 MiB (39.264 kB) |
| `RssAnon` (corrida 1) | 7,0 MiB (7140 kB) | 9,2 MiB (9468 kB) |
| `Private_Dirty` (corrida 1) | 7,1 MiB (7284 kB) | 9,4 MiB (9576 kB) |
| Repetición `VmRSS` (corrida 2) | 36,1 MiB (36.992 kB) | 47,8 MiB (48.956 kB) |
| Repetición `Pss` (corrida 2) | 24,2 MiB (24.801 kB) | 38,2 MiB (39.124 kB) |
| Repetición `RssAnon` (corrida 2) | 7,0 MiB (7148 kB) | 9,2 MiB (9384 kB) |
| Repetición `Private_Dirty` (corrida 2) | 7,1 MiB (7292 kB) | 9,3 MiB (9492 kB) |
| Hilos (reposo) | 8 | 12 |

En reposo BamboUI usa ~0,75× del `VmRSS` de Rune (36,2 vs 48,0 MiB),
~0,63× de `Pss` (24,2 vs 38,3 MiB) y ~0,74× de memoria anónima/sucia
privada (7,0 vs 9,2 MiB; 7,1 vs 9,4 MiB).

### Tamaño en disco y otros datos

| Dato | BamboUI | Rune |
| --- | ---: | ---: |
| Ejecutable de la app | 27,4 KB (0,0 MiB) | 35.554,8 KB (34,7 MiB) |
| Librería principal | `libbamboo.so` 28.278,3 KB (27,6 MiB) | Enlazada estáticamente en el binario |
| App + librería principal | ~28.305,7 KB (27,6 MiB) | 35.554,8 KB (34,7 MiB) |
| Dependencias dinámicas (`ldd`) | `libbamboo.so`, `libstdc++`, `libssl`, `libcrypto`, `libicuuc`, `libicudata`, `libc` | `libgcc_s`, `libm`, `libc` (Vulkan/GL se cargan desde `wgpu`) |
| ICD Vulkan mapeados en ejecución | `libvulkan_intel.so`, `libvulkan_intel_hasvk.so` (~6 MiB RSS) | `libvulkan_intel.so`, `libvulkan_intel_hasvk.so` |
| Hilos (`Threads`) | 8 en reposo, 7–8 animando | 12 |

El binario de Rune en `target/release` está strippado (`strip = "symbols"`),
pero incluye las features default del proyecto (tooling/devtools/headless,
códecs, fuentes embebidas, etc.) y el runtime completo. Un build lean con
`default-features = false` sería más pequeño, pero se midió el
comportamiento por defecto para no alterar la app de referencia.

## Lectura de los resultados

- **Inicialización:** Rune sigue abriendo la ventana visible algo antes en la
  mediana (191,5 vs 212,0 ms; ~1,11×) con rangos solapados y un rango más
  estrecho, pero el CPU hasta visible queda empatado (0,12–0,13 s ambos).
  BamboUI entra al primer `view`/`build` bastante antes (~1,73×: 39,7 vs
  68,7 ms). Al eliminar la precarga de ICD ajenos, BamboUI recortó ~50 ms en
  primer render y ~70 ms en ventana visible respecto a la corrida anterior,
  aunque la carga del sistema también era más baja en esta sesión.
- **Reposo:** las dos apps son event-driven en `BENCH_ANIM=0`; ambas quedaron
  en ~0 % en la traza de 12 s y las capturas a 12 s fueron idénticas byte a
  byte. BamboUI tuvo un tick aislado de 2 % en la traza de verificación; Rune
  quedó en 0,0 % en todas las muestras.
- **Animación 60 Hz:** BamboUI consume **~1,36× menos CPU** en la traza
  (25,0 % vs 34,0 % de un núcleo) y ~1,4–1,5× menos en las dos muestras de
  5 s (22,8–23,4 % vs 33,4–34,4 %). Rune usa 12 hilos frente a 7–8 de
  BamboUI. Ambas apps reconstruyen el árbol de vista en cada tick, pero el
  coste de layout/paint y renderer por frame de BamboUI es menor en esta
  escena.
- **RAM:** tras limitar el loader al ICD de la GPU del compositor, BamboUI es
  más ligero que Rune en todas las métricas: **RSS 39,5 vs 55,2 MiB
  (0,72×)**, **PSS 27,6 vs 45,6 MiB (0,61×)**, **RssAnon/Anonymous 10,4 vs
  16,6 MiB (0,63×)** y **Private_Dirty 10,5 vs 16,7 MiB (0,63×)**. La
  diferencia que queda está sobre todo en `RssFile` (27,9 vs 36,2 MiB) y
  `RssAnon` (10,4 vs 16,6 MiB): Rune no arrastra `libbamboo.so` ni
  `libicu`/`libssl`, pero a cambio su ejecutable estático ocupa 24,8 MiB de
  `VmExe` frente a 12 kB de BamboUI. En `RssShmem` Rune usa más (2,5 vs
  1,2 MiB), una fracción pequeña del total.
- **Memoria virtual:** BamboUI tiene ahora bastante menos `VmSize`
  (651,2 vs 950,7 MiB, 0,69×) y `VmPeak` (689,5 vs 1.008,2 MiB) al no mapear
  todos los ICD y sus dependencias. Su `VmLib` sube relativamente a Rune
  (42,0 vs 20,7 MiB) por las librerías dinámicas, mientras Rune tiene un
  `VmExe` mucho mayor (24,8 MiB).
- **Puntos en común:** ambas terminaron sin swap, sin hugepages, sin páginas
  bloqueadas/pinneadas y con 0 kB en KSM/LazyFree.
- **Tamaño en disco:** BamboUI ocupa ~27,6 MiB frente a 34,7 MiB de Rune
  (~26 % más en Rune). El binario de Rune incluye tooling/headless/codecs por
  sus features default; no se intentó minimizar su tamaño.
- **Hilos:** BamboUI usa 8 hilos (7 en una muestra animada); Rune 12 (incluye
  workers de su runtime, fuentes/GPU/tooling). El porcentaje de CPU incluye
  todos ellos.

## Limitaciones y honestidad sobre la medición

- **Caché caliente:** los datos son warm start; la primera apertura en frío
  de Rune tras compilar tardó ~1,99 s en `FIRST_RENDER_US` por la
  compilación/caché de pipelines Vulkan (luego la caché queda caliente).
  BamboUI también usa caché de shaders/pipelines/discos. Las tablas usan las
  corridas con caché caliente.
- **Carga de fondo y PSS compartido:** el escritorio tenía Xorg, Mutter y
  apps de fondo; el `loadavg` fue 2,74 → 1,88 y las medias de 5/15 min
  estuvieron alrededor de 2/1,4. No se usó entorno aislado ni `taskset`. No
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
