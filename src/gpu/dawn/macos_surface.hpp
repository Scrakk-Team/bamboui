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

struct GLFWwindow;

namespace bamboo::gpu::macos {

// Opaque Cocoa objects. A host-owned layer is never replaced. When this
// adapter installs a layer, it restores the view's previous wantsLayer state.
struct Surface {
    void* view = nullptr;
    void* layer = nullptr;
    bool installed_layer = false;
    bool previous_wants_layer = false;
};

// Must be called on the Cocoa/GLFW thread. Rejects a view that already has a
// host-owned layer; otherwise installs one CAMetalLayer and returns borrowed
// pointers. The caller must invoke shutdown on every successful capture.
bool capture(GLFWwindow* window, Surface& out, int& framebuffer_width,
             int& framebuffer_height, float& content_scale);

// Must be called on the Cocoa/GLFW thread before the view is destroyed.
void configure(const Surface& surface, int framebuffer_width, int framebuffer_height,
               float content_scale);

// Drops borrowed handles and removes only the layer installed by capture. A
// host layer that appeared or changed while active is left untouched.
void shutdown(Surface& surface);

} // namespace bamboo::gpu::macos
