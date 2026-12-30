---
title: "BamboUI vs egui"
group: benchmarks
order: 20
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

> 🌐 [Read in English](../../../../en/benchmarks/vs/egui/egui.md)

# BamboUI vs egui

Comparación real entre **BamboUI** (C++20, Dawn/WebGPU sobre Vulkan) y
**egui/eframe** (Rust, `wgpu` sobre Vulkan, repo oficial de emilk) corriendo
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
| Tiempo hasta ventana visible | **BamboUI** | 215,3 ms vs 349,5 ms (~1,62× más rápido) |
| Tiempo hasta primer render | **BamboUI** | 33,1 ms vs 138,7 ms (~4,19× más rápido) |
| CPU de inicialización hasta visible | **BamboUI** | 0,12 s vs 0,31 s (~2,58× menos) |
| CPU en reposo | **Empate** | 0,2 % vs 0,0 % (ambos casi nulos) |
| CPU animando a 60 Hz | **egui** | 14,0–14,2 % vs 26,0–26,4 % (traza 13,5 vs 26,0 %, ~1,93× menos en egui) |
| RAM residente (RSS, animada) | **BamboUI** | 39,6 MiB vs 139,0 MiB (egui usa 3,51× el de BamboUI) |
| RAM real compartida (PSS, animada) | **BamboUI** | 26,9 MiB vs 80,2 MiB (egui usa 2,98× el de BamboUI) |
| RAM anónima / privada sucia | **BamboUI** | 10,4 vs 29,3 MiB anónima (2,82×); 10,6 vs 29,5 MiB sucia privada (2,80×) |
| Memoria virtual total (`VmSize`) | **BamboUI** | 723,2 vs 1.330,1 MiB (egui 1,84×) |
| Tamaño en disco (app + librería) | **egui** | ~20,8 MiB vs ~27,6 MiB en BamboUI (~25 % menos en egui) |
| Hilos del proceso | **BamboUI** | 8 vs 9 en reposo / 10 animando en egui |

BamboUI arranca antes, consume mucha menos CPU de inicialización y ahora ocupa
bastante menos RAM que egui (~3,5× en RSS y ~3× en PSS); egui sigue sosteniendo
la animación con bastante menos CPU en esta escena (~14 % frente a ~26 % de un
núcleo) y su binario es más pequeño en disco, a costa de más memoria residente,
memoria virtual y un hilo adicional de temporizador.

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
| RSS (`VmRSS`) | 132,5 MiB | **39,6 MiB** |
| PSS | 122,9 MiB | **26,9 MiB** |
| RssAnon / anónima | 28,5 MiB | **10,4 MiB** |
| Dirty privada | 29,1 MiB | **10,6 MiB** |
| `VmSize` | 1.034,8 MiB | **723,2 MiB** |
| Primer render (mediana) | 65,6 ms | **33,1 ms** |
| Ventana visible (mediana) | 248,9 ms | **215,3 ms** |

En esta GPU solo se mapean ya `libvulkan_intel_hasvk.so` (~3,5 MiB RSS) y
`libvulkan_intel.so` (~2,5 MiB), en vez de los 9 ICD instalados. El gran
ahorro es no cargar drivers ajenos; el detalle completo de la causa y del
mecanismo está en [BamboUI vs Rune](../rune/rune.md#selección-de-icd-vulkan-en-bamboui).

egui usa `wgpu` sobre el loader Vulkan completo: en esta máquina sigue precargando lavapipe/libLLVM y la pila NVIDIA (~90 MiB de RSS), lo que explica buena parte de su `RssFile` y de la diferencia de RSS/PSS frente a BamboUI.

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
| Compilador Rust | rustc 1.95.0 (59807616e 2026-04-14) / cargo 1.95.0 (f2d3ce0bd 2026-03-21) |
| Build BamboUI | CMake `Release`, target `bamboo_random_bench_example` (commit `404f626` + cambio local de selección de ICD Vulkan) |
| Build egui | `cargo build --release -p egui_random_bench` (perfil release de egui, `opt-level = 2`) (commit `74e4dac`) |
| Backend gráfico | Vulkan vía Dawn/WebGPU en BamboUI (loader restringido al ICD de Intel); Vulkan vía `wgpu` 30.0.0 en egui (eframe 0.38.1) |
| Afinidad de CPU | Sin `taskset` en la corrida reportada |
| Carga de fondo | `loadavg` 1,24/1,28/1,11 → 2,29/1,64/1,25 (1/5/15 min) |

La máquina es un escritorio activo (Xorg, Mutter y aplicaciones de fondo).
Las dos apps se midieron de forma secuencial en la misma sesión; los datos
sirven para comparar **BamboUI contra egui** en estas condiciones,
no como valores absolutos de una máquina aislada.

Las dos apps usaron el mismo adaptador Vulkan hardware (Intel HD Graphics 2500);
en el log de arranque de egui aparece `BENCH_BACKEND AdapterInfo { ... backend: Vulkan, name: "Intel(R) HD Graphics 2500 (IVB GT1)" }`.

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
| BamboUI | `examples/random_bench/{main.cpp,view.cpp,view.hpp}` | C++20, CMake `Release`, target `bamboo_random_bench_example` | 27,4 KB + `libbamboo.so` 28.278 KB (27,6 MiB) |
| egui | `egui/examples/random_bench/{Cargo.toml,src/main.rs}` (crate nuevo, sin tocar el core) | Rust release, `cargo build --release -p egui_random_bench` | 21.286 KB (20,8 MiB), enlazado estáticamente |

- **BamboUI** se midió sobre el commit `404f626` con el ejemplo local
  `examples/random_bench` añadido y el cambio local de selección de ICD
  Vulkan. **egui** se midió en el commit `74e4dac` (egui 0.38.1). El crate de
  benchmark vive en
  `/home/julian/Documentos/Proyectos/egui/examples/random_bench`.
- **Backend elegido en egui:** `eframe` con el renderer `wgpu` por defecto.
  En esta GPU, `wgpu` oculta el adaptador Vulkan de Ivy Bridge porque Mesa
  `hasvk` declara `conformanceVersion 0.0.0.0`; sin configuración adicional
  caería a OpenGL o a llvmpipe (Vulkan software). La app fuerza
  `Backends::VULKAN` y `InstanceFlags::ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER`
  en `src/main.rs` para usar el mismo hardware Vulkan que BamboUI
  (Intel HD Graphics 2500, Mesa 25.2.8).
- **Fuentes por defecto:** BamboUI usa **Inter embebida** con pesos reales
  (regular/medium/semibold/bold). egui usa su fuente proporcional embebida por
  defecto (**Ubuntu-Light**) más Hack/NotoEmoji/iconos y fallback de fuentes
  del sistema; en egui 0.38 `FontId` no lleva eje de peso, así que los pesos
  medium/semibold/bold se aproximan con una segunda pasada desplazada
  (0,3–0,8 px). La escena coincide en contenido, datos, colores y geometría,
  pero no es una comparación píxel a píxel del rasterizador de texto.

## Metodología

1. **Arranque (`BENCH_ANIM=0`):** 5 lanzamientos por app con caché de
   shaders/discos caliente. Se mide:
   - **Spawn → ventana visible:** tiempo de reloj desde antes de `exec` hasta
     que aparece por X11 una ventana `IsViewable` con el título esperado.
     Incluye loader dinámico, creación de ventana, X11/WM y primer frame.
   - **Primer render (`FIRST_RENDER_US`):** marca que imprime cada app al
     entrar por primera vez en su función de render/construcción de vista
     En BamboUI se imprime en la construcción de la vista (`build`); en egui, al entrar
     por primera vez en su función de render. No equivale al `present` de GPU, pero es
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
   app, separadas ~1,05–1,06 s) para confirmar que ambas apps siguen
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

| Métrica | BamboUI | egui | Relación |
| --- | ---: | ---: | ---: |
| Spawn → ventana X visible (mediana) | 215,3 ms | 349,5 ms | egui 1,62× |
| Rango de 5 arranques | 189,9–221,8 ms | 295,6–379,5 ms | — |
| Primer render reportado (mediana) | 33,1 ms | 138,7 ms | egui 4,19× |
| Rango de primer render | 27,6–43,3 ms | 132,4–182,6 ms | — |
| CPU hasta ventana visible (mediana) | 0,12 s | 0,31 s | 2,58× |
| Rango CPU hasta visible | 0,12–0,13 s | 0,31–0,33 s | — |

### Muestras individuales

| Run | BamboUI visible | BamboUI primer render | BamboUI CPU | egui visible | egui primer render | egui CPU |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 189,9 ms | 27,6 ms | 0,12 s | 379,5 ms | 182,6 ms | 0,31 s |
| 2 | 217,3 ms | 32,6 ms | 0,12 s | 349,5 ms | 152,1 ms | 0,32 s |
| 3 | 221,8 ms | 43,3 ms | 0,13 s | 315,1 ms | 134,3 ms | 0,31 s |
| 4 | 215,3 ms | 33,1 ms | 0,12 s | 295,6 ms | 132,4 ms | 0,31 s |
| 5 | 190,2 ms | 36,1 ms | 0,13 s | 349,5 ms | 138,7 ms | 0,33 s |

En esta escena y máquina, BamboUI mostró la ventana visible ~134 ms antes
(~1,62×) y entró al primer render ~106 ms antes (~4,19×), consumiendo ~2,58×
menos CPU hasta visible (0,12 s frente a 0,31 s). BamboUI tiene también menos
dispersión en esta muestra (visible 189,9–221,8 ms frente a 295,6–379,5 ms de
egui, y primer render 27,6–43,3 ms frente a 132,4–182,6 ms). En egui el coste
extra está repartido entre el binario estático de 20,8 MiB, el runtime de
Rust/eframe y la inicialización de `winit` + `wgpu` (adaptador, dispositivo y
superficie Vulkan).

## CPU

| Modo | BamboUI | egui |
| --- | ---: | ---: |
| Reposo, muestra de 5 s (corrida 1) | **0,2 %** (0,01 s CPU) | **0,0 %** (0,00 s CPU) |
| Reposo, muestra de 5 s (corrida 2) | **0,2 %** (0,01 s CPU) | **0,0 %** (0,00 s CPU) |
| CPU total desde el lanzamiento en reposo (corrida 1 / 2) | 0,13 / 0,14 s | 0,30 / 0,32 s |
| Animación 60 Hz, muestra de 5 s (corrida 1) | 26,4 % (1,32 s CPU) | **14,2 %** (0,71 s CPU) |
| Animación 60 Hz, muestra de 5 s (corrida 2) | 26,0 % (1,30 s CPU) | **14,0 %** (0,70 s CPU) |
| CPU total desde el lanzamiento en animación (corrida 1 / 2) | 2,23 / 2,28 s | 1,48 / 1,40 s |
| Hilos del proceso (reposo / animación) | **8 / 8** | 9 / 10 |

### Traza continua de 12 s a 60 Hz

Valores en % de un núcleo, una muestra por segundo:

- **BamboUI:** `25,00, 26,99, 25,99, 27,98, 25,99, 24,99, 26,98, 26,99, 24,99, 27,99, 25,99, 22,99`
  → rango 23,0–28,0 %, mediana 26,0 %.
- **egui:** `13,00, 12,00, 13,00, 15,00, 14,00, 13,00, 14,99, 13,00, 14,00, 14,00, 14,99, 12,00`
  → rango 12,0–15,0 %, mediana 13,5 %.

egui consumió ~14 % de un núcleo frente a ~26 % de BamboUI: ~2× menos CPU
en la traza (mediana 13,5 % vs 26,0 %) y ~1,9× menos en las muestras de 5 s
(14,0–14,2 % vs 26,0–26,4 %). La diferencia es coherente en las dos corridas y
en las 12 muestras de 1 s; BamboUI reconstruye su árbol de vista en cada tick
y lo pinta con Dawn/WebGPU, mientras egui registra sus comandos de pintura
inmediata y los envía con `wgpu`. La medición mide el coste real de cada app en
esta escena, no solo el renderer aislado.

En reposo ambas quedan en ~0 %: en la verificación de 12 muestras de 1 s la mediana fue 0,0 % en ambas; egui tuvo 0 muestras positivas de 12 (máximo 0,0 %) y BamboUI 2 (máximo 1,0 %). Las capturas al inicio y al final de esos 12 s fueron **idénticas byte a byte** en ambas apps (sí), confirmando que no hay repintados periódicos en modo 0.

## Memoria RAM completa

Todos los valores están en **kB** y en **MiB** (`kB / 1024`) para la app
animada en régimen estable (corrida 1). La columna de relación es
`egui / BamboUI`.

### `/proc/<pid>/status`

| Métrica | BamboUI | egui | Relación | Qué mide |
| --- | ---: | ---: | ---: | --- |
| `VmPeak` | 735,8 MiB (753.500 kB) | 1.330,1 MiB (1.362.020 kB) | 1,81× | Pico de memoria virtual del proceso |
| `VmSize` | 723,2 MiB (740.524 kB) | 1.330,1 MiB (1.362.020 kB) | 1,84× | Tamaño actual de memoria virtual |
| `VmLck` | 0 kB | 0 kB | — | Páginas bloqueadas en RAM |
| `VmPin` | 0 kB | 0 kB | — | Páginas pinneadas |
| `VmHWM` | 39,6 MiB (40.580 kB) | 139,0 MiB (142.340 kB) | 3,51× | Pico de memoria residente (high-water mark) |
| `VmRSS` | 39,6 MiB (40.580 kB) | 139,0 MiB (142.340 kB) | 3,51× | Memoria residente actual |
| `RssAnon` | 10,4 MiB (10.660 kB) | 29,3 MiB (30.040 kB) | 2,82× | Páginas anónimas residentes (heap/stack) |
| `RssFile` | 28,0 MiB (28.660 kB) | 106,9 MiB (109.500 kB) | 3,82× | Páginas de archivos mapeados (código, libs, datos) |
| `RssShmem` | 1,2 MiB (1.260 kB) | 2,7 MiB (2.800 kB) | 2,22× | Páginas de memoria compartida (shmem) |
| `VmData` | 90,7 MiB (92.924 kB) | 77,3 MiB (79.184 kB) | 0,85× | Segmento de datos + heap + stack virtual |
| `VmStk` | 0,1 MiB (132 kB) | 0,1 MiB (136 kB) | 1,03× | Stack mapeado |
| `VmExe` | 12 kB | 12.076 kB | ≈1.006× | Segmento de texto ejecutable del binario |
| `VmLib` | 42,0 MiB (42.980 kB) | 266,0 MiB (272.336 kB) | 6,34× | Código de librerías compartidas mapeadas |
| `VmPTE` | 0,3 MiB (316 kB) | 0,9 MiB (916 kB) | 2,90× | Page table entries |
| `VmSwap` | 0 kB | 0 kB | — | Memoria en swap |
| `HugetlbPages` | 0 kB | 0 kB | — | Páginas huge de hugetlbfs |

### `/proc/<pid>/smaps_rollup`

| Métrica | BamboUI | egui | Relación | Qué mide |
| --- | ---: | ---: | ---: | --- |
| `Rss` | 39,6 MiB (40.580 kB) | 139,0 MiB (142.340 kB) | 3,51× | Residente total |
| `Pss` | 26,9 MiB (27.506 kB) | 80,2 MiB (82.076 kB) | 2,98× | Residente proporcional (RAM real compartida) |
| `Pss_Dirty` | 10,6 MiB (10.848 kB) | 29,6 MiB (30.267 kB) | 2,79× | PSS de páginas sucias |
| `Pss_Anon` | 10,4 MiB (10.660 kB) | 29,3 MiB (30.040 kB) | 2,82× | PSS de memoria anónima |
| `Pss_File` | 15,4 MiB (15.798 kB) | 49,0 MiB (50.218 kB) | 3,18× | PSS de páginas de archivo |
| `Pss_Shmem` | 1,0 MiB (1.047 kB) | 1,8 MiB (1.817 kB) | 1,74× | PSS de memoria compartida |
| `Shared_Clean` | 15.688 kB | 95.132 kB | 6,06× | Páginas compartidas limpias |
| `Shared_Dirty` | 108 kB | 180 kB | 1,67× | Páginas compartidas sucias |
| `Private_Clean` | 13.980 kB | 16.816 kB | 1,20× | Páginas privadas limpias |
| `Private_Dirty` | 10.804 kB | 30.212 kB | 2,80× | Páginas privadas sucias |
| `Referenced` | 39,6 MiB (40.580 kB) | 139,0 MiB (142.340 kB) | 3,51× | Páginas referenciadas por la MMU |
| `Anonymous` | 10,4 MiB (10.660 kB) | 29,3 MiB (30.040 kB) | 2,82× | Memoria anónima residente |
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
| `size` | 723,2 MiB (740.524 kB) | 1.330,1 MiB (1.362.020 kB) | 1,84× | Tamaño virtual total |
| `resident` | 39,6 MiB (40.584 kB) | 139,0 MiB (142.340 kB) | 3,51× | Residente |
| `shared` | 29,2 MiB (29.920 kB) | 109,7 MiB (112.300 kB) | 3,75× | Compartido |
| `text` | 0,0 MiB (12 kB) | 11,8 MiB (12.076 kB) | ≈1.006× | Texto ejecutable |
| `lib` | 0 kB | 0 kB | — | Librerías |
| `data` | 90,9 MiB (93.056 kB) | 77,5 MiB (79.320 kB) | 0,85× | Datos + stack |
| `dt` | 0 kB | 0 kB | — | Páginas sucias |

**Variación entre las dos corridas animadas:** en la corrida 2, BamboUI movió `VmRSS` -28 kB, `Pss` -24 kB, `RssAnon` -24 kB y `Private_Dirty` -24 kB respecto a la corrida 1; egui movió `VmRSS` +8 kB, `Pss` -8 kB, `RssAnon` +4 kB y `Private_Dirty` +4 kB. La memoria es estable entre corridas.

### Memoria en reposo

Medición con `BENCH_ANIM=0` tras 3 s de asentamiento:

| Métrica | BamboUI | egui |
| --- | ---: | ---: |
| `VmRSS` (corrida 1) | 36,2 MiB (37.064 kB) | 136,7 MiB (140.028 kB) |
| `Pss` (corrida 1) | 23,4 MiB (23.994 kB) | 78,4 MiB (80.283 kB) |
| `RssAnon` (corrida 1) | 7,0 MiB (7.144 kB) | 27,9 MiB (28.552 kB) |
| `Private_Dirty` (corrida 1) | 7,1 MiB (7.292 kB) | 28,0 MiB (28.676 kB) |
| Repetición `VmRSS` (corrida 2) | 36,1 MiB (37.008 kB) | 138,2 MiB (141.548 kB) |
| Repetición `Pss` (corrida 2) | 23,4 MiB (24.004 kB) | 79,4 MiB (81.335 kB) |
| Repetición `RssAnon` (corrida 2) | 7,0 MiB (7.160 kB) | 28,5 MiB (29.140 kB) |
| Repetición `Private_Dirty` (corrida 2) | 7,1 MiB (7.308 kB) | 28,6 MiB (29.264 kB) |
| Hilos (reposo) | 8 | 9 |

En reposo egui usa 3,78× el `VmRSS` de BamboUI (136,7 vs 36,2 MiB), 3,35× el `Pss` (78,4 vs 23,4 MiB) y 4,00× la memoria anónima (27,9 vs 7,0 MiB).

### Tamaño en disco y otros datos

| Dato | BamboUI | egui |
| --- | ---: | ---: |
| Ejecutable de la app | 27,4 KB (0,0 MiB) | 21.286 KB (20,8 MiB) |
| Librería principal | `libbamboo.so` 28.278 KB (27,6 MiB) | Enlazada estáticamente en el binario |
| App + librería principal | ~28.306 KB (27,6 MiB) | 21.286 KB (20,8 MiB) |
| Dependencias dinámicas (`ldd`) | `libbamboo.so`, `libstdc++`, `libssl`, `libcrypto`, `libicuuc`, `libicudata`, `libc` | `libgcc_s`, `libm`, `libc` (Vulkan se carga desde `wgpu`) |
| ICD Vulkan mapeados en ejecución | `libvulkan_intel.so`, `libvulkan_intel_hasvk.so` (~6 MiB RSS) | Loader Vulkan completo vía `wgpu` (todos los ICD, incluidos libLLVM/lavapipe y NVIDIA: ~90 MiB RSS) |
| Hilos (`Threads`) | 8 en reposo, 8 animando | 9 en reposo / 10 animando (incluye el hilo del temporizador de la app) |

El binario de egui es estático y no arrastra `libicu`/`libssl`; aun así
BamboUI tiene menos RSS tras limitar el loader Vulkan a la GPU del compositor.

## Lectura de los resultados

- **Inicialización:** BamboUI abrió la ventana ~1,62× antes y alcanzó el primer
  render ~4,19× antes, con ~2,58× menos CPU de arranque (0,12 s vs 0,31 s).
  En egui el coste extra está repartido entre el binario estático de 20,8 MiB,
  el runtime de Rust/eframe y la inicialización de `winit` + `wgpu` (adaptador,
  dispositivo y superficie Vulkan).
- **Reposo:** las dos apps son event-driven cuando la animación está apagada;
  ambas quedaron en ~0 % de CPU. BamboUI mostró algún tick aislado de 10 ms
  (0,2 % en las muestras de 5 s y un 1 % en dos muestras de la traza de
  verificación de 12 s), sin cambio de frame ni de píxeles; egui quedó en
  0,0 % durante toda la traza. Las capturas a 12 s fueron idénticas byte a
  byte en ambos casos.
- **Animación 60 Hz:** egui consumió ~2× menos CPU que BamboUI durante la animación
  (mediana de traza 13,5 % vs 26,0 %), de forma estable en las dos corridas
  (14,0–14,2 % vs 26,0–26,4 %). BamboUI reconstruye su árbol de vista en cada
  tick y lo pinta con Dawn/WebGPU; egui registra sus comandos de pintura
  inmediata y los envía con `wgpu`. La medición mide el coste real de cada app
  en esta escena, no solo el renderer aislado.
- **RAM:** BamboUI usa **~3,5× menos RSS** (39,6 vs 139,0 MiB),
  **~3,0× menos PSS** (26,9 vs 80,2 MiB), **~2,8× menos memoria anónima**
  (10,4 vs 29,3 MiB) y **~2,8× menos `Private_Dirty`** (10,6 vs 29,5 MiB).
  El exceso de egui está repartido entre páginas de archivo (106,9 vs
  28,0 MiB), memoria anónima y shmem (2,7 vs 1,2 MiB RSS shmem). La memoria
  privada de BamboUI queda muy por debajo tras dejar de precargar los ICD
  ajenos; egui mantiene un heap y un binario estático más pesados.
- **Memoria virtual:** BamboUI tiene bastante menos `VmSize` (723,2 vs
  1.330,1 MiB, 0,54×) y `VmPeak` (735,8 vs 1.330,1 MiB, 0,55×) al no mapear
  todos los ICD y sus dependencias. BamboUI tiene más `VmData` virtual
  (90,7 vs 77,3 MiB) y mucho menos `VmLib` (42,0 vs 266,0 MiB); egui tiene
  mucho más `VmExe` (11,8 MiB de texto ejecutable frente a 12 kB) por su
  binario estático grande.
- **Puntos en común:** ambas terminaron sin swap, sin hugepages, sin páginas
  bloqueadas/pinneadas y con 0 kB en KSM/LazyFree. La memoria compartida
  (`RssShmem`/`Pss_Shmem`) es mayor en egui (2,7 vs 1,2 MiB RSS shmem;
  1,8 vs 1,0 MiB PSS shmem), pero sigue siendo una fracción pequeña del total.
- **Tamaño en disco:** el binario de egui (20,8 MiB) pesa ~25 % menos que el
  conjunto de BamboUI (27,4 KB + `libbamboo.so` de 27,6 MiB), aunque en
  memoria residente BamboUI es ahora mucho más ligero (~3,5× menos RSS). El
  mayor tamaño del ejecutable de egui explica su `VmExe` y parte de sus
  páginas de archivo privadas.
- **Hilos:** BamboUI usa 8 hilos; egui usa 9 en reposo y 10 animando
  (incluye el hilo del temporizador de la app). El porcentaje de CPU incluye
  todos ellos.

## Limitaciones y honestidad sobre la medición

- **Caché caliente:** los datos son warm start; la primera apertura en frío de cada binario puede ser más lenta
  (compilación inicial de shaders, carga de librerías desde disco, cachés de
  `fontconfig`/Mesa). Las tablas usan las
  5 corridas de arranque y las muestras posteriores con caché caliente.
- **Carga de fondo y PSS compartido:** el escritorio tenía Xorg, Mutter y
  apps de fondo; el `loadavg` fue 1,24/1,28/1,11 → 2,29/1,64/1,25. No se usó entorno aislado ni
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
- **Backend Vulkan no conforme:** la GPU Ivy Bridge declara `conformanceVersion
  0.0.0.0` en Mesa `hasvk`; `wgpu` la oculta por defecto. Se forzó
  explícitamente Vulkan + `ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER` para que
  egui use la misma GPU hardware que BamboUI, en vez de caer a OpenGL o a
  llvmpipe. Aun así, BamboUI usa Dawn/WebGPU y egui usa `wgpu`, dos
  implementaciones Vulkan distintas con costes de inicialización y envío
  diferentes; el aviso de soporte incompleto de Ivy Bridge aplica a ambos.
- **Tipografía:** BamboUI renderiza con Inter embebida y pesos reales; egui
  usa Ubuntu-Light embebida (más fallback del sistema) y aproxima los pesos
  con doble pasada, porque su `FontId` no tiene eje de peso. La escena es
  idéntica en contenido, datos, colores, layout y fórmulas, pero el ancho de
  los textos y el rasterizado de glifos difieren ligeramente (por ejemplo, el
  ancho de la barra de progreso depende del texto `%`).
- **Verificación de animación:** se repitieron las capturas de la ventana
  animada (tres por app, separadas ~1,05–1,06 s) y se comprobó que ambas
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
- **Renders distintos:** BamboUI y egui tienen modelos de pintado,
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

# egui (repo oficial; commit medido 74e4dac, egui 0.38.1)
cd /home/julian/Documentos/Proyectos/egui
cargo build --release -p egui_random_bench
BENCH_ANIM=1 ./target/release/egui_random_bench
BENCH_ANIM=0 ./target/release/egui_random_bench
```

El crate de egui vive en `examples/random_bench/` dentro del repo
`https://github.com/emilk/egui.git` (no toca el core). Usa el `rust-toolchain`
del repo (1.95.0) y `eframe` con features por defecto; la app configura
`wgpu` con backend Vulkan y `ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER` en
`examples/random_bench/src/main.rs` para esta GPU. Todas las cifras (esta corrida y la
anterior con el loader completo) se midieron localmente con un harness de
benchmark no incluido en este repositorio.

## Ver también

- [Guía de benchmarks de BamboUI](../../../guides/benchmarks.md) — fases de
  arranque, `BAMBOO_BENCH` y cómo interpretar el warm start.
- [BamboUI vs GPUI](../gpui/gpui.md) — comparativa medida con apps idénticas:
  arranque, CPU y RAM completa.
- [BamboUI vs egui](egui.md) — comparativa medida con apps idénticas:
  arranque, CPU y RAM completa (wgpu/Vulkan hardware).
- [BamboUI vs iced](../iced/iced.md) — comparativa medida con apps idénticas:
  arranque, CPU y RAM completa (backend OpenGL documentado).
- [BamboUI vs Rune](../rune/rune.md) — comparativa medida con apps idénticas:
  arranque, CPU y RAM completa (Vulkan hardware, selección de ICD documentada).
- [Arquitectura: Renderer](../../../architecture/renderer.md) — pipeline GPU de
  BamboUI.
- Repositorio de egui: <https://github.com/emilk/egui>.
- Ejemplos usados: `examples/random_bench/` (BamboUI) y `examples/random_bench/` (repo egui).
