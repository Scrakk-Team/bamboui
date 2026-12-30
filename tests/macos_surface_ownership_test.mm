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

#define GLFW_EXPOSE_NATIVE_COCOA 1
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>

#include <cstdio>

#include "gpu/dawn/macos_surface.hpp"

namespace {

bool expect(bool condition, const char* message) {
    if (!condition) std::fprintf(stderr, "macOS surface ownership: %s\n", message);
    return condition;
}

} // namespace

int main() {
    @autoreleasepool {
        if (!glfwInit()) return 1;
        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);

        GLFWwindow* host_window = glfwCreateWindow(64, 64, "ownership-host", nullptr, nullptr);
        if (!host_window) {
            glfwTerminate();
            return 1;
        }
        NSWindow* host_ns_window = glfwGetCocoaWindow(host_window);
        NSView* host_view = [host_ns_window contentView];
        CALayer* host_layer = [CALayer layer];
        [host_view setWantsLayer:YES];
        [host_view setLayer:host_layer];

        bamboo::gpu::macos::Surface rejected{};
        int width = 0;
        int height = 0;
        float scale = 1.0f;
        const bool rejected_capture = bamboo::gpu::macos::capture(
            host_window, rejected, width, height, scale);
        const bool host_preserved = [host_view layer] == host_layer;
        bamboo::gpu::macos::shutdown(rejected);
        const bool host_preserved_after_shutdown = [host_view layer] == host_layer;
        glfwDestroyWindow(host_window);

        if (!expect(!rejected_capture, "capture accepted a host-owned layer") ||
            !expect(host_preserved, "capture changed a host-owned layer") ||
            !expect(host_preserved_after_shutdown,
                   "shutdown changed a host-owned layer")) {
            glfwTerminate();
            return 1;
        }

        GLFWwindow* standalone_window =
            glfwCreateWindow(64, 64, "ownership-standalone", nullptr, nullptr);
        if (!standalone_window) {
            glfwTerminate();
            return 1;
        }
        NSView* standalone_view =
            [glfwGetCocoaWindow(standalone_window) contentView];
        const BOOL previous_wants_layer = [standalone_view wantsLayer];
        bamboo::gpu::macos::Surface installed{};
        const bool installed_capture = bamboo::gpu::macos::capture(
            standalone_window, installed, width, height, scale);
        const bool installed_on_view =
            installed_capture && [standalone_view layer] ==
                                     (__bridge CALayer*)installed.layer;
        bamboo::gpu::macos::shutdown(installed);
        const bool restored = [standalone_view layer] == nil &&
                              [standalone_view wantsLayer] == previous_wants_layer;
        glfwDestroyWindow(standalone_window);
        glfwTerminate();

        return expect(installed_capture, "standalone capture failed") &&
                       expect(installed_on_view, "adapter layer was not installed") &&
                       expect(restored, "installed layer/state was not restored")
                   ? 0
                   : 1;
    }
}
