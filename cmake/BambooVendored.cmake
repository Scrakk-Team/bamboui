# Copyright 2026 BamboUI Contributors
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#
# SPDX-License-Identifier: Apache-2.0

# Static third-party code linked into libbamboo.so.
#
# The distribution promise is one file: libbamboo.so. GLFW and HarfBuzz are
# therefore built from source as static libraries here, instead of being taken
# from pkg-config (which only offers the shared objects on common distros).
# Dawn already ships as libwebgpu_dawn.a; FreeType, WebP and TIFF come from
# their static archives (see Dependencies.cmake).
#
# FetchContent caches sources under the build tree, so the download happens
# once per build directory.

include(FetchContent)

option(BAMBOO_VENDOR_DEPS "Build GLFW and HarfBuzz statically into libbamboo.so" ON)

if(NOT BAMBOO_VENDOR_DEPS)
    return()
endif()

set(_bamboo_saved_shared ${BUILD_SHARED_LIBS})
set(_bamboo_saved_pic ${CMAKE_POSITION_INDEPENDENT_CODE})
set(BUILD_SHARED_LIBS OFF)
# Static archives still have to be PIC: they are linked into libbamboo.so.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# ── GLFW 3.4 ────────────────────────────────────────────────────────────────
# Select only the native window backend. Apple uses Cocoa; Linux keeps X11
# (Wayland remains disabled to avoid the protocol toolchain).
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
if(APPLE)
    set(GLFW_BUILD_COCOA ON CACHE BOOL "" FORCE)
    set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_X11 OFF CACHE BOOL "" FORCE)
else()
    set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_X11 ON CACHE BOOL "" FORCE)
endif()
set(GLFW_LIBRARY_TYPE STATIC CACHE STRING "" FORCE)
FetchContent_Declare(bamboo_glfw
    URL https://github.com/glfw/glfw/archive/refs/tags/3.4.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(bamboo_glfw)

# ── FreeType 2.13.3 ─────────────────────────────────────────────────────────
# No zlib/png/bzip2/brotli: the bundled font is an uncompressed TTF, and every
# optional decoder would add a non-PIC archive to the shared object.
set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
# pkg_check_modules(HARFBUZZ) in the parent scope leaves HARFBUZZ_FOUND set;
# FreeType's configure would trust it and enable its hb interop (which then
# needs hb.h). Shadow it so the option is actually honored.
set(HARFBUZZ_FOUND FALSE)
FetchContent_Declare(bamboo_freetype
    URL https://github.com/freetype/freetype/archive/refs/tags/VER-2-13-3.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(bamboo_freetype)

# ── HarfBuzz 8.5.0 ──────────────────────────────────────────────────────────
# No glib/ICU/graphite: the project only needs the OpenType shaper, and every
# optional backend would add another dependency to bundle.
set(HB_BUILD_SUBSET OFF CACHE BOOL "" FORCE)
set(HB_BUILD_UTILS OFF CACHE BOOL "" FORCE)
set(HB_HAVE_GLIB OFF CACHE BOOL "" FORCE)
set(HB_HAVE_GOBJECT OFF CACHE BOOL "" FORCE)
set(HB_HAVE_ICU OFF CACHE BOOL "" FORCE)
set(HB_HAVE_CAIRO OFF CACHE BOOL "" FORCE)
set(HB_HAVE_FREETYPE ON CACHE BOOL "" FORCE)
set(HB_HAVE_GRAPHITE2 OFF CACHE BOOL "" FORCE)
set(HB_HAVE_INTROSPECTION OFF CACHE BOOL "" FORCE)
FetchContent_Declare(bamboo_harfbuzz
    URL https://github.com/harfbuzz/harfbuzz/releases/download/8.5.0/harfbuzz-8.5.0.tar.xz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(bamboo_harfbuzz)

# HarfBuzz's target publishes the dynamic FreeType it found; libbamboo.so links
# the static FreeType archive instead, so the interface list is dropped to keep
# libfreetype.so out of DT_NEEDED.
set_target_properties(harfbuzz PROPERTIES INTERFACE_LINK_LIBRARIES "")

set(BUILD_SHARED_LIBS ${_bamboo_saved_shared})
set(CMAKE_POSITION_INDEPENDENT_CODE ${_bamboo_saved_pic})

add_library(BambooVendored::glfw ALIAS glfw)
add_library(BambooVendored::harfbuzz ALIAS harfbuzz)
