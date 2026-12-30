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
#include <bamboo/anim/anim.hpp>
#include <bamboo/component/registry.hpp>
#include <bamboo/core/keyboard.hpp>
#include <bamboo/core/state.hpp>
#include <bamboo/core/window_limits.hpp>
#include <bamboo/platform/desktop/AppIdentity.hpp>
#include <bamboo/ui/element.hpp>
#include <bamboo/ui/signal.hpp>
#include <bamboo/ui/theme.hpp>
#include <cstdint>
#include <functional>
#include <optional>
#include <map>
#include <string>
#include <string_view>

namespace bamboo {

namespace ime {
class ImeService;
}

struct PointerPosition {
    float x = 0.0f;
    float y = 0.0f;
    bool inside = false;
};

struct WindowOptions {
    std::string title = "BamboUI";
    int width = 900;
    int height = 600;
    // Mailbox present when the surface offers it: the encoder never stalls
    // behind the display queue, so scrolling stays at the GPU's pace with no
    // judder bunching. Frames are only presented on change, so an idle window
    // costs nothing either way. Set true for strict FIFO pacing.
    bool vsync = false;
    bool native_titlebar = true; // false = frameless window (custom titlebar)
    // Minimum/maximum window size; 0 = no limit in any field (see
    // WindowSizeLimits). Defaults keep the historical 320x200 frameless floor.
    // The initial width/height and programmatic resizes are clamped to these.
    WindowSizeLimits size_limits = WindowSizeLimits::defaults();
    std::string font_path{};     // empty → bundled Inter, then system fallback
    // App identity applied before and after window creation: GLFW WM_CLASS /
    // Wayland app_id hints, desktop file/id hints and multi-scale window icon.
    // Empty app_id falls back to the identity embedded by
    // bamboo_app_metadata(<target> EMBED_RUNTIME_IDENTITY), if any.
    desktop::AppIdentity app{};
};

// Per-frame context handed to the root view and to every component.
class Ui {
public:
    virtual ~Ui() = default;

    virtual Theme& theme() = 0;
    // Every component is reached through here; the core does not name one.
    virtual ComponentRegistry& components() = 0;
    virtual float scale() const = 0;
    virtual float width() const = 0;
    virtual float height() const = 0;
    // Last pointer position in window-space logical pixels. `inside` is false
    // while the pointer is outside the window.
    [[nodiscard]] virtual PointerPosition pointer_position() const { return {}; }
    // Modifier keys held right now as a KeyMod bitmask (useful for pointer
    // gestures such as modifier+click or additive marquee selection). Hosts
    // without live input can leave the empty default.
    [[nodiscard]] virtual int held_modifiers() const { return 0; }
    virtual void request_repaint() = 0;

    // ADVANCED/LEGACY escape hatch for manual paint-only updates. Normal apps
    // do not need it: write a Signal/State value and attach Element::bind_*
    // (the default automatic path classifies paint/layout and damages only
    // the changed rects). Use request_paint() together with set_paint_update()
    // only after profiling a hot path whose layout is static. Hosts without a
    // retained tree fall back to request_repaint().
    virtual void request_paint() { request_repaint(); }

    // ADVANCED/LEGACY escape hatch (prefer Element::bind_style/bind_text/
    // bind_bounds). Registers a callback run before every rendered frame (both
    // rebuild and paint-only frames) after layout; mutate nodes through
    // find(key) to update paint-only state in place inside a fixed box. Do not
    // change layout-affecting fields, text metrics outside constrained boxes,
    // geometry outside a fixed box or the tree structure: use
    // request_repaint()/bindings for that. Rebuilds replace the callback.
    // BAMBOO_PAINT_AUDIT=1 warns about those violations in debug runs.
    virtual void set_paint_update(std::function<void()> /*update*/) {}

    // Re-evaluates every retained Element::bind_* callback on the next frame
    // and repaints/re-lays out according to the automatic classification. Useful
    // for bindings without a Signal/State dependency (or after external state
    // changed). Hosts without retained bindings may ignore it.
    virtual void refresh_bindings() {}

    // ADVANCED helper for the manual set_paint_update() escape hatch: returns
    // the node carrying Element::key() in the current frame, or invalid when
    // absent. Handles stay valid until the next rebuild; resolving by key is
    // O(log keys). Prefer Element::bind_* callbacks, which do not need find().
    [[nodiscard]] virtual Element find(std::string_view /*key*/) { return {}; }

    // Focuses the editable node whose edit key is `key` on the next frame (for
    // example the composer after it sends a message). Hosts without keyboard
    // editing may leave the no-op default.
    virtual void focus_edit(std::string /*key*/) {}

    // Focuses the focusable surface whose key() is key on the next frame
    // (see Element::focusable). For components that act as full apps.
    virtual void request_focus(std::string /*key*/) {}

    // True while the focusable surface named key holds keyboard focus.
    [[nodiscard]] virtual bool surface_focused(std::string_view /*key*/) const { return false; }

    // ── Global keyboard hooks ─────────────────────────────────────────────
    // Application-level shortcuts. Handlers run in registration order in the
    // capture phase, before the focused surface, editable fields and the core
    // editing shortcuts. Returning handled=true consumes the event for every
    // later stage. This is the primitive a host uses to build its own command
    // palette / keymap; BamboUI does not parse combos or persist bindings.
    // Main thread only; handlers may write Ui state like any other callback.
    virtual GlobalKeyHandlerId add_global_key_handler(GlobalKeyHandler /*handler*/) {
        return 0;
    }
    virtual void remove_global_key_handler(GlobalKeyHandlerId /*id*/) {}

    // Focus context for a keymap: key of the focusable surface holding
    // keyboard focus (empty when none) and whether an editable field owns the
    // keyboard. Both are useful to scope bindings (for example, ignore
    // unmodified keys while a text field is focused).
    [[nodiscard]] virtual std::string_view focused_surface_key() const { return {}; }
    [[nodiscard]] virtual bool text_input_focused() const { return false; }

    // True while the caret of the focused editable or focusable surface should
    // be painted. The host toggles it every 500 ms (and on every keystroke).
    // Components that draw their own caret (code editor, terminal) read this
    // instead of running a private timer.
    [[nodiscard]] virtual bool caret_visible() const { return true; }

    // Selected text of the active editable node, or empty when there is no
    // selection. Views use it for actions on the selected word (context menus).
    [[nodiscard]] virtual std::string selected_text() const { return {}; }

    // ── Text clipboard ────────────────────────────────────────────────────
    // Context menus in editors and inputs call these; they are the same
    // actions as Ctrl+X / Ctrl+C / Ctrl+V, so the menu and the keyboard never
    // drift apart. can_* drives the enabled state of the menu rows.
    [[nodiscard]] virtual bool can_cut_text() const { return false; }
    [[nodiscard]] virtual bool can_copy_text() const { return false; }
    [[nodiscard]] virtual bool can_paste_text() const { return false; }
    virtual bool cut_text() { return false; }
    virtual bool copy_text() { return false; }
    virtual bool paste_text() { return false; }
    // Arbitrary text to the system clipboard (e.g. "Copy path" menu rows).
    virtual void set_clipboard_text(const std::string& /*text*/) {}

    // Native open-file dialog (XDG Desktop Portal on Linux). `pattern` is a
    // glob such as "*.sef"; empty means no filter. Nullopt = cancelled/unavailable.
    virtual std::optional<std::string> pick_file(std::string_view /*filter_name*/,
                                                 std::string_view /*pattern*/) {
        return std::nullopt;
    }
    // Current system clipboard text (paste sources). Empty when unavailable.
    [[nodiscard]] virtual std::string get_clipboard_text() const { return {}; }

    // Runs `callback` on the UI thread after `seconds`. Hosts that do not need
    // timers may leave the no-op default; tooltips fall back to immediate show.
    virtual uint64_t schedule_after(float /*seconds*/, std::function<void()> /*callback*/) {
        return 0;
    }
    virtual void cancel_scheduled(uint64_t /*timer_id*/) {}

    // Builds a registered component as a window-space overlay above the root.
    // (x, y) is the top-left in logical pixels. One overlay is active at a time
    // and it is rebuilt with the rest of the frame.
    virtual void show_overlay(std::string component_id, const Props& props, float x,
                              float y) = 0;
    virtual void hide_overlay() = 0;

    // The native window the UI is drawn in (X11 on Linux), so an app can place
    // a child surface of its own inside it. 0 when the host has no such handle.
    [[nodiscard]] virtual unsigned long long x11_window() const { return 0; }
    [[nodiscard]] virtual void* x11_display() const { return nullptr; }

    // ── App identity and window icon ──────────────────────────────────────
    // Replaces the window icon at runtime on the UI thread without changing
    // app_id/WM_CLASS. Returns false when the platform/backend rejects it
    // (for example Wayland without xdg_toplevel_icon_v1, or a non-UI thread).
    virtual bool set_window_icon(const desktop::AppIcon& /*icon*/) { return false; }
    [[nodiscard]] virtual const desktop::AppIcon* window_icon() const { return nullptr; }
    [[nodiscard]] virtual const desktop::AppIdentity* app_identity() const { return nullptr; }
    [[nodiscard]] virtual std::string_view desktop_backend_name() const { return {}; }

    // Window controls (available when the host is a desktop window).
    virtual void window_minimize() {}
    virtual void window_maximize() {}
    virtual void window_restore() {}
    virtual void window_close() {}
    virtual void window_start_drag() {}
    [[nodiscard]] virtual bool window_is_maximized() const { return false; }
    [[nodiscard]] virtual bool window_native_titlebar() const { return true; }

    // Window size and constraints (0 = no limit in any field, see
    // WindowSizeLimits). set_window_size_limits updates both the native window
    // constraints and the host's manual/frameless resize clamp, and shrinks
    // the window immediately when it falls outside the new limits.
    // set_window_size clamps the requested size before applying it.
    virtual void set_window_size_limits(const WindowSizeLimits& /*limits*/) {}
    [[nodiscard]] virtual WindowSizeLimits window_size_limits() const {
        return WindowSizeLimits::unlimited();
    }
    virtual void set_window_size(int /*width*/, int /*height*/) {}

    // Values the window owns instead of the view. A view that keeps its state
    // here keeps it across a hot reload, and every write repaints on its own.
    State& state() { return m_state; }

    // Persisted splitter ratios (key -> ratio).
    [[nodiscard]] virtual std::map<std::string, float, std::less<>> get_splits() const { return {}; }
    virtual void set_splits(const std::map<std::string, float, std::less<>>& ) {}

    // Current vertical scroll offset for a scroll container keyed by `key`.
    // Views use it to virtualize long lists (render only the visible window).
    virtual float scroll_offset(std::string_view key) { return 0.0f; }
    virtual float scroll_offset_x(std::string_view key) { return 0.0f; }
    // Sets a scroll viewport's offset + smooth-scroll target (reveal).
    virtual void set_scroll_offset(std::string_view /*key*/, float /*y*/) {}
    // Horizontal counterpart of set_scroll_offset for two-axis viewports.
    virtual void set_scroll_offset_x(std::string_view /*key*/, float /*x*/) {}
    // Scrolls the nearest scrolling ancestor of the node keyed `key`
    // (Element::key) so the node's top sits `margin` px below the viewport
    // top, with the usual smooth easing. False when no such node or viewport
    // is in the current frame. Used for in-document anchors.
    virtual bool scroll_into_view(std::string_view /*key*/, float /*margin*/ = 0.0f) {
        return false;
    }
    // Highest scroll offset of the viewport identified by scroll_key in the
    // current frame (0 when unknown or when the content fits).
    [[nodiscard]] virtual float scroll_max(std::string_view /*key*/) { return 0.0f; }
    // Requests scrolling that viewport to its bottom on the next layout pass.
    // It is clamped against the real scroll_max, so short content stays at 0.
    virtual void scroll_to_bottom(std::string_view /*key*/) {}

    // The animation runtime. A window opened through App gets a live one; a
    // headless build leaves it inert, so components land on their final values
    // and tests stay deterministic.
    Anim& anim() { return m_anim; }
    [[nodiscard]] const Anim& anim() const { return m_anim; }

    // Host IME service (IBus/XIM/fake backend, preedit/commit/candidates).
    // Null in headless TestUi implementations that do not opt in.
    [[nodiscard]] virtual ime::ImeService* ime() { return nullptr; }
    [[nodiscard]] virtual const ime::ImeService* ime() const { return nullptr; }

private:
    State m_state{};
    Anim m_anim{};
};

class App {
public:
    // Blocks until the window closes. Returns the process exit code.
    static int run(const WindowOptions& options, std::function<Element(Ui&)> build);

    // Same, with the theme the app runs with. A reloadable build may override
    // both after a swap, so an edit to the title, the size or a token in the
    // app's own source is applied to the window that is already open.
    static int run(const WindowOptions& options, const Theme& theme,
                   std::function<Element(Ui&)> build);

    // Installs/removes the per-user XDG desktop integration (applications/
    // <id>.desktop, hicolor icons, metainfo.xml) under $XDG_DATA_HOME.
    // Returns false and fills `error` on failure; inside Flatpak/Snap/AppImage
    // this is a no-op unless forced through bamboo::desktop options.
    static bool install_desktop_integration(const desktop::AppIdentity& identity,
                                            std::string* error = nullptr);
    static bool remove_desktop_integration(std::string_view app_id,
                                           std::string* error = nullptr);
};

} // namespace bamboo
