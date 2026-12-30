// Copyright 2026 BamboUI Contributors
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
//
// SPDX-License-Identifier: Apache-2.0

#include "context.hpp"
#include "adapter_select.hpp"
#include "shared_features.hpp"
#include "vulkan_icd.hpp"

#include <bamboo/core/bench.hpp>
#include <bamboo/core/log.hpp>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include <GLFW/glfw3.h>

#if defined(__linux__)
#include <dlfcn.h>
#include <unistd.h>
#elif defined(_WIN32)
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#include <windows.h>
#endif

namespace bamboo::gpu {

namespace {

// Dawn pipeline cache: per-pipeline compiled-program blobs keyed by Dawn
// itself, browsed through load/store callbacks on the device descriptor.
// Persisting them on disk makes warm launches skip the driver shader
// compilers. Together with the Linux ICD selection in vulkan_icd.hpp (which
// keeps unrelated drivers such as libLLVM/lavapipe and proprietary GPU
// compiler stacks from being mapped at all) this keeps startup and idle RAM
// low. One file per entry, named by a 128-bit hash of the key, written
// atomically (tmp + rename).
struct PipelineCacheState {
    std::mutex mutex;
    std::string dir;
};

PipelineCacheState& pipeline_cache_state() {
    static PipelineCacheState state;
    return state;
}

std::string pipeline_cache_entry_path(const std::string& dir, const uint8_t* key,
                                      size_t key_size) {
    uint64_t h1 = 0xcbf29ce484222325ull;
    uint64_t h2 = 0x84222325cbf29ce4ull;
    for (size_t i = 0; i < key_size; ++i) {
        h1 ^= key[i];
        h1 *= 0x100000001b3ull;
        h2 ^= key[i];
        h2 *= 0x100000001b3ull;
    }
    char name[48];
    std::snprintf(name, sizeof(name), "%016llx%016llx.bin",
                  static_cast<unsigned long long>(h1),
                  static_cast<unsigned long long>(h2));
    return dir + "/" + name;
}

size_t dawn_load_cache_data(size_t key_size, const uint8_t* key, size_t value_size,
                            uint8_t* value, void*, void*) {
    PipelineCacheState& st = pipeline_cache_state();
    std::lock_guard<std::mutex> lock(st.mutex);
    std::ifstream in(pipeline_cache_entry_path(st.dir, key, key_size), std::ios::binary);
    if (!in) return 0;
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)),
                              std::istreambuf_iterator<char>());
    const size_t n = std::min(data.size(), value_size);
    if (n) std::memcpy(value, data.data(), n);
    // Full stored size: Dawn retries with a suitably sized buffer when the
    // copy was truncated, and treats 0 as a miss.
    return data.size();
}

void dawn_store_cache_data(size_t key_size, const uint8_t* key, size_t value_size,
                           const uint8_t* value, void*, void*) {
    PipelineCacheState& st = pipeline_cache_state();
    std::lock_guard<std::mutex> lock(st.mutex);
    const std::string path = pipeline_cache_entry_path(st.dir, key, key_size);
    std::string tmp = path + ".tmp";
#if defined(__linux__)
    tmp += std::to_string(static_cast<long long>(::getpid()));
#elif defined(_WIN32)
    tmp += std::to_string(static_cast<unsigned long>(::GetCurrentProcessId()));
#endif
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return;
        out.write(reinterpret_cast<const char*>(value), std::streamsize(value_size));
        out.flush();
        if (!out) {
            out.close();
            std::error_code remove_ec;
            std::filesystem::remove(tmp, remove_ec);
            return;
        }
    }
    std::error_code ec;
#if defined(_WIN32)
    // Replace atomically even when a previous launch already stored this key.
    // A process-specific tmp name keeps concurrent launches from colliding.
    const std::wstring wtmp = std::filesystem::path(tmp).wstring();
    const std::wstring wpath = std::filesystem::path(path).wstring();
    if (!::MoveFileExW(wtmp.c_str(), wpath.c_str(),
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::filesystem::remove(tmp, ec);
    }
#else
    std::filesystem::rename(tmp, path, ec);
    if (ec) std::filesystem::remove(tmp, ec);
#endif
}

bool setup_pipeline_cache(WGPUDawnCacheDeviceDescriptor& desc, std::string& isolation_key) {
    if (const char* off = std::getenv("BAMBOO_PIPELINE_CACHE")) {
        std::string_view value(off);
        if (value == "0" || value == "off" || value == "false") return false;
    }
    PipelineCacheState& st = pipeline_cache_state();
    std::lock_guard<std::mutex> lock(st.mutex);
    if (st.dir.empty()) {
        std::string dir;
        if (const char* custom = std::getenv("BAMBOO_PIPELINE_CACHE_DIR")) {
            dir = custom;
#if defined(_WIN32)
        } else if (const char* local = std::getenv("LOCALAPPDATA"); local && *local) {
            dir = std::string(local) + "/bamboo/dawn-cache";
        } else if (const char* profile = std::getenv("USERPROFILE"); profile && *profile) {
            dir = std::string(profile) + "/AppData/Local/bamboo/dawn-cache";
#else
        } else if (const char* xdg = std::getenv("XDG_CACHE_HOME"); xdg && *xdg) {
            dir = std::string(xdg) + "/bamboo/dawn-cache";
        } else if (const char* home = std::getenv("HOME"); home && *home) {
            dir = std::string(home) + "/.cache/bamboo/dawn-cache";
#endif
        }
        if (dir.empty()) return false;
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        if (ec) return false;
        st.dir = std::move(dir);
        BAMBOO_INFO("WebGPU: pipeline cache at %s", st.dir.c_str());
    }
    isolation_key = "bambooui";
    // The C++ callback helpers have no converters for these raw KV
    // signatures, so fill the C descriptor directly (its first member is
    // the chain header, which is all nextInChain needs).
    WGPUDawnCacheDeviceDescriptor c_desc{};
    c_desc.chain.sType = WGPUSType_DawnCacheDeviceDescriptor;
    c_desc.isolationKey = WGPUStringView{isolation_key.data(), isolation_key.size()};
    c_desc.dawnLoadCacheDataCallbackInfo.callback =
        reinterpret_cast<WGPUDawnLoadCacheDataCallback>(&dawn_load_cache_data);
    c_desc.dawnStoreCacheDataCallbackInfo.callback =
        reinterpret_cast<WGPUDawnStoreCacheDataCallback>(&dawn_store_cache_data);
    desc = c_desc;
    return true;
}

} // namespace

bool Context::init_device(bool vsync_) {
    vsync = vsync_;

    // SPIR-V shader sources are an opt-in instance feature in this Dawn build.
    wgpu::InstanceFeatureName features[] = {wgpu::InstanceFeatureName::TimedWaitAny,
                                            wgpu::InstanceFeatureName::ShaderSourceSPIRV};
    wgpu::InstanceLimits limits{};
    limits.timedWaitAnyMaxCount = 16;

    wgpu::InstanceDescriptor instance_desc{};
    instance_desc.requiredFeatureCount = 2;
    instance_desc.requiredFeatures = features;
    instance_desc.requiredLimits = &limits;

    // On Linux, temporarily limit the Vulkan loader to the ICD(s) matching
    // the display GPU so it does not preload lavapipe/libLLVM, proprietary
    // NVIDIA and other installed drivers on every startup. Fall back to the
    // full loader if instance/adapter creation does not succeed.
    bool selected_icds = false;
    bool have_adapter = false;
    {
        ScopedVulkanIcdSelection selection;
        selected_icds = selection.active();
        instance = wgpu::CreateInstance(&instance_desc);
        if (instance && request_best_adapter(instance, adapter, selected_icds, "WebGPU")) {
            have_adapter = true;
            if (selected_icds) {
                wgpu::AdapterInfo info{};
                if (adapter.GetInfo(&info) != wgpu::Status::Success ||
                    info.backendType != wgpu::BackendType::Vulkan) {
                    have_adapter = false;
                }
            }
        }
    }
    if (!have_adapter && selected_icds) {
        instance = nullptr;
        adapter = nullptr;
        BAMBOO_WARN("WebGPU: restricted Vulkan ICD failed, retrying with the full loader");
        instance = wgpu::CreateInstance(&instance_desc);
        if (!instance) {
            BAMBOO_ERROR("WebGPU: cannot create instance");
            return false;
        }
        if (!request_best_adapter(instance, adapter, false, "WebGPU")) return false;
    } else if (!have_adapter) {
        if (!instance) {
            BAMBOO_ERROR("WebGPU: cannot create instance");
        }
        return false;
    }

    // Device requests are resolved through the instance event loop.
    {
        wgpu::DeviceDescriptor descriptor{};
        descriptor.label = "BamboUI device";
        std::vector<wgpu::FeatureName> device_features;
        if (bool(adapter.HasFeature(wgpu::FeatureName::DawnAllowUndefinedLoadStoreOp))) {
            device_features.push_back(wgpu::FeatureName::DawnAllowUndefinedLoadStoreOp);
        }
        dawn_features::append_supported_shared_features(adapter, device_features);
        descriptor.requiredFeatures = device_features.data();
        descriptor.requiredFeatureCount = device_features.size();
        WGPUDawnCacheDeviceDescriptor cache_desc{};
        std::string cache_isolation_key;
        if (setup_pipeline_cache(cache_desc, cache_isolation_key)) {
            descriptor.nextInChain =
                reinterpret_cast<const wgpu::ChainedStruct*>(&cache_desc);
        }
        descriptor.SetUncapturedErrorCallback(
            [](const wgpu::Device&, wgpu::ErrorType type, wgpu::StringView message) {
                std::string_view text = message;
                BAMBOO_ERROR("WebGPU error (%d): %.*s", int(type), int(text.size()), text.data());
            });

        bool done = false;
        auto future = adapter.RequestDevice(
            &descriptor, wgpu::CallbackMode::WaitAnyOnly,
            [&](wgpu::RequestDeviceStatus status, wgpu::Device dev, wgpu::StringView message) {
                if (status == wgpu::RequestDeviceStatus::Success) {
                    device = std::move(dev);
                } else {
                    std::string_view text = message;
                    BAMBOO_ERROR("WebGPU: no device (%d): %.*s", int(status), int(text.size()), text.data());
                }
                done = true;
            });
        instance.WaitAny(future, UINT64_MAX);
        if (!done || !device) return false;
    }

    queue = device.GetQueue();
    return bool(device);
}

bool Context::init(GLFWwindow* window, bool vsync_) {
    if (!init_device(vsync_)) {
        shutdown();
        return false;
    }
    if (!init_surface(window)) {
        shutdown();
        return false;
    }
    return true;
}

void Context::release_native(NativeSurface& native) {
#if defined(__APPLE__)
    macos::shutdown(native.macos_surface);
#else
    (void)native;
#endif
}

bool Context::capture_native(GLFWwindow* window, NativeSurface& out) {
    // GLFW/Cocoa accessors and the Dawn surface lifecycle run on the UI thread.
    // Device creation is the only phase allowed to run in the background.
#if defined(__linux__)
    // GLFW may be built with X11 only, Wayland only, or both. The native
    // accessors are resolved at runtime so BamboUI links against any build.
    using GetDisplayFn = void* (*)();
    using GetX11WindowFn = unsigned long (*)(GLFWwindow*);
    using GetWaylandWindowFn = void* (*)(GLFWwindow*);

    auto* get_x11_display = reinterpret_cast<GetDisplayFn>(dlsym(RTLD_DEFAULT, "glfwGetX11Display"));
    auto* get_x11_window = reinterpret_cast<GetX11WindowFn>(dlsym(RTLD_DEFAULT, "glfwGetX11Window"));
    auto* get_wayland_display =
        reinterpret_cast<GetDisplayFn>(dlsym(RTLD_DEFAULT, "glfwGetWaylandDisplay"));
    auto* get_wayland_window =
        reinterpret_cast<GetWaylandWindowFn>(dlsym(RTLD_DEFAULT, "glfwGetWaylandWindow"));

    if (get_x11_display && get_x11_window && get_x11_display() != nullptr) {
        out.display = get_x11_display();
        out.x11_window = uint64_t(get_x11_window(window));
        out.wayland = false;
    } else if (get_wayland_display && get_wayland_window &&
               get_wayland_display() != nullptr) {
        out.display = get_wayland_display();
        out.handle = get_wayland_window(window);
        out.wayland = true;
    } else {
        BAMBOO_ERROR("WebGPU: no X11/Wayland display available");
        return false;
    }
#elif defined(_WIN32)
    out.display = GetModuleHandle(nullptr);
    out.handle = glfwGetWin32Window(window);
#elif defined(__APPLE__)
    if (!macos::capture(window, out.macos_surface, out.width, out.height,
                        out.content_scale)) {
        macos::shutdown(out.macos_surface);
        BAMBOO_ERROR("WebGPU: cannot capture Cocoa/Metal surface");
        return false;
    }
#else
#error "BamboUI: unsupported platform for the Dawn surface"
#endif

#if !defined(__APPLE__)
    int fb_w = 0, fb_h = 0;
    glfwGetFramebufferSize(window, &fb_w, &fb_h);
    out.width = fb_w > 0 ? fb_w : 1;
    out.height = fb_h > 0 ? fb_h : 1;
#endif
    return true;
}

bool Context::create_surface(NativeSurface& native) {
#if defined(__APPLE__)
    // Keep the borrowed view/layer until shutdown even if Dawn rejects the
    // surface, so failure cleanup can detach only what this adapter installed.
    m_macos_surface = native.macos_surface;
    m_macos_content_scale = native.content_scale;
#endif
    // ── Surface ─────────────────────────────────────────────────────────────
    wgpu::SurfaceDescriptor surface_desc{};
#if defined(__linux__)
    wgpu::SurfaceSourceXlibWindow xlib{};
    wgpu::SurfaceSourceWaylandSurface wayland{};
    if (native.wayland) {
        wayland.display = native.display;
        wayland.surface = native.handle;
        surface_desc.nextInChain = &wayland;
    } else {
        xlib.display = native.display;
        xlib.window = native.x11_window;
        surface_desc.nextInChain = &xlib;
    }
#elif defined(_WIN32)
    wgpu::SurfaceSourceWindowsHWND hwnd{};
    hwnd.hinstance = static_cast<HINSTANCE>(native.display);
    hwnd.hwnd = static_cast<HWND>(native.handle);
    surface_desc.nextInChain = &hwnd;
#elif defined(__APPLE__)
    wgpu::SurfaceSourceMetalLayer metal{};
    metal.layer = native.macos_surface.layer;
    surface_desc.nextInChain = &metal;
#endif

    surface = instance.CreateSurface(&surface_desc);
    if (!surface) {
        BAMBOO_ERROR("WebGPU: cannot create surface");
#if defined(__APPLE__)
        macos::shutdown(m_macos_surface);
        native.macos_surface = {};
#endif
        return false;
    }

    wgpu::SurfaceCapabilities caps{};
    if (surface.GetCapabilities(adapter, &caps) != wgpu::Status::Success || caps.formatCount == 0) {
        BAMBOO_ERROR("WebGPU: surface has no formats");
        surface = nullptr;
#if defined(__APPLE__)
        macos::shutdown(m_macos_surface);
        native.macos_surface = {};
#endif
        return false;
    }

    format = caps.formats[0];
    for (size_t i = 0; i < caps.formatCount; ++i) {
        if (caps.formats[i] == wgpu::TextureFormat::BGRA8Unorm) {
            format = caps.formats[i];
            break;
        }
    }

    surface_usage = wgpu::TextureUsage::RenderAttachment | wgpu::TextureUsage::CopySrc;
    if ((caps.usages & wgpu::TextureUsage::TextureBinding) != wgpu::TextureUsage::None)
        surface_usage |= wgpu::TextureUsage::TextureBinding;
    if ((caps.usages & wgpu::TextureUsage::CopyDst) != wgpu::TextureUsage::None)
        surface_usage |= wgpu::TextureUsage::CopyDst;

    present_mode = wgpu::PresentMode::Fifo;
    if (std::getenv("BAMBOO_SCROLL_TRACE")) {
        std::fprintf(stderr, "[present] vsync=%d mailbox_available=%d\n", int(vsync),
                     [&] {
                         for (size_t i = 0; i < caps.presentModeCount; ++i) {
                             if (caps.presentModes[i] == wgpu::PresentMode::Mailbox) return 1;
                         }
                         return 0;
                     }());
    }
    if (!vsync) {
        for (size_t i = 0; i < caps.presentModeCount; ++i) {
            if (caps.presentModes[i] == wgpu::PresentMode::Mailbox) {
                present_mode = wgpu::PresentMode::Mailbox;
                break;
            }
        }
    }

#if defined(__APPLE__)
    macos::configure(m_macos_surface, native.width, native.height,
                     native.content_scale);
#endif
    m_initialized = true;
    if (!configure(native.width, native.height)) {
        m_initialized = false;
        surface = nullptr;
#if defined(__APPLE__)
        macos::shutdown(m_macos_surface);
        native.macos_surface = {};
#endif
        return false;
    }
#if defined(__APPLE__)
    native.macos_surface = {};
#endif
    return true;
}

bool Context::init_surface(GLFWwindow* window) {
    NativeSurface native{};
    if (!capture_native(window, native)) {
        shutdown();
        return false;
    }
    if (!create_surface(native)) {
        shutdown();
        return false;
    }
    return true;
}

bool Context::configure(int w, int h, float content_scale) {
    // Surface lifecycle is serialized on the UI thread. Zero-size windows are
    // minimized/occluded on macOS; leave the last valid configuration intact.
    if (!m_initialized || !surface || !device) return false;
    if (w <= 0 || h <= 0) return false;
#if defined(__APPLE__)
    if (content_scale > 0.0f) m_macos_content_scale = content_scale;
    macos::configure(m_macos_surface, w, h, m_macos_content_scale);
#endif
    width = w;
    height = h;

    wgpu::SurfaceConfiguration config{};
    config.device = device;
    config.format = format;
    config.usage = surface_usage;
    config.width = uint32_t(w);
    config.height = uint32_t(h);
    config.alphaMode = wgpu::CompositeAlphaMode::Auto;
    config.presentMode = present_mode;

    surface.Configure(&config);
    return true;
}

wgpu::TextureView Context::begin_frame() {
    wgpu::SurfaceTexture current{};
    surface.GetCurrentTexture(&current);

    const auto status = current.status;
    if (status != wgpu::SurfaceGetCurrentTextureStatus::SuccessOptimal &&
        status != wgpu::SurfaceGetCurrentTextureStatus::SuccessSuboptimal) {
        if (status == wgpu::SurfaceGetCurrentTextureStatus::Outdated ||
            status == wgpu::SurfaceGetCurrentTextureStatus::Lost) {
            // Reconfigure on the next frame; the app owns window dimensions.
            BAMBOO_WARN("WebGPU: surface %s, skipping frame", status == wgpu::SurfaceGetCurrentTextureStatus::Outdated ? "outdated" : "lost");
        }
        return nullptr;
    }

    m_current_texture = current.texture;
    m_view = current.texture.CreateView();
    return m_view;
}

void Context::end_frame() {
    if (!surface) return;
    const auto present_begin = std::chrono::steady_clock::now();
    surface.Present();
    bench::counters().present_ms +=
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - present_begin)
            .count();
    m_view = nullptr;
    m_current_texture = nullptr;
}

void Context::shutdown() {
    m_view = nullptr;
    m_current_texture = nullptr;
    m_initialized = false;
    surface = nullptr;
#if defined(__APPLE__)
    macos::shutdown(m_macos_surface);
#endif
    queue = nullptr;
    device = nullptr;
    adapter = nullptr;
    instance = nullptr;
}

} // namespace bamboo::gpu
