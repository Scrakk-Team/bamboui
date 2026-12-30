---
title: "BamboUI vs iced"
group: benchmarks
order: 30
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

> 🌐 [Read in English](../../../../en/benchmarks/vs/iced/iced.md)

# BamboUI vs iced

Comparación real entre **BamboUI** (C++20, Dawn/WebGPU sobre Vulkan) y
**iced** (Rust, runtime Elm con `iced_wgpu`; repo oficial `iced-rs/iced`)
corriendo **la misma app de escritorio** en la misma máquina y sesión X11.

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
| Tiempo hasta ventana visible | **BamboUI** | 196,4 ms vs 243,7 ms (~1,24× más rápido) |
| Tiempo hasta primer render | **BamboUI** | 31,0 ms vs 159,5 ms (~5,15× más rápido) |
| CPU de inicialización hasta visible | **BamboUI** | 0,12 s vs 0,18 s (~1,50× menos) |
| CPU en reposo | **Empate** | 0,2–0,4 % vs 0,0 % (ambos casi nulos) |
| CPU animando a 60 Hz | **iced** | 19,2–22,2 % vs 22,2–24,0 % (traza 18,0 vs 24,0 %, ~1,33× menos en iced) |
| RAM residente (RSS, animada) | **BamboUI** | 39,6 MiB vs 127,8 MiB (iced usa 3,23× el de BamboUI) |
| RAM real compartida (PSS, animada) | **BamboUI** | 26,8 MiB vs 73,3 MiB (iced usa 2,73× el de BamboUI) |
| RAM anónima / privada sucia | **BamboUI** | 10,4 vs 33,1 MiB anónima (3,18×); 10,5 vs 33,1 MiB sucia privada (3,14×) |
| Memoria virtual total (`VmSize`) | **BamboUI** | 723,1 vs 1.154,6 MiB (iced 1,60×) |
| Tamaño en disco (app + librería) | **iced** | ~23,4 MiB vs ~27,6 MiB en BamboUI (~15 % menos en iced) |
| Hilos del proceso | **BamboUI** | 8 vs 12 en iced |

BamboUI abre antes la ventana, llega mucho antes al primer render, gasta
menos CPU de arranque y ahora usa bastante menos RAM (RSS ~3,2× menor, PSS
~2,7× menor, anónima ~3,2× menor). En animación sostenida iced consume menos
CPU que BamboUI en esta corrida (traza 18,0 % vs 24,0 %), aunque BamboUI
tiene algo menos de variación en las muestras de 5 s; el binario de iced
(23,4 MiB) pesa algo menos que
`libbamboo.so` + app (27,6 MiB).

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
| RSS (`VmRSS`) | 132,7 MiB | **39,6 MiB** |
| PSS | 68,8 MiB | **26,8 MiB** |
| RssAnon / anónima | 28,5 MiB | **10,4 MiB** |
| Dirty privada | 29,1 MiB | **10,5 MiB** |
| `VmSize` | 1.034,9 MiB | **723,1 MiB** |
| Primer render (mediana) | 91,7 ms | **31,0 ms** |
| Ventana visible (mediana) | 301,4 ms | **196,4 ms** |

En esta GPU solo se mapean ya `libvulkan_intel_hasvk.so` (~3,5 MiB RSS) y
`libvulkan_intel.so` (~2,5 MiB), en vez de los 9 ICD instalados. El gran
ahorro es no cargar drivers ajenos; el detalle completo de la causa y del
mecanismo está en [BamboUI vs Rune](../rune/rune.md#selección-de-icd-vulkan-en-bamboui).

iced usa el backend OpenGL, así que no compite por ICD Vulkan; la pila GL/EGL/Mesa del sistema es la que queda mapeada en su `RssFile`.

## Entorno de pruebas

| Componente | Detalle |
| --- | --- |
| CPU | Intel Core i3-3240 @ 3.40 GHz (4 hilos) |
| GPU | Intel HD Graphics 2500 (IVB GT1, Ivy Bridge, integrada) |
| Driver gráfico | Mesa 25.2.8-0ubuntu0.24.04.4; Vulkan `hasvk` (no conforme) en BamboUI; OpenGL 4.2 Core Profile en iced |
| RAM del sistema | 15 GiB |
| Kernel | Linux 6.8.0-134-generic x86_64 |
| Sesión | X11 (`DISPLAY=:1`), escritorio con Mutter, 1920×1080, 96 DPI |
| Compilador C++ | GCC 13.3.0 (`-O3`, CMake `Release`) |
| Compilador Rust | rustc 1.97.0 (2d8144b78 2026-07-07) / cargo 1.97.0 (c980f4866 2026-06-30) |
| Build BamboUI | CMake `Release`, target `bamboo_random_bench_example` (commit `404f626` + cambio local de selección de ICD Vulkan) |
| Build iced | `cargo build --release -p iced_random_bench` (perfil release por defecto, `opt-level = 3`, sin LTO) (commit `1778a67`) |
| Backend gráfico | Vulkan vía Dawn/WebGPU en BamboUI (loader restringido al ICD de Intel); `iced_wgpu` 0.15.0-dev (wgpu 30.0.1) con `Backend::Hardware(Api::OpenGL)` en iced |
| Afinidad de CPU | Sin `taskset` en la corrida reportada |
| Carga de fondo | `loadavg` 1,70/1,56/1,25 → 1,65/1,58/1,28 (1/5/15 min) |

La máquina es un escritorio activo (Xorg, Mutter y aplicaciones de fondo).
Las dos apps se midieron de forma secuencial en la misma sesión; los datos
sirven para comparar **BamboUI contra iced** en estas condiciones,
no como valores absolutos de una máquina aislada.

> **Aviso sobre PSS:** en esta sesión PSS reparte las páginas de archivo entre
> todos los procesos que las mapean; la comparación válida es la de BamboUI
> frente a iced medidas seguidas en esta misma sesión. No mezcles PSS absolutos
> con los de las páginas de egui/GPUI/Rune medidas en otras sesiones.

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
| iced | `iced/examples/random_bench/{Cargo.toml,src/main.rs,README.md}` (crate nuevo, sin tocar el core) | Rust release, `cargo build --release -p iced_random_bench` | 23.916 KB (23,4 MiB), enlazado estáticamente (salvo `libgcc_s`, `libm`, `libc`) |

- **BamboUI** se midió sobre el commit `404f626` con el ejemplo local
  `examples/random_bench` añadido y el cambio local de selección de ICD
  Vulkan. **iced** se midió sobre el commit `1778a675` (11 de diciembre de
  2026) de la rama `main`, versión **0.15.0-dev** (el último tag publicado es
  0.14.0); el crate de benchmark vive en
  `/home/julian/Documentos/Proyectos/iced/examples/random_bench`.
- **Backend elegido en iced:** `iced_wgpu` construye la instancia de `wgpu`
  30 con `InstanceFlags::empty()` en `wgpu/src/window/compositor.rs` y no
  expone un ajuste público para `ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER`. En
  esta GPU, Mesa `hasvk` declara `conformanceVersion 0.0.0.0` y `wgpu` oculta
  el adaptador Vulkan hardware; forzar Vulkan solo dejaría `llvmpipe`
  (rasterizador software en CPU), lo que no sería comparable. Para no
  comparar hardware Vulkan contra software, la app selecciona
  `Backend::Hardware(Api::OpenGL)`, que usa el **hardware Intel HD Graphics
  2500 por OpenGL 4.2** (log de iced_wgpu: `Selected: AdapterInfo { name:
  "Mesa Intel(R) HD Graphics 2500 (IVB GT1)", driver_info: "4.2 (Core
  Profile) Mesa 25.2.8", backend: Gl }`). **Limitación importante:** BamboUI
  usa Dawn/WebGPU sobre Vulkan e iced usa `wgpu` sobre OpenGL; no es el mismo
  API ni el mismo driver, y iced mantiene MSAAx4 activo por defecto mientras
  BamboUI usa antialiasing analítico SDF. No se modificó el core de iced.
- **Fuentes por defecto:** BamboUI usa **Inter embebida** con pesos reales.
  iced usa la fuente **sans-serif del sistema** vía cosmic-text/fontconfig
  (`Font::DEFAULT`, sin Inter embebida), con pesos reales
  `Medium`/`Semibold`/`Bold` (la app pide esos pesos; la fuente concreta
  resuelta depende de las fuentes instaladas en el sistema). La escena
  coincide en contenido, datos, colores y geometría, pero no es una
  comparación píxel a píxel del rasterizador de texto.
- **Implementación iced:** la escena se dibuja con `canvas::Program` y
  primitivas `canvas::Path`/`canvas::Frame`/`canvas::Text` (medidas de texto
  precalculadas una vez con `graphics::text::Paragraph`). Cada `draw` vuelve a
  emitir toda la escena (no se cachean las tarjetas estáticas con
  `canvas::Cache`), manteniendo la misma semántica de render completo por
  tick que las otras apps. Usa las features de iced `advanced`, `canvas` y
  `tokio` (para `time::every(16,667 ms)`), además de las default
  (`wgpu`, `vello-cpu`, `crisp`, `thread-pool`, `x11`, `wayland`, etc.).

## Metodología

1. **Arranque (`BENCH_ANIM=0`):** 5 lanzamientos por app con caché de
   shaders/discos caliente. Se mide:
   - **Spawn → ventana visible:** tiempo de reloj desde antes de `exec` hasta
     que aparece por X11 una ventana `IsViewable` con el título esperado.
     Incluye loader dinámico, creación de ventana, X11/WM y primer frame.
   - **Primer render (`FIRST_RENDER_US`):** marca que imprime cada app al
     entrar por primera vez en su función de render/construcción de vista
     En BamboUI se imprime en la construcción de la vista (`build`); en iced, al entrar
     por primera vez en el `draw` del `canvas::Program`. No equivale al `present` de GPU, pero es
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
   app, separadas ~1,05–1,05 s) para confirmar que ambas apps siguen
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

| Métrica | BamboUI | iced | Relación |
| --- | ---: | ---: | ---: |
| Spawn → ventana X visible (mediana) | 196,4 ms | 243,7 ms | iced 1,24× |
| Rango de 5 arranques | 184,9–207,7 ms | 231,7–265,6 ms | — |
| Primer render reportado (mediana) | 31,0 ms | 159,5 ms | iced 5,15× |
| Rango de primer render | 25,5–36,4 ms | 141,0–169,8 ms | — |
| CPU hasta ventana visible (mediana) | 0,12 s | 0,18 s | 1,50× |
| Rango CPU hasta visible | 0,11–0,12 s | 0,15–0,20 s | — |

### Muestras individuales

| Run | BamboUI visible | BamboUI primer render | BamboUI CPU | iced visible | iced primer render | iced CPU |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 187,1 ms | 25,5 ms | 0,12 s | 232,6 ms | 169,8 ms | 0,15 s |
| 2 | 196,4 ms | 31,1 ms | 0,12 s | 265,6 ms | 159,5 ms | 0,20 s |
| 3 | 199,0 ms | 36,4 ms | 0,12 s | 243,7 ms | 163,2 ms | 0,18 s |
| 4 | 184,9 ms | 31,0 ms | 0,11 s | 259,7 ms | 141,0 ms | 0,19 s |
| 5 | 207,7 ms | 29,7 ms | 0,12 s | 231,7 ms | 144,9 ms | 0,18 s |

En esta escena y máquina, BamboUI mostró la ventana visible ~47 ms antes
(~1,24×) y entró al primer render ~128 ms antes (~5,15×), consumiendo además
menos CPU hasta visible (0,12 s frente a 0,18 s, ~1,50× menos; iced 0,15–0,20 s
frente a 0,11–0,12 s de BamboUI). BamboUI también tiene menos dispersión
(primer render 25,5–36,4 ms frente a 141,0–169,8 ms de iced). BamboUI imprime
`FIRST_RENDER_US` al construir la vista e iced al entrar en el primer `draw`
del canvas; además iced inicializa cosmic-text/fuentes del sistema y el
pipeline GL en esa ruta. La CPU total desde el lanzamiento medida después en
reposo también es mayor en iced (0,49 s frente a 0,14 s en BamboUI), señal de
que su inicialización reparte más trabajo de CPU fuera de la ventana visible.

## CPU

| Modo | BamboUI | iced |
| --- | ---: | ---: |
| Reposo, muestra de 5 s (corrida 1) | **0,4 %** (0,02 s CPU) | **0,0 %** (0,00 s CPU) |
| Reposo, muestra de 5 s (corrida 2) | **0,2 %** (0,01 s CPU) | **0,0 %** (0,00 s CPU) |
| CPU total desde el lanzamiento en reposo (corrida 1 / 2) | 0,14 / 0,14 s | 0,49 / 0,49 s |
| Animación 60 Hz, muestra de 5 s (corrida 1) | 22,2 % (1,11 s CPU) | **22,2 %** (1,11 s CPU) |
| Animación 60 Hz, muestra de 5 s (corrida 2) | 24,0 % (1,20 s CPU) | **19,2 %** (0,96 s CPU) |
| CPU total desde el lanzamiento en animación (corrida 1 / 2) | 1,97 / 2,07 s | 2,20 / 1,98 s |
| Hilos del proceso (reposo / animación) | **8 / 8** | 12 / 12 |

### Traza continua de 12 s a 60 Hz

Valores en % de un núcleo, una muestra por segundo:

- **BamboUI:** `26,00, 22,99, 24,99, 23,99, 23,99, 22,99, 23,99, 22,99, 24,99, 25,99, 22,99, 23,99`
  → rango 23,0–26,0 %, mediana 24,0 %.
- **iced:** `17,00, 16,00, 16,99, 17,99, 17,99, 18,99, 17,99, 18,99, 17,99, 16,99, 17,99, 17,99`
  → rango 16,0–19,0 %, mediana 18,0 %.

En esta corrida iced consumió menos CPU sostenida que BamboUI: mediana de
traza 18,0 % vs 24,0 % (~1,33× menos) y muestras de 5 s 19,2–22,2 % frente a
22,2–24,0 %. En la traza de 12 s BamboUI varió 23,0–26,0 % e iced 16,0–19,0 %,
así que ambos son razonablemente estables, con iced algo por debajo en todas
las muestras. iced usa 12 hilos (incluye runtime async/tokio y workers de
`iced_wgpu`/GL) frente a 8 de BamboUI. Es coherente con que iced use OpenGL +
MSAAx4 y vuelva a teselar la escena completa en cada `draw` (sin cachear las
tarjetas), mientras BamboUI reconstruye su vista y pinta con Dawn/WebGPU y
antialiasing analítico.

En reposo ambas quedan en ~0 %: en la verificación de 12 muestras de 1 s la mediana fue 0,0 % en ambas; iced tuvo 0 muestras positivas de 12 (máximo 0,0 %) y BamboUI 2 (máximo 1,0 %). Las capturas al inicio y al final de esos 12 s fueron **idénticas byte a byte** en ambas apps (sí), confirmando que no hay repintados periódicos en modo 0.

## Memoria RAM completa

Todos los valores están en **kB** y en **MiB** (`kB / 1024`) para la app
animada en régimen estable (corrida 1). La columna de relación es
`iced / BamboUI`.

### `/proc/<pid>/status`

| Métrica | BamboUI | iced | Relación | Qué mide |
| --- | ---: | ---: | ---: | --- |
| `VmPeak` | 761,5 MiB (779.732 kB) | 1.164,7 MiB (1.192.676 kB) | 1,53× | Pico de memoria virtual del proceso |
| `VmSize` | 723,1 MiB (740.488 kB) | 1.154,6 MiB (1.182.284 kB) | 1,60× | Tamaño actual de memoria virtual |
| `VmLck` | 0 kB | 0 kB | — | Páginas bloqueadas en RAM |
| `VmPin` | 0 kB | 0 kB | — | Páginas pinneadas |
| `VmHWM` | 39,6 MiB (40.556 kB) | 127,8 MiB (130.896 kB) | 3,23× | Pico de memoria residente (high-water mark) |
| `VmRSS` | 39,6 MiB (40.556 kB) | 127,8 MiB (130.896 kB) | 3,23× | Memoria residente actual |
| `RssAnon` | 10,4 MiB (10.636 kB) | 33,1 MiB (33.864 kB) | 3,18× | Páginas anónimas residentes (heap/stack) |
| `RssFile` | 28,0 MiB (28.660 kB) | 94,8 MiB (97.024 kB) | 3,39× | Páginas de archivos mapeados (código, libs, datos) |
| `RssShmem` | 1,2 MiB (1.260 kB) | 0,0 MiB (8 kB) | 0,01× | Páginas de memoria compartida (shmem) |
| `VmData` | 90,7 MiB (92.860 kB) | 62,9 MiB (64.416 kB) | 0,69× | Segmento de datos + heap + stack virtual |
| `VmStk` | 0,1 MiB (132 kB) | 0,1 MiB (132 kB) | 1,00× | Stack mapeado |
| `VmExe` | 12 kB | 12.112 kB | ≈1.009× | Segmento de texto ejecutable del binario |
| `VmLib` | 42,0 MiB (42.980 kB) | 226,1 MiB (231.568 kB) | 5,39× | Código de librerías compartidas mapeadas |
| `VmPTE` | 0,3 MiB (316 kB) | 0,8 MiB (772 kB) | 2,44× | Page table entries |
| `VmSwap` | 0 kB | 0 kB | — | Memoria en swap |
| `HugetlbPages` | 0 kB | 0 kB | — | Páginas huge de hugetlbfs |

### `/proc/<pid>/smaps_rollup`

| Métrica | BamboUI | iced | Relación | Qué mide |
| --- | ---: | ---: | ---: | --- |
| `Rss` | 39,6 MiB (40.556 kB) | 127,8 MiB (130.896 kB) | 3,23× | Residente total |
| `Pss` | 26,8 MiB (27.484 kB) | 73,3 MiB (75.105 kB) | 2,73× | Residente proporcional (RAM real compartida) |
| `Pss_Dirty` | 10,6 MiB (10.824 kB) | 33,1 MiB (33.868 kB) | 3,13× | PSS de páginas sucias |
| `Pss_Anon` | 10,4 MiB (10.636 kB) | 33,1 MiB (33.864 kB) | 3,18× | PSS de memoria anónima |
| `Pss_File` | 15,4 MiB (15.800 kB) | 40,3 MiB (41.237 kB) | 2,61× | PSS de páginas de archivo |
| `Pss_Shmem` | 1,0 MiB (1.047 kB) | 0,0 MiB (4 kB) | 0,00× | PSS de memoria compartida |
| `Shared_Clean` | 15.688 kB | 84.252 kB | 5,37× | Páginas compartidas limpias |
| `Shared_Dirty` | 108 kB | 8 kB | 0,07× | Páginas compartidas sucias |
| `Private_Clean` | 13.980 kB | 12.772 kB | 0,91× | Páginas privadas limpias |
| `Private_Dirty` | 10.780 kB | 33.864 kB | 3,14× | Páginas privadas sucias |
| `Referenced` | 39,6 MiB (40.556 kB) | 127,8 MiB (130.896 kB) | 3,23× | Páginas referenciadas por la MMU |
| `Anonymous` | 10,4 MiB (10.636 kB) | 33,1 MiB (33.864 kB) | 3,18× | Memoria anónima residente |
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
| `size` | 723,1 MiB (740.488 kB) | 1.154,6 MiB (1.182.284 kB) | 1,60× | Tamaño virtual total |
| `resident` | 39,6 MiB (40.560 kB) | 127,8 MiB (130.896 kB) | 3,23× | Residente |
| `shared` | 29,2 MiB (29.920 kB) | 94,8 MiB (97.032 kB) | 3,24× | Compartido |
| `text` | 0,0 MiB (12 kB) | 11,8 MiB (12.112 kB) | ≈1.009× | Texto ejecutable |
| `lib` | 0 kB | 0 kB | — | Librerías |
| `data` | 90,8 MiB (92.992 kB) | 63,0 MiB (64.548 kB) | 0,69× | Datos + stack |
| `dt` | 0 kB | 0 kB | — | Páginas sucias |

**Variación entre las dos corridas animadas:** en la corrida 2, BamboUI movió `VmRSS` +24 kB, `Pss` +24 kB, `RssAnon` +24 kB y `Private_Dirty` +24 kB respecto a la corrida 1; iced movió `VmRSS` -164 kB, `Pss` -210 kB, `RssAnon` +36 kB y `Private_Dirty` +36 kB. La memoria es estable entre corridas.

### Memoria en reposo

Medición con `BENCH_ANIM=0` tras 3 s de asentamiento:

| Métrica | BamboUI | iced |
| --- | ---: | ---: |
| `VmRSS` (corrida 1) | 36,2 MiB (37.092 kB) | 127,8 MiB (130.888 kB) |
| `Pss` (corrida 1) | 23,4 MiB (24.003 kB) | 73,3 MiB (75.011 kB) |
| `RssAnon` (corrida 1) | 7,0 MiB (7.156 kB) | 33,1 MiB (33.908 kB) |
| `Private_Dirty` (corrida 1) | 7,1 MiB (7.304 kB) | 33,1 MiB (33.908 kB) |
| Repetición `VmRSS` (corrida 2) | 36,2 MiB (37.076 kB) | 127,9 MiB (130.956 kB) |
| Repetición `Pss` (corrida 2) | 23,4 MiB (24.008 kB) | 73,3 MiB (75.009 kB) |
| Repetición `RssAnon` (corrida 2) | 7,0 MiB (7.156 kB) | 33,0 MiB (33.828 kB) |
| Repetición `Private_Dirty` (corrida 2) | 7,1 MiB (7.304 kB) | 33,0 MiB (33.828 kB) |
| Hilos (reposo) | 8 | 12 |

En reposo iced usa 3,53× el `VmRSS` de BamboUI (127,8 vs 36,2 MiB), 3,13× el `Pss` (73,3 vs 23,4 MiB) y 4,74× la memoria anónima (33,1 vs 7,0 MiB).

### Tamaño en disco y otros datos

| Dato | BamboUI | iced |
| --- | ---: | ---: |
| Ejecutable de la app | 27,4 KB (0,0 MiB) | 23.916 KB (23,4 MiB) |
| Librería principal | `libbamboo.so` 28.278 KB (27,6 MiB) | Enlazada estáticamente en el binario |
| App + librería principal | ~28.306 KB (27,6 MiB) | 23.916 KB (23,4 MiB) |
| Dependencias dinámicas (`ldd`) | `libbamboo.so`, `libstdc++`, `libssl`, `libcrypto`, `libicuuc`, `libicudata`, `libc` | `libgcc_s`, `libm`, `libc` (GL/Vulkan se cargan desde `wgpu`) |
| ICD Vulkan mapeados en ejecución | `libvulkan_intel.so`, `libvulkan_intel_hasvk.so` (~6 MiB RSS) | No usa Vulkan (backend OpenGL); pila GL/EGL/Mesa del sistema (incluye libLLVM y librerías NVIDIA; ~75 MiB RSS) |
| Hilos (`Threads`) | 8 en reposo, 8 animando | 12 (incluye runtime async/tokio y workers de `iced_wgpu`/GL) |

El binario estándar de iced en `target/release` no está stripped (conserva
símbolos) e incluye el renderer `wgpu` y el fallback `vello-cpu` compilado por
las features por defecto. Compilado con el perfil `release-opt` del repo
(LTO + strip) sería más pequeño; la medición usa `cargo build --release`.

## Lectura de los resultados

- **Inicialización:** BamboUI abrió la ventana ~1,24× antes (196,4 vs 243,7 ms),
  entró al primer render ~5,15× antes (31,0 vs 159,5 ms) y consumió ~1,50×
  menos CPU hasta visible (0,12 vs 0,18 s), con rangos más estrechos. La CPU
  total desde el lanzamiento en reposo es mayor en iced (0,49 vs 0,14 s),
  porque inicializa font system, pipeline GL y el runtime en ese tramo. Las
  marcas de primer render son de entrada a la función de render, no de
  `present` GPU.
- **Reposo:** las dos apps son event-driven cuando la animación está apagada;
  ambas quedaron en ~0 % de CPU en las muestras de 5 s y en la traza de 12 s
  (BamboUI tuvo dos ticks aislados de 1 % en la traza de verificación; iced
  0,0 % en las 12 muestras). Las capturas a 12 s fueron idénticas byte a byte
  en ambos casos: no hay repintados periódicos.
- **Animación 60 Hz:** en esta corrida iced consumió ~1,33× menos CPU en la
  traza (18,0 % vs 24,0 %) y en las muestras de 5 s quedó 19,2–22,2 % frente
  a 22,2–24,0 % (empate en la corrida 1, ventaja de 1,25× en la 2). Es coherente con que iced use OpenGL + MSAAx4
  y vuelva a teselar la escena completa en cada `draw` (sin cachear las
  tarjetas), mientras BamboUI reconstruye su vista y pinta con Dawn/WebGPU y
  antialiasing analítico. iced usa 12 hilos frente a 8 de BamboUI.
- **RAM:** BamboUI usa **~3,2× menos RSS** (39,6 vs 127,8 MiB),
  **~2,7× menos PSS** (26,8 vs 73,3 MiB), **~3,2× menos memoria anónima**
  (10,4 vs 33,1 MiB) y **~3,1× menos `Private_Dirty`** (10,5 vs 33,1 MiB).
  La diferencia que queda está sobre todo en `RssFile` (94,8 vs 28,0 MiB) y
  `RssAnon` (33,1 vs 10,4 MiB): iced tiene un heap más grande y más `VmExe`
  por su binario estático, mientras BamboUI mantiene el mínimo Vulkan/Intel.
- **Memoria virtual:** BamboUI tiene menos `VmSize` (723,1 vs 1.154,6 MiB,
  0,63×) y `VmPeak` (761,5 vs 1.164,7 MiB, 0,65×) al no mapear todos los ICD
  y sus dependencias. iced tiene menos `VmData` virtual (62,9 vs 90,7 MiB)
  pero más `VmLib` (226,1 vs 42,0 MiB); su `VmExe` es 11,8 MiB por el
  binario estático frente a 12 kB de BamboUI. Es memoria virtual, no
  residente.
- **Puntos en común:** ambas terminaron sin swap, sin hugepages, sin páginas
  bloqueadas/pinneadas y con 0 kB en KSM/LazyFree. BamboUI tiene más
  `RssShmem` (1,2 MiB vs 8 kB) y `Pss_Shmem` (1,0 MiB vs 4 kB); iced
  prácticamente no usa shmem.
- **Tamaño en disco:** iced (23,4 MiB) pesa ~15 % menos que el conjunto de
  BamboUI (27,4 KB + `libbamboo.so` 27,6 MiB), aunque en memoria residente
  BamboUI es ahora mucho más ligero (~3,2× menos RSS).
- **Hilos:** BamboUI usa 8 hilos; iced usa 12 (runtime tokio,
  workers de `iced_wgpu`/GL y threads de fonts/async). El porcentaje de CPU
  incluye todos ellos.

## Limitaciones y honestidad sobre la medición

- **Caché caliente:** los datos son warm start; la primera apertura en frío de cada binario puede ser más lenta
  (compilación inicial de shaders/caché GL, carga de librerías, escaneo de
  fuentes del sistema con cosmic-text). Las tablas usan las
  5 corridas de arranque y las muestras posteriores con caché caliente.
- **Carga de fondo y PSS compartido:** el escritorio tenía Xorg, Mutter y
  apps de fondo; el `loadavg` fue 1,70/1,56/1,25 → 1,65/1,58/1,28. No se usó entorno aislado ni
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
- **Backend distinto en iced (OpenGL vs Vulkan):** `iced_wgpu` crea la
  instancia con `InstanceFlags::empty()` y no permite activar
  `ALLOW_UNDERLYING_NONCOMPLIANT_ADAPTER`; con Mesa `hasvk` no conforme,
  Vulkan quedaría en `llvmpipe` (CPU) y sería una comparación injusta. Se
  forzó `Backend::Hardware(Api::OpenGL)` sobre el hardware Intel HD Graphics
  2500 (Mesa 25.2.8, GL 4.2 Core Profile). BamboUI usa Dawn/WebGPU/Vulkan.
  Por tanto las diferencias de CPU/RAM incluyen también API gráfica distinta,
  driver distinto y **MSAAx4** en iced frente al antialiasing analítico de
  BamboUI; no se puede atribuir todo al framework de UI. No se modificó el
  core de iced.
- **Versión de iced:** se usó la rama `main` del repo oficial en el commit
  `1778a675` (11-dic-2026), versión **0.15.0-dev**; el último tag publicado
  es 0.14.0. Los resultados pueden variar en la release estable.
- **Tipografía:** BamboUI usa Inter embebida con pesos reales; iced usa la
  fuente sans-serif del sistema vía cosmic-text/fontconfig (no Inter
  embebida) con pesos Medium/Semibold/Bold reales. La escena es idéntica en
  contenido, datos, colores, layout y fórmulas, pero el ancho de textos y el
  rasterizado de glifos difieren ligeramente (en iced el ancho del track de
  progreso se mide con `Paragraph` del propio iced).
- **Implementación de la app iced:** dibuja la escena completa con
  `canvas::Program` en cada `draw`, sin `canvas::Cache` para las partes
  estáticas; las métricas de texto se calculan una vez. Un diseño con caché
  de geometría estática podría reducir CPU de iced. BamboUI también
  reconstruye la vista en cada tick, pero el reparto de coste entre CPU/GPU
  no es idéntico.
- **Verificación de animación:** se repitieron las capturas de la ventana
  animada (tres por app, separadas ~1,05–1,05 s) y se comprobó que ambas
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
  que vive en buffers mapeados está dentro de RSS/PSS (parte puede quedar
  fuera de esas métricas en el driver GL).
- **Renders distintos:** BamboUI y iced tienen modelos de pintado,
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

# iced (repo oficial; commit medido 1778a675, rama main 0.15.0-dev)
cd /home/julian/Documentos/Proyectos/iced
cargo build --release -p iced_random_bench
BENCH_ANIM=1 ./target/release/iced_random_bench
BENCH_ANIM=0 ./target/release/iced_random_bench
```

El crate de iced vive en `examples/random_bench/` dentro del repo
`https://github.com/iced-rs/iced.git` (no toca el core de iced). Usa las
features por defecto más `advanced`, `canvas` y `tokio`. El backend GL
hardware (`Backend::Hardware(Api::OpenGL)`) está configurado en
`examples/random_bench/src/main.rs`. Todas las cifras (esta corrida y la
anterior con el loader completo) se midieron localmente con un harness de
benchmark no incluido en este repositorio.

## Ver también

- [Guía de benchmarks de BamboUI](../../../guides/benchmarks.md) — fases de
  arranque, `BAMBOO_BENCH` y cómo interpretar el warm start.
- [BamboUI vs GPUI](../gpui/gpui.md) — comparativa medida con apps idénticas:
  arranque, CPU y RAM completa.
- [BamboUI vs egui](../egui/egui.md) — comparativa medida con apps idénticas:
  arranque, CPU y RAM completa (wgpu/Vulkan hardware).
- [BamboUI vs iced](iced.md) — comparativa medida con apps idénticas:
  arranque, CPU y RAM completa (backend OpenGL documentado).
- [BamboUI vs Rune](../rune/rune.md) — comparativa medida con apps idénticas:
  arranque, CPU y RAM completa (Vulkan hardware, selección de ICD documentada).
- [Arquitectura: Renderer](../../../architecture/renderer.md) — pipeline GPU de
  BamboUI.
- Repositorio de iced: <https://github.com/iced-rs/iced>.
- Ejemplos usados: `examples/random_bench/` (BamboUI) y `examples/random_bench/` (repo iced).
