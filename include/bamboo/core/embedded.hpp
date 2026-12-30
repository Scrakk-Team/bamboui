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

#include <bamboo/core/app.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

struct GLFWwindow;

namespace bamboo {

// Embeds BamboUI inside a window owned by another application.
//
// The host keeps control of its own main loop: it calls tick() once per frame.
// No App::run(), no blocking loop and no glfwInit/glfwTerminate are performed
// here — the host owns GLFW. Two modes are supported:
//
//   * attach(...)  : draw into a GLFWwindow the host already created.
//                    Use only when that window's surface is dedicated to UI.
//   * overlay(...) : create a borderless, floating, transparent window that
//                    paints on top of a foreign window. This is the mode the
//                    engine uses, since its own window is an OpenGL surface.
class Embedded {
public:
    struct Options {
        WindowOptions window{};   // size, title, font
        GLFWwindow* parent = nullptr; // foreign window to overlay (optional)
        bool vsync = true;
    };

    ~Embedded();

    static std::unique_ptr<Embedded> attach(const Options& options,
                                            const Theme& theme,
                                            std::function<Element(Ui&)> build);
    static std::unique_ptr<Embedded> overlay(const Options& options,
                                             const Theme& theme,
                                             std::function<Element(Ui&)> build);

    // No window and no surface: renders into an offscreen texture and returns
    // premultiplied RGBA for the host to composite inside its own window.
    static std::unique_ptr<Embedded> offscreen(const Theme& theme,
                                               std::function<Element(Ui&)> build);

    // Pump events, rebuild the UI when dirty and present one frame.
    void tick();

    // Offscreen mode: build/layout/render one frame at the requested size and
    // return premultiplied RGBA (4 bytes per pixel, top-down).
    std::vector<std::uint8_t> render(int width, int height);

    // Input forwarded from the host window (offscreen mode needs no GLFW).
    void set_pointer(float x, float y);
    void set_mouse_down(bool down);
    void set_wheel(float delta);

    // Move/resize the UI window (overlay mode).
    void set_bounds(int x, int y, int width, int height);

    GLFWwindow* window() const;

    // Force a rebuild on the next tick (e.g. the host changed a theme token).
    void invalidate();

private:
    struct Impl;
    explicit Embedded(std::unique_ptr<Impl> impl);
    static std::unique_ptr<Embedded> createCommon(const Options& options,
                                                  const Theme& theme,
                                                  std::function<Element(Ui&)> build,
                                                  GLFWwindow* window,
                                                  bool ownsWindow);
    static bool initState(Impl& impl, const Theme& theme,
                          std::function<Element(Ui&)> build);
    std::unique_ptr<Impl> impl_;
};

} // namespace bamboo
