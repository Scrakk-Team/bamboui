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

#include <bamboo/core/embedded.hpp>
#include <bamboo/core/inspector.hpp>

#include <bamboo/core/bench.hpp>
#include <bamboo/core/log.hpp>
#include <bamboo/ui/element.hpp>
#include <bamboo/ui/signal.hpp>

#include "../gpu/dawn/context.hpp"
#include "../gpu/dawn/offscreen.hpp"
#include "../input/input.hpp"
#include "../layout/layout.hpp"
#include "../render/renderer.hpp"
#include "../text/text_internal.hpp"
#include "retained.hpp"

#include <GLFW/glfw3.h>

#include <chrono>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace bamboo {

namespace {

// Minimal Ui implementation used when BamboUI is hosted by another window.
// It intentionally does not own GLFW, a window or an event loop.
struct EmbeddedState final : Ui {
    Frame frame;
    ComponentRegistry m_components;
    gpu::Context m_gpu;
    render::Renderer m_renderer;
    std::function<Element(Ui&)> m_build;
    std::function<void()> m_paintUpdate;
    retained::PaintAudit m_paintAudit;
    std::map<std::string, NodeId, std::less<>> m_keyIndex;
    GLFWwindow* m_window = nullptr;
    void* m_previousUserPointer = nullptr;
    GLFWframebuffersizefun m_previousFramebufferSize = nullptr;
    GLFWcursorposfun m_previousCursorPos = nullptr;
    GLFWmousebuttonfun m_previousMouseButton = nullptr;
    bool m_callbacksInstalled = false;

    float m_logicalW = 1.0f;
    float m_logicalH = 1.0f;
    float m_scale = 1.0f;
    bool m_dirty = true;
    bool m_needsRender = false;
    // A scroll/gesture only moves content: re-lay out instead of rebuilding.
    bool m_reflow = false;
    // Smooth scroll active: each render call advances the easing by one step.
    bool m_scrollAnimating = false;
    bool m_needsResize = true;
    uint32_t m_generation = 0;
    bool m_warmed = false; // one-shot post-first-frame manifest warmup

    float m_mouseX = 0.0f;
    float m_mouseY = 0.0f;
    bool m_pressed = false;
    NodeId m_dragNode = kInvalidNode;

    // Scroll offsets by key, mirroring AppState: persisted across rebuilds
    // and readable from the build lambda (the generic-host virtualization
    // pattern slices its window by ui.scroll_offset(key)).
    std::map<std::string, float, std::less<>> m_scroll_offsets;
    std::map<std::string, float, std::less<>> m_scroll_offsets_x;
    std::map<std::string, float, std::less<>> m_scroll_targets;
    std::map<std::string, float, std::less<>> m_scroll_targets_x;
    std::vector<std::string> m_scrollBottomRequests;

    struct Overlay {
        bool visible = false;
        std::string id;
        Props props;
        float x = 0.0f;
        float y = 0.0f;
    } m_overlay;

    Theme& theme() override { return Theme::current(); }
    ComponentRegistry& components() override { return m_components; }
    float scale() const override { return m_scale; }
    float width() const override { return m_logicalW; }
    float height() const override { return m_logicalH; }
    void request_repaint() override { m_dirty = true; }
    void request_paint() override { m_needsRender = true; }
    void set_paint_update(std::function<void()> update) override {
        m_paintUpdate = std::move(update);
    }
    [[nodiscard]] Element find(std::string_view key) override {
        if (key.empty()) return {};
        const auto it = m_keyIndex.find(key);
        return it == m_keyIndex.end() ? Element{} : Element(it->second);
    }

    float scroll_offset(std::string_view key) override {
        const auto it = m_scroll_offsets.find(std::string(key));
        return it == m_scroll_offsets.end() ? 0.0f : it->second;
    }
    float scroll_offset_x(std::string_view key) override {
        const auto it = m_scroll_offsets_x.find(std::string(key));
        return it == m_scroll_offsets_x.end() ? 0.0f : it->second;
    }
    float scroll_max(std::string_view key) override {
        if (frame.root() == kInvalidNode) return 0.0f;
        for (NodeId id = 0; id < NodeId(frame.node_count()); ++id) {
            const Node& node = frame.node(id);
            if (node.style.scroll.enabled && node.scroll_key == key) {
                return node.scroll_max;
            }
        }
        return 0.0f;
    }
    void scroll_to_bottom(std::string_view key) override {
        if (key.empty()) return;
        m_scrollBottomRequests.emplace_back(key);
        m_dirty = true;
    }
    void set_scroll_offset(std::string_view key, float y) override {
        const std::string k(key);
        float applied = y;
        if (frame.root() != kInvalidNode && !key.empty()) {
            for (NodeId id = 0; id < NodeId(frame.node_count()); ++id) {
                Node& node = frame.node(id);
                if (!node.style.scroll.enabled || node.scroll_key != key) continue;
                layout::set_scroll_offset(frame, id, y, node.scroll_offset_x);
                node.scroll_target = node.scroll_offset;
                node.scroll_animating = false;
                applied = node.scroll_offset;
                break;
            }
        }
        m_scroll_offsets[k] = applied;
        m_scroll_targets[k] = applied;
        m_scrollAnimating = false;
        m_needsRender = true;
    }
    void set_scroll_offset_x(std::string_view key, float x) override {
        const std::string k(key);
        float applied = x;
        if (frame.root() != kInvalidNode && !key.empty()) {
            for (NodeId id = 0; id < NodeId(frame.node_count()); ++id) {
                Node& node = frame.node(id);
                if (!node.style.scroll.enabled || node.scroll_key != key) continue;
                layout::set_scroll_offset(frame, id, node.scroll_offset, x);
                node.scroll_target_x = node.scroll_offset_x;
                node.scroll_animating_x = false;
                applied = node.scroll_offset_x;
                break;
            }
        }
        m_scroll_offsets_x[k] = applied;
        m_scroll_targets_x[k] = applied;
        m_needsRender = true;
    }

    void show_overlay(std::string id, const Props& props, float x, float y) override {
        m_overlay.visible = true;
        m_overlay.id = std::move(id);
        m_overlay.props = props;
        m_overlay.x = x;
        m_overlay.y = y;
        m_dirty = true;
    }
    void hide_overlay() override {
        m_overlay.visible = false;
        m_dirty = true;
    }
};

EmbeddedState* stateOf(GLFWwindow* window) {
    return static_cast<EmbeddedState*>(glfwGetWindowUserPointer(window));
}

void onFramebufferSize(GLFWwindow* window, int, int) {
    if (EmbeddedState* s = stateOf(window)) {
        s->m_needsResize = true;
        s->m_dirty = true;
    }
}

void onCursorPos(GLFWwindow* window, double x, double y) {
    if (EmbeddedState* s = stateOf(window)) {
        s->m_mouseX = static_cast<float>(x);
        s->m_mouseY = static_cast<float>(y);
        s->m_needsRender = true;
    }
}

void onMouseButton(GLFWwindow* window, int button, int action, int) {
    EmbeddedState* s = stateOf(window);
    if (!s) return;

    if (action == GLFW_PRESS) {
        input::dispatch_click(s->frame, s->m_mouseX, s->m_mouseY);
        s->m_pressed = true;
        s->m_dragNode = input::draggable_at(s->frame, s->m_mouseX, s->m_mouseY);
    } else if (action == GLFW_RELEASE && s->m_pressed) {
        if (s->m_dragNode != kInvalidNode) {
            input::dispatch_drag(s->frame, s->m_dragNode, s->m_mouseX, s->m_mouseY);
        }
        s->m_pressed = false;
        s->m_dragNode = kInvalidNode;
    }
    s->m_needsRender = true;
}

void installCallbacks(GLFWwindow* window, EmbeddedState& s) {
    s.m_previousUserPointer = glfwGetWindowUserPointer(window);
    s.m_previousFramebufferSize = glfwSetFramebufferSizeCallback(window, &onFramebufferSize);
    s.m_previousCursorPos = glfwSetCursorPosCallback(window, &onCursorPos);
    s.m_previousMouseButton = glfwSetMouseButtonCallback(window, &onMouseButton);
    s.m_callbacksInstalled = true;
}

void clearCallbacks(EmbeddedState& s) {
    if (!s.m_callbacksInstalled || !s.m_window) return;
    glfwSetFramebufferSizeCallback(s.m_window, s.m_previousFramebufferSize);
    glfwSetCursorPosCallback(s.m_window, s.m_previousCursorPos);
    glfwSetMouseButtonCallback(s.m_window, s.m_previousMouseButton);
    if (glfwGetWindowUserPointer(s.m_window) == &s) {
        glfwSetWindowUserPointer(s.m_window, s.m_previousUserPointer);
    }
    s.m_callbacksInstalled = false;
}

void refreshMetrics(EmbeddedState& s) {
    int windowW = 0, windowH = 0, fbW = 0, fbH = 0;
    glfwGetWindowSize(s.m_window, &windowW, &windowH);
    glfwGetFramebufferSize(s.m_window, &fbW, &fbH);
    s.m_logicalW = static_cast<float>(windowW > 0 ? windowW : 1);
    s.m_logicalH = static_cast<float>(windowH > 0 ? windowH : 1);
    s.m_scale = (windowW > 0 && fbW > 0) ? static_cast<float>(fbW) / windowW : 1.0f;
    if (fbW > 0 && fbH > 0) s.m_gpu.configure(fbW, fbH);
    s.m_needsResize = false;
}

// Mirror of AppState's scroll persistence (app.cpp): offsets are keyed by
// scroll_key (auto-assigned structural path when empty) so a rebuild keeps
// the viewport where the user left it.
void apply_scroll_offsets(EmbeddedState& s, NodeId id, std::string& path) {
    Node& node = s.frame.node(id);
    if (node.scroll_key.empty()) node.scroll_key = path;
    if (node.style.scroll.enabled) {
        const auto it = s.m_scroll_offsets.find(node.scroll_key);
        node.scroll_offset = it == s.m_scroll_offsets.end() ? 0.0f : it->second;
        const auto it_x = s.m_scroll_offsets_x.find(node.scroll_key);
        node.scroll_offset_x =
            it_x == s.m_scroll_offsets_x.end() ? 0.0f : it_x->second;
        const auto it_t = s.m_scroll_targets.find(node.scroll_key);
        node.scroll_target = it_t == s.m_scroll_targets.end()
                                 ? node.scroll_offset
                                 : it_t->second;
        const auto it_tx = s.m_scroll_targets_x.find(node.scroll_key);
        node.scroll_target_x = it_tx == s.m_scroll_targets_x.end()
                                   ? node.scroll_offset_x
                                   : it_tx->second;
        node.scroll_animating = node.scroll_target != node.scroll_offset;
        node.scroll_animating_x = node.scroll_target_x != node.scroll_offset_x;
    }
    const size_t base = path.size();
    for (size_t i = 0; i < node.children.size(); ++i) {
        path.push_back('/');
        path += std::to_string(i);
        apply_scroll_offsets(s, node.children[i], path);
        path.resize(base);
    }
}

void store_scroll_offsets(EmbeddedState& s, NodeId id) {
    const Node& node = s.frame.node(id);
    if (node.style.scroll.enabled && !node.scroll_key.empty()) {
        s.m_scroll_offsets[node.scroll_key] = node.scroll_offset;
        s.m_scroll_offsets_x[node.scroll_key] = node.scroll_offset_x;
        s.m_scroll_targets[node.scroll_key] = node.scroll_target;
        s.m_scroll_targets_x[node.scroll_key] = node.scroll_target_x;
    }
    for (const NodeId child : node.children) store_scroll_offsets(s, child);
}

void rebuild(EmbeddedState& s) {
    detail::set_frame(&s.frame);
    s.frame.begin(s.m_logicalW, s.m_logicalH, ++s.m_generation);

    s.m_paintUpdate = nullptr;
    const auto build_start = std::chrono::steady_clock::now();
    Element root = s.m_build(s);
    bench::counters().build_ms +=
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - build_start)
            .count();
    if (!root.valid()) root = div().size_full();
    s.frame.append(s.frame.root(), root.id());

    if (s.m_overlay.visible) {
        Element overlay = s.m_components.create(s.m_overlay.id, s, s.m_overlay.props);
        if (overlay.valid()) {
            overlay.absolute().left(s.m_overlay.x).top(s.m_overlay.y);
            s.frame.append(s.frame.root(), overlay.id());
        }
    }

    if (!s.m_scroll_offsets.empty() || !s.m_scroll_offsets_x.empty()) {
        std::string scroll_path = "scroll";
        apply_scroll_offsets(s, s.frame.root(), scroll_path);
    }

    s.m_keyIndex.clear();
    for (NodeId id = 0; id < NodeId(s.frame.node_count()); ++id) {
        const Node& node = s.frame.node(id);
        if (!node.key.empty()) s.m_keyIndex.emplace(node.key, id);
    }
    const auto layout_start = std::chrono::steady_clock::now();
    layout::compute(s.frame, s.frame.root(), s.m_logicalW, s.m_logicalH, s.m_scale);
    if (!s.m_scrollBottomRequests.empty()) {
        for (const std::string& key : s.m_scrollBottomRequests) {
            for (NodeId id = 0; id < NodeId(s.frame.node_count()); ++id) {
                Node& node = s.frame.node(id);
                if (!node.style.scroll.enabled || node.scroll_key != key) continue;
                layout::set_scroll_offset(s.frame, id, node.scroll_max, node.scroll_offset_x);
                node.scroll_target = node.scroll_offset;
                node.scroll_target_x = node.scroll_offset_x;
                node.scroll_animating = false;
                node.scroll_animating_x = false;
                s.m_scroll_offsets[key] = node.scroll_offset;
                s.m_scroll_targets[key] = node.scroll_offset;
                s.m_scroll_offsets_x[key] = node.scroll_offset_x;
                s.m_scroll_targets_x[key] = node.scroll_offset_x;
                break;
            }
        }
        s.m_scrollBottomRequests.clear();
    }
    bench::counters().layout_ms +=
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - layout_start)
            .count();
    s.m_dirty = false;
    s.m_needsRender = true;
    s.frame.set_update_mode(UpdateMode::Global);
}

bool embedded_paint_audit_enabled() {
    static const bool enabled = [] {
        const char* e = std::getenv("BAMBOO_PAINT_AUDIT");
        return e && std::atoi(e) != 0;
    }();
    return enabled;
}

void draw(EmbeddedState& s) {
    s.m_needsRender = false;
    if (s.m_paintUpdate) {
        const bool audit = embedded_paint_audit_enabled();
        if (audit) s.m_paintAudit.capture(s.frame, s.frame.root(), s.m_generation);
        detail::set_frame(&s.frame);
        s.m_paintUpdate();
        if (audit) (void)s.m_paintAudit.check(s.frame, s.frame.root(), s.m_generation, true);
        s.frame.set_update_mode(UpdateMode::Manual);
    } else if (s.frame.update_mode() == UpdateMode::None) {
        s.frame.set_update_mode(UpdateMode::PaintBindings);
    }
    if (wgpu::TextureView view = s.m_gpu.begin_frame()) {
        s.m_renderer.render(s.frame, Theme::current(), view,
                            s.m_gpu.current_texture(), s.m_scale, glfwGetTime());
        s.m_gpu.end_frame();
    }
}

} // namespace

struct Embedded::Impl {
    EmbeddedState state;
    gpu::Offscreen offscreen;
    bool ownsWindow = false;
    bool offscreenMode = false;
    bool ownsGlobalState = false;
    std::chrono::steady_clock::time_point offscreenStart =
        std::chrono::steady_clock::now();
};

Embedded::Embedded(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

bool Embedded::initState(Impl& impl, const Theme& theme,
                         std::function<Element(Ui&)> build) {
    EmbeddedState& s = impl.state;
    s.m_build = std::move(build);
    Theme::set(theme);
    txt::init();
    load_components(s.m_components);
    if (detail::current_frame() != nullptr ||
        !SignalHook::install_for(&impl, [&s] { s.m_dirty = true; })) {
        return false;
    }
    detail::set_frame(&s.frame);
    impl.ownsGlobalState = true;
    return true;
}

std::unique_ptr<Embedded> Embedded::createCommon(const Options& options,
                                                 const Theme& theme,
                                                 std::function<Element(Ui&)> build,
                                                 GLFWwindow* window,
                                                 bool ownsWindow) {
    auto impl = std::make_unique<Impl>();
    EmbeddedState& s = impl->state;
    s.m_window = window;
    impl->ownsWindow = ownsWindow;

    if (!initState(*impl, theme, std::move(build))) return nullptr;
    if (!options.window.font_path.empty()) txt::set_default_font(options.window.font_path);

    installCallbacks(window, s);
    glfwSetWindowUserPointer(window, &s);
    refreshMetrics(s);

    auto fail = [&] {
        clearCallbacks(s);
        if (impl->ownsGlobalState) {
            SignalHook::clear_if(&*impl);
            if (detail::current_frame() == &s.frame) detail::set_frame(nullptr);
            impl->ownsGlobalState = false;
        }
        s.m_gpu.shutdown();
        if (ownsWindow) glfwDestroyWindow(window);
        return std::unique_ptr<Embedded>{};
    };

    if (!impl->ownsGlobalState) return fail();
    if (!s.m_gpu.init(window, options.vsync)) {
        BAMBOO_ERROR("Embedded: WebGPU context init failed");
        return fail();
    }
    if (!s.m_renderer.init(s.m_gpu.device, s.m_gpu.queue, s.m_gpu.format,
                           s.m_gpu.instance)) {
        BAMBOO_ERROR("Embedded: renderer init failed");
        return fail();
    }

    return std::unique_ptr<Embedded>(new Embedded(std::move(impl)));
}

Embedded::~Embedded() {
    if (!impl_) return;
    if (impl_->offscreenMode) {
        impl_->offscreen.shutdown();
    } else {
        clearCallbacks(impl_->state);
        impl_->state.m_gpu.shutdown();
    }
    if (impl_->ownsGlobalState) {
        SignalHook::clear_if(&*impl_);
        if (detail::current_frame() == &impl_->state.frame) detail::set_frame(nullptr);
        impl_->ownsGlobalState = false;
    }
    if (impl_->ownsWindow && impl_->state.m_window) {
        glfwDestroyWindow(impl_->state.m_window);
    }
}

std::unique_ptr<Embedded> Embedded::attach(const Options& options,
                                           const Theme& theme,
                                           std::function<Element(Ui&)> build) {
    GLFWwindow* window = options.parent;
    if (!window) {
        BAMBOO_ERROR("Embedded::attach requires a host window");
        return nullptr;
    }
    return createCommon(options, theme, std::move(build), window, false);
}

std::unique_ptr<Embedded> Embedded::overlay(const Options& options,
                                            const Theme& theme,
                                            std::function<Element(Ui&)> build) {
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
    glfwWindowHint(GLFW_FLOATING, GLFW_TRUE);
    glfwWindowHint(GLFW_TRANSPARENT_FRAMEBUFFER, GLFW_TRUE);

    GLFWwindow* window = glfwCreateWindow(options.window.width, options.window.height,
                                          options.window.title.c_str(), nullptr, nullptr);
    if (!window) {
        BAMBOO_ERROR("Embedded::overlay: cannot create the UI window");
        return nullptr;
    }
    if (options.parent) {
        int x = 0, y = 0;
        glfwGetWindowPos(options.parent, &x, &y);
        glfwSetWindowPos(window, x, y);
    }
    return createCommon(options, theme, std::move(build), window, true);
}

std::unique_ptr<Embedded> Embedded::offscreen(const Theme& theme,
                                              std::function<Element(Ui&)> build) {
    auto impl = std::make_unique<Impl>();
    impl->offscreenMode = true;
    if (!initState(*impl, theme, std::move(build))) return nullptr;

    impl->offscreenStart = std::chrono::steady_clock::now();
    if (!impl->offscreen.init()) {
        BAMBOO_ERROR("Embedded::offscreen: device init failed");
        impl->offscreen.shutdown();
        SignalHook::clear_if(&*impl);
        if (detail::current_frame() == &impl->state.frame) detail::set_frame(nullptr);
        impl->ownsGlobalState = false;
        return nullptr;
    }
    if (!impl->state.m_renderer.init(impl->offscreen.device(),
                                     impl->offscreen.queue(),
                                     impl->offscreen.format(),
                                     impl->offscreen.instance())) {
        BAMBOO_ERROR("Embedded::offscreen: renderer init failed");
        impl->offscreen.shutdown();
        SignalHook::clear_if(&*impl);
        if (detail::current_frame() == &impl->state.frame) detail::set_frame(nullptr);
        impl->ownsGlobalState = false;
        return nullptr;
    }
    return std::unique_ptr<Embedded>(new Embedded(std::move(impl)));
}

std::vector<std::uint8_t> Embedded::render(int width, int height) {
    Impl& impl = *impl_;
    EmbeddedState& s = impl.state;
    if (!impl.offscreenMode || width <= 0 || height <= 0) return {};
    if (!impl.offscreen.resize(width, height)) return {};

    s.m_logicalW = static_cast<float>(width);
    s.m_logicalH = static_cast<float>(height);
    s.m_scale = 1.0f;
    bool rebuilt = false;
    if (s.m_dirty) {
        rebuild(s);
        rebuilt = true;
        // BAMBOO_INSPECT dumps the laid-out tree once per rebuild: the same
        // inspector developers get in the windowed app, usable headless.
        if (std::getenv("BAMBOO_INSPECT")) {
            InspectOptions opts;
            opts.show_update_mode = true;
            std::fputs(inspect_tree(s.frame, opts).c_str(), stderr);
            const std::vector<NodeId> path =
                inspect_path_at(s.frame, s.m_mouseX, s.m_mouseY);
            std::fputs("[hit path] ", stderr);
            for (size_t i = 0; i < path.size(); ++i) {
                std::fprintf(stderr, "%u%s", path[i], i + 1 == path.size() ? "\n" : " > ");
            }
        }
    } else if (s.m_reflow) {
        // Wheel/scroll and splitter gestures reuse the existing tree: re-lay
        // it out instead of rebuilding every component.
        layout::compute(s.frame, s.frame.root(), s.m_logicalW, s.m_logicalH, s.m_scale);
        s.m_reflow = false;
        s.frame.set_update_mode(UpdateMode::Global);
        // Inspectors that follow an interactive gesture (wheel, splitter) need
        // the post-reflow tree too, not only the one from the last rebuild.
        if (std::getenv("BAMBOO_INSPECT")) {
            std::fputs("[reflow]\n", stderr);
            InspectOptions opts;
            opts.show_update_mode = true;
            std::fputs(inspect_tree(s.frame, opts).c_str(), stderr);
        }
    }

    // Smooth scrolling: one fixed step per rendered frame. The rects move and
    // the tree is painted as-is; layout is not involved.
    if (s.m_scrollAnimating) {
        s.m_scrollAnimating = layout::step_scroll(s.frame, 1.0f / 60.0f);
        store_scroll_offsets(s, s.frame.root());
        s.m_needsRender = true;
        if (std::getenv("BAMBOO_SCROLL_DEBUG")) {
            for (NodeId id = 0; id < s.frame.node_count(); ++id) {
                const Node& n = s.frame.node(id);
                if (!n.style.scroll.enabled || !n.scroll_animating) continue;
                std::fprintf(stderr,
                             "[smooth] id=%u offset=%.2f target=%.2f max=%.1f\n", id,
                             n.scroll_offset, n.scroll_target, n.scroll_max);
            }
        }
    }

    s.m_needsRender = false;
    if (s.m_paintUpdate) {
        const bool audit = embedded_paint_audit_enabled();
        if (audit) s.m_paintAudit.capture(s.frame, s.frame.root(), s.m_generation);
        detail::set_frame(&s.frame);
        s.m_paintUpdate();
        if (audit) (void)s.m_paintAudit.check(s.frame, s.frame.root(), s.m_generation, true);
        if (!rebuilt) s.frame.set_update_mode(UpdateMode::Manual);
    } else if (!rebuilt && s.frame.update_mode() == UpdateMode::None) {
        s.frame.set_update_mode(UpdateMode::PaintBindings);
    }
    const double now = impl.offscreenMode
                           ? std::chrono::duration<double>(
                                 std::chrono::steady_clock::now() - impl.offscreenStart)
                                 .count()
                           : glfwGetTime();
    if (wgpu::TextureView view = impl.offscreen.beginFrame()) {
        s.m_renderer.render(s.frame, Theme::current(), view,
                            impl.offscreen.currentTexture(), 1.0f, now);
    }
    std::vector<std::uint8_t> pixels = impl.offscreen.readback();
    if (!s.m_warmed) {
        s.m_warmed = true;
        s.m_components.preload_parsed();
    }
    return pixels;
}

void Embedded::set_pointer(float x, float y) {
    EmbeddedState& s = impl_->state;
    s.m_mouseX = x;
    s.m_mouseY = y;
    s.m_needsRender = true;
}

void Embedded::set_mouse_down(bool down) {
    EmbeddedState& s = impl_->state;
    if (down) {
        input::dispatch_click(s.frame, s.m_mouseX, s.m_mouseY);
        s.m_pressed = true;
        s.m_dragNode = input::draggable_at(s.frame, s.m_mouseX, s.m_mouseY);
    } else if (s.m_pressed) {
        if (s.m_dragNode != kInvalidNode) {
            input::dispatch_drag(s.frame, s.m_dragNode, s.m_mouseX, s.m_mouseY);
        }
        s.m_pressed = false;
        s.m_dragNode = kInvalidNode;
    }
    s.m_needsRender = true;
}

void Embedded::set_wheel(float delta) {
    EmbeddedState& s = impl_->state;
    if (delta == 0.0f) return;
    if (std::getenv("BAMBOO_SCROLL_DEBUG")) {
        for (NodeId id = 0; id < s.frame.node_count(); ++id) {
            const Node& n = s.frame.node(id);
            if (!n.style.scroll.enabled) continue;
            std::fprintf(stderr,
                         "[scroll-node] id=%u rect=(%.1f,%.1f,%.1f,%.1f) content_h=%.1f max=%.1f kids=%zu\n",
                         id, n.rect.x, n.rect.y, n.rect.w, n.rect.h, n.scroll_content_h,
                         n.scroll_max, n.children.size());
            if (!n.children.empty()) {
                const Node& c = s.frame.node(n.children.front());
                std::fprintf(stderr, "    child=%u rect=(%.1f,%.1f,%.1f,%.1f) intr_h=%.1f\n",
                             n.children.front(), c.rect.x, c.rect.y, c.rect.w, c.rect.h,
                             c.intrinsic_h);
            }
        }
        std::fprintf(stderr, "[scroll-pick] pointer=(%.1f,%.1f)\n", s.m_mouseX, s.m_mouseY);
    }
    // Same resolution as the windowed wheel handler: the topmost scroll
    // viewport under the pointer takes the delta in 48px steps.
    const NodeId target = input::scroll_at(s.frame, s.m_mouseX, s.m_mouseY);
    if (target == kInvalidNode || target >= s.frame.node_count()) return;
    Node& node = s.frame.node(target);
    if (std::getenv("BAMBOO_SCROLL_DEBUG")) {
        std::fprintf(stderr, "[wheel] target=%u max=%.1f off=%.1f delta=%.1f\n", target,
                     node.scroll_max, node.scroll_offset, delta);
    }
    // One notch is about five text lines. The target accumulates across
    // events and the render loop eases toward it, so the capture harness sees
    // the same smooth glide the window does.
    constexpr float kStep = 96.0f;
    if (!node.scroll_animating) node.scroll_target = node.scroll_offset;
    node.scroll_target =
        std::clamp(node.scroll_target - delta * kStep, 0.0f, node.scroll_max);
    node.scroll_animating = node.scroll_target != node.scroll_offset;
    // Persist like AppState's wheel handler: a rebuild landing before the
    // first glide step must not lose the gesture's target.
    if (!node.scroll_key.empty()) {
        s.m_scroll_targets[node.scroll_key] = node.scroll_target;
        s.m_scroll_offsets[node.scroll_key] = node.scroll_offset;
    }
    s.m_scrollAnimating = node.scroll_animating;
    s.m_needsRender = true;
}

void Embedded::tick() {
    EmbeddedState& s = impl_->state;
    glfwPollEvents();
    if (s.m_needsResize) refreshMetrics(s);
    if (s.m_dirty) rebuild(s);
    if (s.m_needsRender) draw(s);
    if (!s.m_warmed) {
        s.m_warmed = true;
        s.m_components.preload_parsed();
    }
}

void Embedded::set_bounds(int x, int y, int width, int height) {
    GLFWwindow* window = impl_->state.m_window;
    glfwSetWindowPos(window, x, y);
    glfwSetWindowSize(window, width, height);
    impl_->state.m_needsResize = true;
}

GLFWwindow* Embedded::window() const {
    return impl_->state.m_window;
}

void Embedded::invalidate() {
    impl_->state.m_dirty = true;
}

} // namespace bamboo
