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
#include <bamboo/anim/CssEvents.hpp>
#include <bamboo/anim/CssTransitions.hpp>
#include <bamboo/ui/cursor.hpp>
#include <bamboo/ui/custom_paint.hpp>
#include <bamboo/ui/style.hpp>
#include <bamboo/ui/text_run.hpp>
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace bamboo {

class SignalBase;

using NodeId = uint32_t;
inline constexpr NodeId kInvalidNode = 0xFFFFFFFFu;

enum class NodeKind : uint8_t { Container, Text };
enum class ImageFit : uint8_t { Stretch, Contain, Cover };

struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    [[nodiscard]] bool contains(float px, float py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};

// Logical-px tolerance used by overflow diagnostics (layout overlay, devtools
// payload and textual inspector) so subpixel rounding is not reported.
inline constexpr float kLayoutOverflowEpsilon = 0.5f;

// True when a child rect extends past its parent rect by more than epsilon.
[[nodiscard]] inline bool rect_overflows_parent(
    const Rect& child, const Rect& parent, float epsilon = kLayoutOverflowEpsilon) {
    return child.x < parent.x - epsilon || child.y < parent.y - epsilon ||
           child.x + child.w > parent.x + parent.w + epsilon ||
           child.y + child.h > parent.y + parent.h + epsilon;
}

// Clickable area of one inline link run, in window coordinates.
struct LinkRegion {
    Rect rect{};
    std::string href{};
    NodeId node = kInvalidNode; // the text node that owns the link
};

// Selection over one text node. Anchor and focus are UTF-8 byte offsets into
// the node text, so the range always lands on whole characters. Editable text
// uses the same range for copy/cut and replaces it while typing.
// A text selection spanning one or more text nodes: anchor and focus are
// (node, byte offset) endpoints; node ids increase along document order,
// so the covered range is every text node between the two endpoints.
struct TextSelection {
    NodeId anchor_node = kInvalidNode;
    uint32_t anchor = 0;
    NodeId focus_node = kInvalidNode;
    uint32_t focus = 0;
    bool active = false;

    [[nodiscard]] bool single_node() const { return anchor_node == focus_node; }
    [[nodiscard]] bool empty() const {
        return anchor_node == focus_node && anchor == focus;
    }
    // Byte offsets within the selected node; only meaningful single_node().
    [[nodiscard]] uint32_t start() const { return anchor < focus ? anchor : focus; }
    [[nodiscard]] uint32_t end() const { return anchor < focus ? focus : anchor; }
};

// Defined in <bamboo/core/dragdrop.hpp>; forward declared here because a node
// stores the callback that receives it.
struct DropEvent;

// Underline is an analytic pattern (wavy/straight/dotted/double) painted as a
// single SDF instance, so a diagnostic spanning a very long line costs the
// same as a short one. Value 4 is reserved for the renderer's shadow-only
// sentinel, hence the explicit 5.
enum class ShapeKind : uint8_t { Rect, Line, Polygon, Circle, Underline = 5 };

// Analytic paint for one shape inscribed in a node's box. The renderer draws it
// as a single SDF instance, so a line at any angle, a triangle or a polygon
// costs exactly what a rounded rect costs and never becomes a stack of quads.
struct ShapePaint {
    ShapeKind kind = ShapeKind::Rect;
    // Degrees, clockwise on screen. Inclination for lines, rotation for
    // polygons and ellipses.
    float angle = 0.0f;
    // Stroke width. A line draws it as its own width; anything else paints it
    // as a ring inside the outline.
    float thickness = 0.0f;
    // Polygon sides; 3 is a triangle. Ignored by the other kinds. For
    // Underline it selects the pattern (0 wavy, 1 straight, 2 dotted,
    // 3 double), matching the public UnderlineStyle enum.
    int sides = 3;
    Color fill = colors::transparent;
    Color stroke = colors::transparent;
    // Freeform outline for kind == Polygon when non-empty: points are in
    // node-box-local logical px (origin at the box top-left), filled as a
    // triangulated polygon whose corners are quadratic-bezier curves of
    // corner_radius (0 = sharp). Stroke is ignored for freeform points.
    std::vector<std::array<float, 2>> points;
    float corner_radius = 0.0f;
};

// One lightweight colored rectangle painted by a node. Coordinates are local
// to the node's own box, so moving/animating the node moves its whole batch.
// A batched node costs one element/layout/snapshot entry and one compact rect
// loop in the renderer (used by dense data visualizations like the minimap).
struct RectPaint {
    Rect rect{};
    Color color{};
};

// Declarative live value attached to a node during build. The host's binding
// engine evaluates it in place on the retained tree whenever one of its
// sources changes (Signal write or State key write). Bounds callbacks receive
// the node's current box and its parent's box, which is what progress fills and
// bars inside a fixed container need to update without a layout pass.
enum class BindingKind : uint8_t { Style, Text, Bounds };

struct BindingSpec {
    BindingKind kind = BindingKind::Style;
    std::function<void(Style&)> apply_style{};
    std::function<std::string()> eval_text{};
    std::function<Rect(const Rect& current, const Rect& parent)> eval_bounds{};
    std::vector<const SignalBase*> signals{};
    std::vector<std::string> state_keys{};
};

struct PendingBinding {
    NodeId node = kInvalidNode;
    BindingSpec spec{};
};

// Paint fields a CSS schema v2 layer can overwrite. Captured once when a
// node first takes CSS motion and restored before every sample so replace,
// add/accumulate and fill-none see the built style as their underlying value.
struct CssBasePaint {
    bool valid = false;
    float opacity = 1.0f;
    Color bg{};
    Color text_color{};
    Color border_color{};
    Radius4 radius{};
    ShadowStack shadows{};
    EffectKind effect_kind = EffectKind::None;
    float effect_blur = 0.0f;
    float anim_offset_x = 0.0f;
    float anim_offset_y = 0.0f;
    float anim_scale = 1.0f;
    float anim_scale_x = 1.0f;
    float anim_scale_y = 1.0f;
    float anim_translate_pct_x = 0.0f;
    float anim_translate_pct_y = 0.0f;
    float anim_rotate_deg = 0.0f;
    float anim_skew_x_deg = 0.0f;
    float anim_skew_y_deg = 0.0f;
    float anim_translate_z = 0.0f;
    float anim_scale_z = 1.0f;
    float anim_rotate_x_deg = 0.0f;
    float anim_rotate_y_deg = 0.0f;
    float anim_perspective_px = 0.0f;
    Gradient gradient{};
    FilterList filter{};
    FilterList backdrop_filter{};
    ClipPath clip_path{};
    Mat4 transform_matrix{};
    bool transform_matrix_valid = false;
};

// Layout fields a CSS schema v2 layer may overwrite, captured beside
// CssBasePaint. auto_w/auto_h hold the node's measured intrinsic size so
// "auto" width/height keyframes interpolate px->px deterministically.
struct CssBaseLayout {
    bool valid = false;
    Length width{};
    Length height{};
    Length min_w{};
    Length min_h{};
    Length max_w{};
    Length max_h{};
    Length flex_basis{};
    Edges padding{};
    Edges margin{};
    float top = kAuto;
    float right = kAuto;
    float bottom = kAuto;
    float left = kAuto;
    float gap = 0.0f;
    float row_gap = -1.0f;
    float column_gap = -1.0f;
    float grow = 0.0f;
    float shrink = 1.0f;
    float font_size = 0.0f;
    float border_width = 0.0f;
    float auto_w = 0.0f;
    float auto_h = 0.0f;
    // Base layout box; relayout_animated_node derives the animated box from it.
    Rect base_rect{};
};

// Opt-in CSS transition state for a node with Element::transition(css) and a
// hover style. Owned by the host and advanced per frame without a rebuild.
struct CssHoverTransition {
    Style from{};
    Style to{};
    Style current{};
    double start = 0.0;
    double duration_ms = 0.0;
    bool active = false;
};

// Running FLIP animation state, owned by FlipTracker/Node (defined in Flip.hpp).
struct FlipRun;

// Optional per-node IME data, heap-allocated only for nodes touched by IME
// (preedit overlay or focusable-surface hooks). Keeping it out of Node's
// inline footprint preserves the retained-scene node size budget; recycled
// nodes retain the allocation so steady-state frames do not allocate.
struct NodeImeState {
    std::string preedit_text{};
    uint32_t preedit_cursor = 0; // UTF-8 byte offset inside preedit_text
    bool preedit_has_selection = false;
    uint32_t preedit_selection_start = 0;
    uint32_t preedit_selection_end = 0;
    bool preedit_visible = false;
    bool preedit_underline = false;
    std::function<void(std::string_view)> on_commit{};
    std::function<bool(int offset_chars, int n_chars)> on_delete_surrounding{};
    std::function<void()> on_reset{};
    std::function<bool(float& x, float& y, float& w, float& h)> on_cursor_rect{};
    std::function<bool(std::string& text, uint32_t& cursor, uint32_t& anchor)>
        on_surrounding_text{};
};

// Lazily allocated drag/double-click hooks so nodes that do not use them keep
// the inline Node footprint small (perf budget test).
struct NodeDragHooks {
    std::function<void(float)> on_drag_begin{};
    std::function<void(float)> on_drag_end{};
    std::function<void()> on_double_click{};
};

struct Node {
    NodeKind kind = NodeKind::Container;
    Style style{};
    std::string text{};
    // Rasterized by the renderer through the glyph atlas. Empty for normal
    // text/container nodes; a container may carry one icon.
    std::string icon_svg{};
    // The icon SVG's two FNV-1a hashes, computed once when it is set: the
    // renderer used to hash the string for every icon on every frame.
    uint64_t icon_hash_a = 0;
    uint64_t icon_hash_b = 0;
    // Analytic shape painted inside this node's box. Both colors invisible
    // means "no shape", so ordinary containers pay nothing for it.
    ShapePaint shape_paint{};
    // Lightweight colored rectangles painted in this node's local box.
    std::vector<RectPaint> paint_rects{};
    // Raster image source. Empty for normal nodes; image components use this.
    std::string image_path{};
    // Optional GPU custom surface (shader surface, Canvas2D, Scene3D). Null
    // for ordinary nodes: zero cost on the paint path.
    std::shared_ptr<const CustomPaintSource> custom_paint{};
    // Host-owned dynamic RGBA8 buffer (video frames, live previews). When set
    // it wins over image_path; the renderer keeps one persistent texture per
    // image_key and re-uploads only when image_generation changes.
    std::shared_ptr<const std::vector<uint8_t>> image_rgba{};
    int image_rgba_width = 0;
    int image_rgba_height = 0;
    uint64_t image_generation = 0;
    std::string image_key{};
    ImageFit image_fit = ImageFit::Stretch;
    // Optional tint for icon_svg. Untinted icons keep every color from the SVG.
    Color icon_tint = colors::white;
    bool icon_tinted = false;
    // Rich text produced by a component. Empty means "use text as one run".
    std::vector<TextRun> runs{};
    std::vector<LinkRegion> links{};
    // Host chrome (the element inspector's highlight), not app content: hit
    // testing, picking and the published snapshot all skip these nodes.
    bool inspector_chrome = false;
    // Component that built this node, empty for hand-built elements.
    std::string component{};
    std::string key{};
    // Stable identity for scroll offsets. Empty means the host derives a path.
    std::string scroll_key{};
    // When true, the host treats this scroll viewport as virtualized: wheel
    // events rebuild instead of reflowing, so a view can render only the
    // visible window of a long list.
    bool virtualized = false;
    // Row height used by the virtualized view to decide when the visible
    // window must shift. 0 disables boundary tracking (always reflow).
    float virtual_row_height = 0.0f;
    // Rows beyond the built offset the host tolerates before rebuilding
    // the window (the component's real overscan). Default 12.
    float virtual_overscan_rows = 12.0f;
    // Stable identity for user-resized dimensions.
    std::string resize_key{};
    bool editable = false;
    // When true, an editable node mirrors its freshly built text into the
    // host edit buffer while unfocused. Components whose field reflects
    // external state (a colour picker's hex input) set this so presets,
    // sliders and prop changes show up without changing the edit key (which
    // would drop focus mid-typing).
    bool edit_mirror_text = false;
    // When true, the text selection highlight is drawn with rounded
    // (bezier-like) corners instead of a sharp rectangle.
    bool selection_bezier = false;
    bool draggable = false;
    // Draggable controls can consume the local y instead of x (vertical sliders).
    bool drag_vertical = false;
    // ── drag & drop ─────────────────────────────────────────────────────────
    // The node can be picked up. `drag_key` is the payload identity a target
    // receives; nodes sharing a non-empty `drag_group` travel together, so
    // grabbing one member moves the whole group. Independent of drop_target:
    // a node can be dragged onto another and accept drops itself.
    bool drag_item = false;
    std::string drag_key{};
    std::string drag_group{};
    // Axis a picked-up node travels along. A tab pill uses Horizontal so the
    // paint offset keeps its grabbed point under the cursor while it slides.
    DragAxis drag_axis = DragAxis::Free;
    // The nearest ancestor with this flag is the box a one-axis drag is
    // clamped to, so the pill never leaves its strip lane.
    bool drag_bounds = false;
    // Pointer hit testing ignores this node and its subtree when looking for
    // a drag source/draggable surface: controls inside a draggable surface
    // (titlebar buttons, selectors) keep working instead of starting the
    // ancestor's drag. Normal clicks/hover are untouched.
    bool ignore_drag = false;
    // The node accepts items dropped on it. `drop_accept` is "*" for anything
    // or a comma separated list of item keys and group names; `key` names the
    // target inside DropEvent::target.
    bool drop_target = false;
    std::string drop_accept{};
    // Multiline fields accept newlines and use vertical caret navigation.
    bool multiline = false;
    // A resizable node owns a normal box whose dimensions the host persists.
    bool resizable = false;
    // The grip is a child node: dragging it resizes its nearest resizable parent.
    bool resize_grip = false;
    float resize_min_w = 80.0f;
    float resize_min_h = 44.0f;
    // A splitter is a bar placed between two flow siblings. Dragging it shares
    // the main-axis space of those siblings while leaving the bar itself fixed.
    bool splitter = false;
    FlexDirection split_axis = FlexDirection::Row;
    float split_ratio = 0.5f;
    float split_min_a = 40.0f;
    float split_min_b = 40.0f;
    float split_radius = 12.0f;
    // When true, the splitter forces its two neighbours into a matched
    // borderless/rounded/clip pane style. Hairline/border-only separators
    // leave neighbours alone.
    bool split_style_panels = true;
    std::string split_key{};
    bool text_placeholder = false;
    // Text selection (and the I-beam) is opt-out: labels that act as chrome
    // keep it off so pressing them never starts a selection.
    bool text_selectable = true;
    // Pointer cursor control for this subtree (see bamboo/ui/cursor.hpp):
    // a forced shape (the nearest ancestor that sets one wins) and shapes it
    // never shows (accumulated up the ancestor chain).
    Cursor cursor = Cursor::Auto;
    CursorSet cursor_disabled{};
    // Element::ignore_pointer: layouts/paints but hit testing skips this node.
    // Children are still tested unless they also opt out (toast stacks use
    // this so their empty gaps never eat clicks meant for the app behind).
    bool pointer_events_none = false;
    bool focused = false;
    uint32_t caret = 0; // UTF-8 byte offset into text
    // IME state (host/service managed). Editable nodes render preedit inline
    // using Theme::ime_preedit* tokens; ime_enabled is set per field by
    // components (input/multilineinput/code_editor/terminal) and user API.
    // The heavier preedit text/hooks live in the optional ime_state box.
    bool ime_enabled = true;
    std::unique_ptr<NodeImeState> ime_state{};
    std::vector<NodeId> children{};
    NodeId parent = kInvalidNode;
    Rect rect{};
    std::function<void()> on_click{};
    // Raw wheel over this subtree (nearest ancestor first): dx, dy. Returning
    // true consumes it; false falls through to the normal scroll containers.
    // Terminal mouse reporting and scrollback need the raw deltas.
    std::function<bool(float, float)> on_wheel{};
    // Runs after every layout with this node's final box. Components that size
    // themselves from their rendered area (a terminal grid) use it to resize
    // when their container moves or the window changes. Must not rebuild the
    // tree; request_repaint() from here schedules the next frame.
    std::function<void(Rect)> on_layout{};
    // Inline link clicks in this subtree (nearest ancestor first). Returning
    // true handles the link; false lets it fall through to the system opener.
    std::function<bool(std::string_view href)> on_link{};
    // Local position of a right-button press, so a context menu can open where
    // the pointer is instead of at a fixed corner of its target.
    std::function<void(float, float)> on_right_click{};
    // Runs on a pointer press that lands outside this node's subtree, which is
    // how an open menu or popover dismisses itself. The press is not consumed:
    // it still reaches whatever sits under the pointer.
    std::function<void()> on_click_outside{};
    // Scroll offset changed in place (smooth wheel glide, scrollbar thumb
    // drag) after the viewport updated its offset/scrollbar rects. Receives
    // y, x, max_y, max_x offsets. Components that follow a viewport (an
    // minimap) update their existing nodes in place instead of forcing a
    // full tree rebuild during scrolling. Invoked in place (no std::function
    // copy): handlers must only adjust existing nodes/state, never rebuild
    // the frame or create nodes.
    std::function<void(float, float, float, float)> on_scroll{};
    // Local normalized x, or y for drag_vertical nodes, while the pointer is
    // dragged over this node. Sliders use it; other controls can ignore it.
    std::function<void(float)> on_drag{};
    // Drag-surface lifecycle around on_drag (begin on press, end on release)
    // and double-click handlers. Heap-allocated only when used.
    std::unique_ptr<NodeDragHooks> drag_hooks{};
    // Two-axis drag surface: local normalized (x, y) from the top-left. The
    // colour picker's saturation square and any 2D pad use it.
    std::function<void(float, float)> on_drag_xy{};
    // Drag & drop callbacks. `on_drag_start` runs on the press that picks the
    // item up; `on_drop` runs on release, after the target accepted the payload
    // and always before the next build, so it may rewrite state directly.
    std::function<void()> on_drag_start{};
    std::function<void(const DropEvent&)> on_drop{};
    // Full UTF-8 value after an editable text buffer changes. The host calls
    // this before the next build so app state can drive filtering or validation.
    std::function<void(const std::string&)> on_text_change{};
    // Enter pressed while this node (or a descendant) has keyboard focus.
    std::function<void()> on_enter{};
    // Escape pressed while this node (or a descendant) has keyboard focus:
    // the host offers it here instead of closing the window.
    std::function<void()> on_escape{};
    // Focusable custom surface: a component acting as a full app (code
    // editor, terminal, canvas) that owns its buffer and selection. Keyboard
    // and character events are offered to on_key/on_char walking up from the
    // focused surface before any text-edit handling; returning true consumes
    // the event. Key/mods are GLFW values (GLFW_KEY_*, GLFW_MOD_*).
    bool focusable = false;
    std::function<bool(int key, int action, int mods)> on_key{};
    std::function<bool(unsigned int codepoint)> on_char{};
    // Pointer events for a focused surface, in local pixels from this node's
    // top-left. Down is offered on press (walking up from the surface);
    // move/up follow until release, like a pointer capture.
    std::function<void(float, float)> on_pointer_down{};
    std::function<void(float, float)> on_pointer_move{};
    std::function<void(float, float)> on_pointer_up{};
    // Raw non-left pointer buttons (right, middle, extra) on any subtree hit
    // by the press. Returning true consumes the event before core handling
    // (autoscroll, context menu, etc.). Receives GLFW button/action/mod values
    // plus local x, y from the node's top-left.
    std::function<bool(int button, int action, int mods, float x, float y)> on_pointer_button{};
    std::function<void()> on_hover_enter{};
    std::function<void()> on_hover_leave{};
    std::function<void(float, float)> on_hover_move{};
    // Bitmask of core::Shortcut values disabled for this node. Global policy is
    // handled by bamboo::shortcuts.
    uint32_t disabled_shortcuts = 0;
    // Hover is resolved against the laid-out frame and only repaints; the
    // component supplies the alternate style while it builds the node.
    bool hovered = false;
    bool has_hover_style = false;
    // Allocated on first use; valid only while has_hover_style is set. A
    // recycled slot keeps the box so rebuilding a hoverable node never
    // allocates again.
    std::unique_ptr<Style> hover_style{};
    // Animated hover, owned by the host: the renderer blends `style` and
    // `hover_style` by `hover_mix`, which the app advances with the component's
    // hover clip. Paint only — layout and hit-testing never see it.
    std::string hover_clip{};
    float hover_mix = 0.0f;
    float hover_from = 0.0f;
    float hover_to = 0.0f;
    double hover_start = 0.0;
    // Opt-in CSS transitions: declaration text + parsed list, and the running
    // per-property hover blend (null unless the node opted in).
    std::string transition_css{};
    std::shared_ptr<const anim::TransitionList> transitions{};
    std::shared_ptr<CssHoverTransition> hover_transition{};
    // Base layout capture for schema v2 CSS keyframe layers. Paint captures
    // live in the host's sparse side map keyed by node id, so nodes without
    // CSS motion keep the smaller Node footprint.
    CssBaseLayout css_layout_base{};

    // Paint-only action motion (the lift): the helper stores the runtime key
    // and the core samples it every frame, so the node never rebuilds to move.
    std::string motion_clip{};
    std::string motion_key{};
    bool motion_on_hover = false;
    // Second motion slot used for press feedback on the same node.
    std::string motion_press_clip{};
    std::string motion_press_key{};
    bool motion_on_press = false;
    // Third motion slot: click/toggle feedback (pulse or target toggle).
    std::string motion_click_clip{};
    std::string motion_click_key{};
    bool motion_on_click = false;
    bool motion_click_toggle = false;
    // Secondary general slot (enter/loop alongside a hover or another loop).
    std::string motion_alt_clip{};
    std::string motion_alt_key{};

    // FLIP / layout transition opt-in (Element::layout_transition).
    std::string layout_transition_key{};
    double layout_transition_duration_ms = 300.0;
    anim::TimingFunction layout_transition_timing = anim::TimingFunction::ease();
    std::shared_ptr<FlipRun> flip_run{};
    // General CSS transition state lives in the host runtime; the callback is
    // shared by animation and transition lifecycle events.
    std::function<void(const anim::CssEvent&)> animation_event_cb{};
    anim::CssEventTracker motion_event_trackers[4]{};
    // True when any motion slot was attached with a CSS clip that touches
    // layout, so the host can skip the layout-animation path entirely when
    // no node opted in.
    bool motion_layout_hint = false;

    // Resolved during layout (inheritance from ancestors).
    uint32_t font = 0;
    float resolved_font_size = 0.0f;
    Color resolved_text_color{};
    float measured_text_w = 0.0f;
    float measured_text_h = 0.0f;
    // The available size this node was last measured at. Flex measurement
    // walks a subtree many times per frame at the same widths (the wrap and
    // row paths each re-measure children), so the second visit is a no-op.
    bool measure_valid = false;
    float measure_avail_w = -1.0f;
    float measure_avail_h = -1.0f;
    // How many times this node was measured in the frame (profiling aid).
    uint32_t measure_calls = 0;
    // Marks this subtree as dirty for layout::relayout_dirty(): only marked
    // subtrees inside a definite-size ancestor are measured/arranged again.
    bool layout_dirty = false;

    // Vertical scroll state resolved by layout. offset is a content-space
    // position in logical pixels, not a normalized fraction.
    float scroll_offset = 0.0f;
    float scroll_max = 0.0f;
    float scroll_content_h = 0.0f;
    // Smooth scrolling: a wheel gesture moves these targets and the host eases
    // scroll_offset toward them every frame by shifting already-laid-out rects.
    // Layout is never re-run for a scroll.
    float scroll_target = 0.0f;
    bool scroll_animating = false;
    bool scrollbar_visible = false;
    bool scrollbar_hovered = false;
    bool scroll_container_hovered = false;
    Rect scrollbar_track{};
    Rect scrollbar_thumb{};

    // Horizontal scroll state for column viewports that opt into it. offset_x
    // is a content-space position on the cross axis, measured in pixels.
    float scroll_offset_x = 0.0f;
    float scroll_max_x = 0.0f;
    float scroll_content_w = 0.0f;
    float scroll_target_x = 0.0f;
    bool scroll_animating_x = false;
    bool scrollbar_x_visible = false;
    bool scrollbar_x_hovered = false;
    Rect scrollbar_x_track{};
    Rect scrollbar_x_thumb{};

    // Intrinsic (shrink-to-fit) box computed by the measure pass.
    float intrinsic_w = 0.0f;
    float intrinsic_h = 0.0f;
    int text_lines = 0;
    // Local geometry of the last wrapped text line (relative to the text
    // node box) so overlays like the streaming caret sit after the last glyph
    // without participating in text layout or wrapping.
    float text_last_line_x = 0.0f;
    float text_last_line_y = 0.0f;
    float text_last_line_w = 0.0f;
    float text_last_line_h = 0.0f;
    // Text layout memo for the arrange pass: a reflow (scroll, sibling
    // resize) at the same width and generation reuses it and only shifts the
    // link boxes, instead of re-breaking and re-placing every line.
    // True when arrange assigned this node's height from its container
    // (grow, stretch or an explicit size) instead of its own content. A
    // percentage height inside it is then meaningful even if its style says
    // auto.
    bool height_filled = false;
    bool text_layout_valid = false;
    uint32_t text_layout_gen = 0;
    float text_layout_w = -1.0f;
    float text_layout_rect_x = 0.0f;
    float text_layout_rect_y = 0.0f;
    // Distance from this node's top to its first text baseline, resolved by
    // arrange. Align::Baseline lines items up on it; containers inherit the
    // baseline of their first in-flow child.
    float baseline = 0.0f;
};

// How the frame currently held in the Frame was produced. This is diagnostic
// state (shown by devtools/inspector and BAMBOO_DAMAGE_DEBUG), not an input to
// rendering; hosts update it as they classify each update.
enum class UpdateMode : uint8_t {
    None,
    Global,          // rebuild with full layout (viewport/font/theme/layout full)
    Structural,      // rebuild that changed nodes/keys/order
    LayoutIncremental, // retained fixed-box relayout, no full build
    PaintBindings,   // default retained paint path (bindings or paint-only frame)
    Manual,          // legacy Ui::set_paint_update paint-only callback
};

[[nodiscard]] inline constexpr const char* update_mode_name(UpdateMode mode) {
    switch (mode) {
        case UpdateMode::Global: return "global";
        case UpdateMode::Structural: return "structural";
        case UpdateMode::LayoutIncremental: return "layout-incremental";
        case UpdateMode::PaintBindings: return "paint(bindings)";
        case UpdateMode::Manual: return "manual";
        case UpdateMode::None: break;
    }
    return "none";
}

// Per-frame element storage. Nodes are recycled between frames: capacity is
// retained, so steady-state frames do not allocate.
inline NodeImeState& ensure_node_ime(Node& node) {
    if (!node.ime_state) node.ime_state = std::make_unique<NodeImeState>();
    return *node.ime_state;
}

inline const NodeImeState* node_ime(const Node& node) { return node.ime_state.get(); }

class Frame {
public:
    void begin(float width, float height, uint32_t generation);

    // Drops the whole pool, callbacks included. Used before a reloadable module
    // is unloaded: a std::function that points into dead code must not exist
    // afterwards, and begin() alone keeps the previous nodes alive.
    void reset();

    NodeId create(NodeKind kind, std::string_view text = {});
    void append(NodeId parent, NodeId child);

    Node& node(NodeId id) { return m_nodes[id]; }
    const Node& node(NodeId id) const { return m_nodes[id]; }

    [[nodiscard]] NodeId root() const { return m_root; }
    [[nodiscard]] Rect viewport() const { return m_viewport; }
    [[nodiscard]] TextSelection& selection() { return m_selection; }
    [[nodiscard]] const TextSelection& selection() const { return m_selection; }
    void set_caret_visible(bool visible) { m_caret_visible = visible; }
    [[nodiscard]] bool caret_visible() const { return m_caret_visible; }

    // Pointer in logical window px, as the host last saw it. Paint-only
    // consumers (effects that lean their light towards the cursor) read it;
    // layout and hit-testing keep their own event-time positions.
    struct Pointer {
        float x = 0.0f;
        float y = 0.0f;
        bool inside = false;
    };
    void set_pointer(float x, float y, bool inside) { m_pointer = Pointer{x, y, inside}; }
    [[nodiscard]] const Pointer& pointer() const { return m_pointer; }
    // Bindings registered by Element::bind_*() during the current build. The
    // host consumes them after the tree is built and keeps them alongside the
    // retained scene until the next rebuild.
    void add_binding(NodeId node, BindingSpec spec) {
        m_pending_bindings.push_back(PendingBinding{node, std::move(spec)});
    }
    [[nodiscard]] const std::vector<PendingBinding>& pending_bindings() const {
        return m_pending_bindings;
    }
    void clear_pending_bindings() { m_pending_bindings.clear(); }

    [[nodiscard]] size_t node_count() const { return m_next; }
    [[nodiscard]] uint32_t generation() const { return m_generation; }
    // Bumped by every layout pass. Caches keyed on geometry (the hit-test
    // bounds index) use it to notice that rects moved without a new frame.
    [[nodiscard]] uint32_t layout_epoch() const { return m_layout_epoch; }

    // Build-time hints for optional host subsystems (zero-cost skip when no
    // node opted into CSS layout animation or FLIP).
    void note_layout_motion() { m_layout_motion_nodes++; }
    [[nodiscard]] bool has_layout_motion() const { return m_layout_motion_nodes > 0; }
    void note_layout_transition() { m_layout_transition_nodes++; }
    [[nodiscard]] bool has_layout_transition() const { return m_layout_transition_nodes > 0; }
    void bump_layout_epoch() { ++m_layout_epoch; }
    // Tree generation the measure cache was filled from. A reflow keeps it,
    // a rebuild invalidates it.
    [[nodiscard]] uint32_t measured_generation() const { return m_measured_generation; }
    void set_measured_generation(uint32_t generation) { m_measured_generation = generation; }
    [[nodiscard]] uint32_t measured_node_count() const { return m_measured_node_count; }
    void set_measured_node_count(uint32_t count) { m_measured_node_count = count; }

    // Diagnostic classification of the update that produced this frame.
    [[nodiscard]] UpdateMode update_mode() const { return m_update_mode; }
    void set_update_mode(UpdateMode mode) { m_update_mode = mode; }

private:
    std::vector<Node> m_nodes;
    size_t m_next = 0;
    size_t m_prev_count = 0; // nodes used last frame, for shrink-to-fit checks
    NodeId m_root = kInvalidNode;
    Rect m_viewport{};
    TextSelection m_selection{};
    bool m_caret_visible = true;
    Pointer m_pointer{};
    uint32_t m_generation = 0;
    uint32_t m_layout_epoch = 0;
    uint32_t m_measured_generation = 0xFFFFFFFFu;
    uint32_t m_measured_node_count = 0xFFFFFFFFu;
    uint32_t m_layout_motion_nodes = 0;
    uint32_t m_layout_transition_nodes = 0;
    UpdateMode m_update_mode = UpdateMode::None;
    std::vector<PendingBinding> m_pending_bindings{};
};

namespace detail {
Frame& frame();
Frame* current_frame();
void set_frame(Frame* f);
} // namespace detail

} // namespace bamboo
