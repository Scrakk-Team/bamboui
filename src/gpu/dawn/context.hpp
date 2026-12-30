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

#pragma once

#include <dawn/webgpu_cpp.h>

#include <cstdint>

#include "macos_surface.hpp"

struct GLFWwindow;

namespace bamboo::gpu {

// Thin WebGPU (Dawn) context: instance → adapter → device → surface.
// The rest of BamboUI only sees logical pixels; this layer owns the swapchain.
class Context {
public:
    // Native handles and the Dawn surface are created/configured on the UI
    // thread. Only device creation may run in the background.
    struct NativeSurface {
        void* display = nullptr;
        void* handle = nullptr;
        uint64_t x11_window = 0;
        bool wayland = false;
#if defined(__APPLE__)
        macos::Surface macos_surface{};
        float content_scale = 1.0f;
#endif
        int width = 1;
        int height = 1;
    };

    bool init(GLFWwindow* window, bool vsync);
    // Device half: no window, no GLFW calls.
    bool init_device(bool vsync);
    // Called on the UI thread: only GLFW accessors, no Dawn objects.
    bool capture_native(GLFWwindow* window, NativeSurface& out);
    // Called on the serialized UI thread after init_device().
    bool create_surface(NativeSurface& native);
    // Releases a captured native surface when device setup fails before
    // create_surface() takes ownership of its lifecycle state.
    void release_native(NativeSurface& native);
    // Convenience for hosts that init on a single thread.
    bool init_surface(GLFWwindow* window);
    bool configure(int width, int height, float content_scale = 0.0f);
    void shutdown();

    wgpu::TextureView begin_frame();
    void end_frame();
    // Texture backing the current frame (same drawable as begin_frame's view).
    // Effects copy small backdrop regions from it instead of rendering the
    // whole frame into an offscreen scene target and blitting it back.
    [[nodiscard]] wgpu::Texture current_texture() const { return m_current_texture; }

    [[nodiscard]] bool valid() const { return bool(device); }

    wgpu::Instance instance;
    wgpu::Adapter adapter;
    wgpu::Device device;
    wgpu::Queue queue;
    wgpu::Surface surface;
    wgpu::TextureFormat format = wgpu::TextureFormat::BGRA8Unorm;
    wgpu::PresentMode present_mode = wgpu::PresentMode::Fifo;
    // What the swapchain image actually supports (configured conditionally).
    wgpu::TextureUsage surface_usage =
        wgpu::TextureUsage::RenderAttachment | wgpu::TextureUsage::CopySrc;

    int width = 0;
    int height = 0;
    bool vsync = true;

private:
    // Surface lifecycle is serialized by the caller: device creation may run
    // in the background, but surface/configure/frame/shutdown stay on one UI
    // thread while the native window and Cocoa view are alive.
    bool m_initialized = false;
    wgpu::TextureView m_view;
    wgpu::Texture m_current_texture;
#if defined(__APPLE__)
    macos::Surface m_macos_surface{};
    float m_macos_content_scale = 1.0f;
#endif
};

} // namespace bamboo::gpu
