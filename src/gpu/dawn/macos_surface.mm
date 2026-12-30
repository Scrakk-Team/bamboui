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

#include "macos_surface.hpp"

#if defined(__APPLE__)

#define GLFW_EXPOSE_NATIVE_COCOA 1
#include <GLFW/glfw3native.h>

#import <Cocoa/Cocoa.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

namespace bamboo::gpu::macos {
namespace {

NSView* view_for(GLFWwindow* window) {
    if (!window) return nil;
    NSWindow* ns_window = glfwGetCocoaWindow(window);
    if (!ns_window) return nil;
    return [ns_window contentView];
}

CAMetalLayer* install_metal_layer(NSView* view, Surface& out) {
    if (!view || [view layer] != nil) return nil;

    out.previous_wants_layer = [view wantsLayer];
    CAMetalLayer* layer = [CAMetalLayer layer];
    id<MTLDevice> device = MTLCreateSystemDefaultDevice();
    if (!device) return nil;
    [layer setDevice:device];
#if !__has_feature(objc_arc)
    [device release];
#endif
    [view setWantsLayer:YES];
    [view setLayer:layer];
    if ([view layer] != layer) {
        [view setWantsLayer:out.previous_wants_layer];
        return nil;
    }
    out.installed_layer = true;
    return layer;
}

void update_layer(CAMetalLayer* layer, NSView* view, int width, int height,
                  float scale) {
    if (!layer || !view || width <= 0 || height <= 0) return;
    [layer setContentsScale:(scale > 0.0f ? scale : 1.0f)];
    [layer setFrame:[view bounds]];
    [layer setDrawableSize:CGSizeMake(width, height)];
    [layer setPixelFormat:MTLPixelFormatBGRA8Unorm];
}

} // namespace

void shutdown(Surface& surface) {
    @autoreleasepool {
        NSView* view = (__bridge NSView*)surface.view;
        CALayer* layer = (__bridge CALayer*)surface.layer;
        if (surface.installed_layer && view && [view layer] == layer) {
            [view setLayer:nil];
            [view setWantsLayer:surface.previous_wants_layer];
        }
        surface = {};
    }
}

bool capture(GLFWwindow* window, Surface& out, int& framebuffer_width,
             int& framebuffer_height, float& content_scale) {
    @autoreleasepool {
        out = {};
        NSView* view = view_for(window);
        if (!view) return false;

        CAMetalLayer* layer = install_metal_layer(view, out);
        if (!layer) {
            // Embedded::attach must not replace a host-owned layer. Standalone
            // windows start layerless, so they take the install path above.
            return false;
        }

        int width = 0;
        int height = 0;
        glfwGetFramebufferSize(window, &width, &height);
        float scale = 1.0f;
        glfwGetWindowContentScale(window, &scale, nullptr);
        out.view = (__bridge void*)view;
        out.layer = (__bridge void*)layer;
        framebuffer_width = width;
        framebuffer_height = height;
        content_scale = scale;
        if (width <= 0 || height <= 0) {
            shutdown(out);
            return false;
        }
        update_layer(layer, view, width, height, scale);
        return true;
    }
}

void configure(const Surface& surface, int framebuffer_width, int framebuffer_height,
               float content_scale) {
    @autoreleasepool {
        NSView* view = (__bridge NSView*)surface.view;
        CAMetalLayer* layer = (__bridge CAMetalLayer*)surface.layer;
        update_layer(layer, view, framebuffer_width, framebuffer_height, content_scale);
    }
}

} // namespace bamboo::gpu::macos

#else

namespace bamboo::gpu::macos {
bool capture(GLFWwindow*, Surface&, int&, int&, float&) { return false; }
void configure(const Surface&, int, int, float) {}
void shutdown(Surface& surface) { surface = {}; }
} // namespace bamboo::gpu::macos

#endif
