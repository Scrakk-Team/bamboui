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

# BamboUI dependencies
# ─ GLFW (window) · HarfBuzz + FreeType (text) · Dawn (WebGPU)

if(APPLE)
    # macOS is Cocoa/Metal only: never enter the pkg-config/X11 dependency path.
    set(BAMBOO_VENDOR_DEPS ON CACHE BOOL "" FORCE)
    include(cmake/BambooVendored.cmake)
    add_library(PkgConfig::GLFW3 ALIAS glfw)
    add_library(PkgConfig::FREETYPE2 ALIAS freetype)
    add_library(PkgConfig::HARFBUZZ ALIAS harfbuzz)
    set(GLFW3_FOUND TRUE)
    set(FREETYPE2_FOUND TRUE)
    set(HARFBUZZ_FOUND TRUE)
    find_package(ICU REQUIRED COMPONENTS uc i18n data)
    add_library(PkgConfig::ICU INTERFACE IMPORTED)
    target_link_libraries(PkgConfig::ICU INTERFACE ICU::uc ICU::i18n ICU::data)
    find_package(Threads REQUIRED)
elseif(BAMBOO_NATIVE_WINDOWS)
    # Native Windows: vcpkg/system CMake packages. No pkg-config requirement.
    set(BAMBOO_VENDOR_DEPS OFF)
    find_package(glfw3 CONFIG REQUIRED)
    if(TARGET glfw AND NOT TARGET PkgConfig::GLFW3)
        add_library(PkgConfig::GLFW3 ALIAS glfw)
    endif()
    set(GLFW3_FOUND TRUE)

    find_package(freetype CONFIG REQUIRED)
    if(TARGET freetype AND NOT TARGET PkgConfig::FREETYPE2)
        add_library(PkgConfig::FREETYPE2 ALIAS freetype)
    endif()
    find_package(harfbuzz CONFIG REQUIRED)
    find_package(ICU REQUIRED COMPONENTS uc i18n data)

    find_package(WebP CONFIG QUIET)
    if(TARGET WebP::webp)
        add_library(PkgConfig::WEBP ALIAS WebP::webp)
        set(WEBP_FOUND TRUE)
    endif()
    find_package(TIFF QUIET)
    if(TARGET TIFF::TIFF)
        add_library(PkgConfig::TIFF ALIAS TIFF::TIFF)
        set(TIFF_FOUND TRUE)
    endif()
    find_package(Threads REQUIRED)
else()

find_package(PkgConfig REQUIRED)

# GLFW and HarfBuzz are compiled static into libbamboo.so so the shipped
# library does not depend on other .so files. See BambooVendored.cmake.
include(cmake/BambooVendored.cmake)
if(TARGET glfw)
    add_library(PkgConfig::GLFW3 ALIAS glfw)
    set(GLFW3_FOUND TRUE)
else()
    # Prefer a vendored/newer GLFW (third_party/glfw) when present, so the build
    # uses an up-to-date GLFW even on distros shipping an older one.
    set(_glfw_vendored "${CMAKE_CURRENT_SOURCE_DIR}/third_party/glfw")
    if(EXISTS "${_glfw_vendored}/lib/cmake/glfw3/glfw3Config.cmake")
        list(PREPEND CMAKE_PREFIX_PATH "${_glfw_vendored}")
        find_package(glfw3 3.4 CONFIG REQUIRED)
        add_library(PkgConfig::GLFW3 ALIAS glfw)
        set(GLFW3_FOUND TRUE)
    else()
        pkg_check_modules(GLFW3 REQUIRED IMPORTED_TARGET glfw3)
    endif()
endif()
if(NOT TARGET BambooVendored::harfbuzz)
    pkg_check_modules(HARFBUZZ REQUIRED IMPORTED_TARGET harfbuzz)
endif()
pkg_check_modules(FREETYPE2 REQUIRED IMPORTED_TARGET freetype2)
# Unicode segmentation (graphemes, line-break opportunities, bidi).
if(CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
    # Cross MSVC build: ICU archives were built for the MSVC ABI out of
    # tree. Import them explicitly (FindICU only probes .so/.lib names
    # and ICUConfig.cmake does not exist for this install).
    set(BAMBOO_ICU_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/.win-deps/deps-msvc-md/include")
    foreach(_icu_comp uc i18n data)
        set(_icu_lib "${CMAKE_CURRENT_SOURCE_DIR}/.win-deps/deps-msvc-md/lib/libicu${_icu_comp}.a")
        if(NOT EXISTS "${_icu_lib}")
            set(_icu_lib "${CMAKE_CURRENT_SOURCE_DIR}/.win-deps/icu-msvc-build/lib/libicu${_icu_comp}.a")
        endif()
        add_library(ICU::${_icu_comp} STATIC IMPORTED)
        set_target_properties(ICU::${_icu_comp} PROPERTIES
            IMPORTED_LOCATION "${_icu_lib}"
            INTERFACE_INCLUDE_DIRECTORIES "${BAMBOO_ICU_INCLUDE_DIR}")
    endforeach()
    target_link_libraries(ICU::uc INTERFACE ICU::data)
    # udata.o references icudt79_dat via the dllimport pointer; the
    # archive only defines the plain symbol. Alias the import pointer
    # onto it so the stubdata lookup resolves locally.
    set_property(TARGET ICU::data APPEND PROPERTY INTERFACE_LINK_OPTIONS
        "-Wl,/alternatename:$__imp_icudt79_dat=icudt79_dat")
    # (same escaping workaround as in the top-level CMakeLists)
    target_link_libraries(ICU::i18n INTERFACE ICU::uc)
else()
    pkg_check_modules(ICU REQUIRED IMPORTED_TARGET icu-uc icu-i18n)
endif()
# Optional raster formats beyond stb_image's built-in set.
pkg_check_modules(WEBP QUIET IMPORTED_TARGET libwebp)
pkg_check_modules(TIFF QUIET IMPORTED_TARGET libtiff-4)
# MinGW pkg-config files drag GCC runtime libs (-lstdc++ -lpthread -lm)
# that have no meaning for an MSVC-ABI link.
if(CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
    get_property(_imported DIRECTORY PROPERTY IMPORTED_TARGETS)
    foreach(_pkg_target IN LISTS _imported)
        if(_pkg_target MATCHES "^PkgConfig::")
            get_target_property(_libs ${_pkg_target} INTERFACE_LINK_LIBRARIES)
            if(_libs)
                list(FILTER _libs EXCLUDE REGEX "stdc|gcc_s|pthread|^-lm|^m(\\.lib)?$")
                set_property(TARGET ${_pkg_target} PROPERTY INTERFACE_LINK_LIBRARIES "${_libs}")
            endif()
        endif()
    endforeach()
endif()

find_package(Threads REQUIRED)

endif() # BAMBOO_NATIVE_WINDOWS

# ── Dawn (WebGPU) ───────────────────────────────────────────────────────────
# BAMBOO_DAWN_MODE:
#   local    → third_party/dawn (default, vendored/prebuilt)
#   system   → find_package(Dawn)
#   download → fetch the pinned prebuilt release if missing
set(BAMBOO_DAWN_MODE "local" CACHE STRING "Dawn source: local | system | download")
set(BAMBOO_DAWN_TAG "v20261104.212356" CACHE STRING "Dawn release tag")

if(APPLE)
    if(CMAKE_OSX_ARCHITECTURES STREQUAL "")
        if(CMAKE_HOST_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$")
            set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "macOS architectures" FORCE)
        elseif(CMAKE_HOST_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
            set(CMAKE_OSX_ARCHITECTURES "x86_64" CACHE STRING "macOS architectures" FORCE)
        else()
            message(FATAL_ERROR
                "Cannot infer CMAKE_OSX_ARCHITECTURES from CMAKE_HOST_SYSTEM_PROCESSOR='${CMAKE_HOST_SYSTEM_PROCESSOR}'; pass arm64, x86_64 or arm64;x86_64 explicitly.")
        endif()
        message(STATUS "macOS: defaulting CMAKE_OSX_ARCHITECTURES to ${CMAKE_OSX_ARCHITECTURES}")
    endif()
    if(CMAKE_OSX_ARCHITECTURES MATCHES "(^|;)arm64(;|$)" AND CMAKE_OSX_ARCHITECTURES MATCHES "(^|;)x86_64(;|$)")
        set(_bamboo_dawn_macos_arch "universal")
        set(_bamboo_dawn_macos_root "${CMAKE_CURRENT_SOURCE_DIR}/third_party/dawn-universal")
    elseif(CMAKE_OSX_ARCHITECTURES MATCHES "(^|;)x86_64(;|$)")
        set(_bamboo_dawn_macos_arch "x86_64")
        set(_bamboo_dawn_macos_root "${CMAKE_CURRENT_SOURCE_DIR}/third_party/dawn-x86_64")
    elseif(CMAKE_OSX_ARCHITECTURES MATCHES "(^|;)arm64(;|$)")
        set(_bamboo_dawn_macos_arch "arm64")
        set(_bamboo_dawn_macos_root "${CMAKE_CURRENT_SOURCE_DIR}/third_party/dawn-arm64")
    else()
        message(FATAL_ERROR "Unsupported CMAKE_OSX_ARCHITECTURES='${CMAKE_OSX_ARCHITECTURES}'")
    endif()
    if(DEFINED BAMBOO_DAWN_CONFIG_ARCH AND
       NOT "${BAMBOO_DAWN_CONFIG_ARCH}" STREQUAL "${_bamboo_dawn_macos_arch}")
        message(FATAL_ERROR
            "This build directory was configured for Dawn architecture '${BAMBOO_DAWN_CONFIG_ARCH}', not '${_bamboo_dawn_macos_arch}'. Use a fresh build directory when changing CMAKE_OSX_ARCHITECTURES.")
    endif()
    set(BAMBOO_DAWN_CONFIG_ARCH "${_bamboo_dawn_macos_arch}" CACHE INTERNAL
        "Dawn architecture selected for this build directory")
    set(BAMBOO_DAWN_ROOT "${_bamboo_dawn_macos_root}" CACHE PATH "Dawn root")
    set(BAMBOO_DAWN_URL_ARM64
        "https://github.com/google/dawn/releases/download/${BAMBOO_DAWN_TAG}/Dawn-5d740418dea3c204d82fc369305bd5f8c76f1d49-macos-latest-Release.tar.gz"
        CACHE STRING "Verified Dawn macOS arm64 archive URL")
    set(BAMBOO_DAWN_URL_X86_64
        "https://github.com/google/dawn/releases/download/${BAMBOO_DAWN_TAG}/Dawn-5d740418dea3c204d82fc369305bd5f8c76f1d49-macos-15-intel-Release.tar.gz"
        CACHE STRING "Verified Dawn macOS x86_64 archive URL")
    set(BAMBOO_DAWN_URL_UNIVERSAL "" CACHE STRING "Verified universal Dawn macOS archive URL")
    set(BAMBOO_DAWN_SHA256_ARM64
        "59e489cca13e1270edc441e185107e7a3ac8c581604557ca097d55b2f6b2103e"
        CACHE STRING "SHA-256 for the verified arm64 Dawn archive")
    set(BAMBOO_DAWN_SHA256_X86_64
        "6ce0c1839d0cb9500f0036cc1adb293fe9bf691974279acc1ca8ce98c3e9b088"
        CACHE STRING "SHA-256 for the verified x86_64 Dawn archive")
    set(BAMBOO_DAWN_SHA256_UNIVERSAL "" CACHE STRING "SHA-256 for the verified universal Dawn archive")
    set(BAMBOO_DAWN_SHA256 "" CACHE STRING "SHA-256 for BAMBOO_DAWN_URL (macOS download override)")
    if(_bamboo_dawn_macos_arch STREQUAL "x86_64")
        set(_bamboo_dawn_default_url "${BAMBOO_DAWN_URL_X86_64}")
        set(_bamboo_dawn_default_sha256 "${BAMBOO_DAWN_SHA256_X86_64}")
    elseif(_bamboo_dawn_macos_arch STREQUAL "universal")
        set(_bamboo_dawn_default_url "${BAMBOO_DAWN_URL_UNIVERSAL}")
        set(_bamboo_dawn_default_sha256 "${BAMBOO_DAWN_SHA256_UNIVERSAL}")
    else()
        set(_bamboo_dawn_default_url "${BAMBOO_DAWN_URL_ARM64}")
        set(_bamboo_dawn_default_sha256 "${BAMBOO_DAWN_SHA256_ARM64}")
    endif()
elseif(BAMBOO_NATIVE_WINDOWS)
    set(BAMBOO_DAWN_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/dawn-win" CACHE PATH "Dawn root")
    set(_bamboo_dawn_default_url
        "https://github.com/google/dawn/releases/download/${BAMBOO_DAWN_TAG}/Dawn-5d740418dea3c204d82fc369305bd5f8c76f1d49-windows-latest-Release.tar.gz")
else()
    set(BAMBOO_DAWN_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/dawn" CACHE PATH "Dawn root")
    set(_bamboo_dawn_default_url
        "https://github.com/google/dawn/releases/download/${BAMBOO_DAWN_TAG}/Dawn-5d740418dea3c204d82fc369305bd5f8c76f1d49-ubuntu-latest-Release.tar.gz")
endif()
set(BAMBOO_DAWN_URL "${_bamboo_dawn_default_url}" CACHE STRING "Dawn prebuilt URL")

if(BAMBOO_DAWN_MODE STREQUAL "local" AND NOT EXISTS "${BAMBOO_DAWN_ROOT}/include/dawn/webgpu_cpp.h")
    if(APPLE AND _bamboo_dawn_macos_arch STREQUAL "universal")
        message(FATAL_ERROR
            "Dawn not found at ${BAMBOO_DAWN_ROOT}. There is no pinned universal macOS Dawn archive: provide BAMBOO_DAWN_ROOT or BAMBOO_DAWN_MODE=download with an explicit universal URL and SHA-256; Ubuntu artifacts are never selected on macOS.")
    else()
        message(STATUS "Dawn not found in third_party, downloading prebuilt release…")
        set(BAMBOO_DAWN_MODE "download" CACHE STRING "" FORCE)
    endif()
endif()

if(BAMBOO_DAWN_MODE STREQUAL "download" AND NOT EXISTS "${BAMBOO_DAWN_ROOT}/include/dawn/webgpu_cpp.h")
    if(APPLE)
        if(BAMBOO_DAWN_SHA256 STREQUAL "")
            set(BAMBOO_DAWN_SHA256 "${_bamboo_dawn_default_sha256}")
        endif()
        if(BAMBOO_DAWN_URL STREQUAL "" OR BAMBOO_DAWN_SHA256 STREQUAL "")
            message(FATAL_ERROR
                "BAMBOO_DAWN_MODE=download on macOS requires a verified URL and SHA-256 (BAMBOO_DAWN_URL_${_bamboo_dawn_macos_arch} + BAMBOO_DAWN_SHA256_${_bamboo_dawn_macos_arch}, or explicit BAMBOO_DAWN_URL/BAMBOO_DAWN_SHA256)")
        endif()
    endif()
    set(_archive "${CMAKE_CURRENT_BINARY_DIR}/dawn-prebuilt.tar.gz")
    if(APPLE)
        file(DOWNLOAD "${BAMBOO_DAWN_URL}" "${_archive}" SHOW_PROGRESS TIMEOUT 900
             EXPECTED_HASH "SHA256=${BAMBOO_DAWN_SHA256}")
    else()
        file(DOWNLOAD "${BAMBOO_DAWN_URL}" "${_archive}" SHOW_PROGRESS TIMEOUT 900)
    endif()
    file(ARCHIVE_EXTRACT INPUT "${_archive}" DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/dawn-extract")
    file(GLOB _dawn_dirs "${CMAKE_CURRENT_BINARY_DIR}/dawn-extract/Dawn-*")
    list(GET _dawn_dirs 0 _dawn_dir)
    file(MAKE_DIRECTORY "${BAMBOO_DAWN_ROOT}")
    file(COPY "${_dawn_dir}/" DESTINATION "${BAMBOO_DAWN_ROOT}")
endif()

add_library(bamboo_dawn INTERFACE)

if(BAMBOO_DAWN_MODE STREQUAL "system")
    find_package(Dawn CONFIG REQUIRED)
    target_link_libraries(bamboo_dawn INTERFACE dawn::webgpu_dawn)
else()
    set(_dawn_cmake "${BAMBOO_DAWN_ROOT}/lib64/cmake/Dawn")
    if(NOT EXISTS "${_dawn_cmake}/DawnConfig.cmake")
        set(_dawn_cmake "${BAMBOO_DAWN_ROOT}/lib/cmake/Dawn")
    endif()
    if(NOT EXISTS "${_dawn_cmake}/DawnConfig.cmake")
        message(FATAL_ERROR "Dawn config not found under ${BAMBOO_DAWN_ROOT}")
    endif()
    find_package(Dawn CONFIG REQUIRED PATHS "${_dawn_cmake}" NO_DEFAULT_PATH)
    target_link_libraries(bamboo_dawn INTERFACE dawn::webgpu_dawn)
    message(STATUS "Dawn: ${BAMBOO_DAWN_ROOT}")
endif()

# The Dawn config carries MSVC consumer link flags (-ignore:4221 and .lib
# names). clang++ in MSVC mode forwards to lld-link, which resolves .lib
# names but rejects the raw flag as a driver argument.
if(WIN32 AND TARGET dawn::webgpu_dawn)
    if(CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC" AND NOT BAMBOO_NATIVE_WINDOWS)
        set_property(TARGET dawn::webgpu_dawn PROPERTY INTERFACE_LINK_LIBRARIES
            "dawn::dawn_public_config;Threads::Threads;user32.lib;advapi32.lib;bcrypt.lib;dbghelp.lib;dxguid.lib;d3d12.lib;dxgi.lib;ole32.lib")
    elseif(BAMBOO_NATIVE_WINDOWS)
        # Native MSVC: the release config carries Linux-flavored flags; replace
        # them with the system libraries the static Dawn archive needs.
        set_property(TARGET dawn::webgpu_dawn PROPERTY INTERFACE_LINK_OPTIONS "")
        set_property(TARGET dawn::webgpu_dawn PROPERTY INTERFACE_LINK_LIBRARIES
            "dawn::dawn_public_config;Threads::Threads;user32.lib;advapi32.lib;bcrypt.lib;dbghelp.lib;dxguid.lib;d3d12.lib;dxgi.lib;ole32.lib;onecore_apiset.lib")
    elseif(NOT MSVC)
        set_property(TARGET dawn::webgpu_dawn PROPERTY INTERFACE_LINK_OPTIONS "")
        set_property(TARGET dawn::webgpu_dawn PROPERTY INTERFACE_LINK_LIBRARIES
            "dawn::dawn_public_config;Threads::Threads;user32;advapi32;bcrypt;dbghelp;dxguid;d3d12;dxgi;ole32")
    endif()
endif()
