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

#include <bamboo/core/frame.hpp>
#include <cassert>

namespace bamboo {

namespace {
thread_local Frame* g_frame = nullptr;
}

void Frame::begin(float width, float height, uint32_t generation) {
    // Capacity is retained on purpose so steady-state frames do not allocate,
    // but a one-off peak (a huge list, a search popup) should not pin its
    // memory forever. Shrink when usage collapses to a quarter of the pool.
    const size_t pool = m_nodes.size();
    if (pool >= 4096 && m_prev_count * 4 < pool) {
        m_nodes.resize(m_prev_count + 64);
        m_nodes.shrink_to_fit();
    }
    // A first frame grows one Node at a time through emplace_back; reserving a
    // sensible floor avoids a chain of reallocations (Node is a large struct).
    if (m_nodes.empty()) m_nodes.reserve(512);
    m_prev_count = m_next;
    m_next = 0;
    m_generation = generation;
    m_viewport = Rect{0.0f, 0.0f, width, height};
    m_root = create(NodeKind::Container);
    m_update_mode = UpdateMode::None;
    m_pending_bindings.clear();
    m_layout_motion_nodes = 0;
    m_layout_transition_nodes = 0;
}

void Frame::reset() {
    m_pending_bindings.clear();
    m_nodes.clear();
    m_nodes.shrink_to_fit();
    m_next = 0;
    m_prev_count = 0;
    m_root = kInvalidNode;
    m_selection = TextSelection{};
    m_update_mode = UpdateMode::None;
}

NodeId Frame::create(NodeKind kind, std::string_view text) {
    const NodeId id = NodeId(m_next++);
    if (id >= m_nodes.size()) {
        m_nodes.emplace_back();
    }
    Node& n = m_nodes[id];
    n.kind = kind;
    n.style = Style{};
    n.text.assign(text);
    n.icon_svg.clear();
    n.image_path.clear();
    // A recycled slot must not inherit the previous tenant's raster image:
    // its owner cleared image_path, but the dynamic buffer kept rendering.
    n.image_rgba.reset();
    n.custom_paint.reset();
    n.image_rgba_width = 0;
    n.image_rgba_height = 0;
    n.image_generation = 0;
    n.image_key.clear();
    n.image_fit = ImageFit::Stretch;
    n.icon_tint = colors::white;
    n.icon_tinted = false;
    n.runs.clear();
    n.links.clear();
    n.component.clear();
    n.hover_clip.clear();
    n.hover_mix = 0.0f;
    n.hover_from = 0.0f;
    n.hover_to = 0.0f;
    n.hover_start = 0.0;
    n.transition_css.clear();
    n.transitions.reset();
    n.hover_transition.reset();
    n.css_layout_base = CssBaseLayout{};
    n.motion_clip.clear();
    n.motion_key.clear();
    n.motion_on_hover = false;
    n.motion_press_clip.clear();
    n.motion_press_key.clear();
    n.motion_on_press = false;
    n.motion_click_clip.clear();
    n.motion_click_key.clear();
    n.motion_on_click = false;
    n.motion_click_toggle = false;
    n.motion_alt_clip.clear();
    n.motion_alt_key.clear();
    n.layout_transition_key.clear();
    n.layout_transition_duration_ms = 300.0;
    n.layout_transition_timing = anim::TimingFunction::ease();
    n.flip_run.reset();
    n.animation_event_cb = nullptr;
    n.motion_layout_hint = false;
    for (auto& tracker : n.motion_event_trackers) tracker = anim::CssEventTracker{};
    n.key.clear();
    n.scroll_key.clear();
    n.resize_key.clear();
    n.editable = false;
    n.edit_mirror_text = false;
    n.ime_enabled = true;
    if (n.ime_state) {
        NodeImeState& ims = *n.ime_state;
        ims.preedit_text.clear();
        ims.preedit_cursor = 0;
        ims.preedit_has_selection = false;
        ims.preedit_selection_start = 0;
        ims.preedit_selection_end = 0;
        ims.preedit_visible = false;
        ims.preedit_underline = false;
        ims.on_commit = {};
        ims.on_delete_surrounding = {};
        ims.on_reset = {};
        ims.on_cursor_rect = {};
        ims.on_surrounding_text = {};
    }
    n.draggable = false;
    n.drag_vertical = false;
    n.drag_item = false;
    n.drag_key.clear();
    n.drag_group.clear();
    n.drag_axis = DragAxis::Free;
    n.drag_bounds = false;
    n.drop_target = false;
    n.drop_accept.clear();
    n.multiline = false;
    n.resizable = false;
    n.resize_grip = false;
    n.resize_min_w = 80.0f;
    n.resize_min_h = 44.0f;
    n.splitter = false;
    n.split_axis = FlexDirection::Row;
    n.split_ratio = 0.5f;
    n.split_min_a = 40.0f;
    n.split_min_b = 40.0f;
    n.split_radius = 12.0f;
    n.split_style_panels = true;
    n.split_key.clear();
    n.disabled_shortcuts = 0;
    n.text_placeholder = false;
    n.text_selectable = true;
    // Pointer/cursor policy is per-node like every other interaction flag: a
    // recycled pool slot must never inherit a previous tenant's forced cursor
    // (Hand over a whole panel), disabled shapes, pointer-events opt-out (dead
    // clicks) or drag opt-out.
    n.cursor = Cursor::Auto;
    n.cursor_disabled = CursorSet{};
    n.pointer_events_none = false;
    n.ignore_drag = false;
    n.focused = false;
    n.caret = 0;
    n.children.clear();
    n.parent = kInvalidNode;
    n.rect = Rect{};
    n.on_click = nullptr;
    n.on_wheel = nullptr;
    n.on_layout = nullptr;
    n.on_scroll = nullptr;
    n.on_link = nullptr;
    n.on_right_click = nullptr;
    n.on_click_outside = nullptr;
    n.on_drag = nullptr;
    n.drag_hooks.reset();
    n.on_drag_xy = nullptr;
    n.on_drag_start = nullptr;
    n.on_drop = nullptr;
    n.on_text_change = nullptr;
    n.on_enter = nullptr;
    n.on_escape = nullptr;
    n.on_key = nullptr;
    n.on_char = nullptr;
    n.on_pointer_down = nullptr;
    n.on_pointer_move = nullptr;
    n.on_pointer_up = nullptr;
    n.on_pointer_button = nullptr;
    n.on_hover_enter = nullptr;
    n.on_hover_move = nullptr;
    n.on_hover_leave = nullptr;
    n.hovered = false;
    n.has_hover_style = false;
    n.font = 0;
    n.resolved_font_size = 0.0f;
    n.resolved_text_color = Color{};
    n.measured_text_w = 0.0f;
    n.measured_text_h = 0.0f;
    n.measure_valid = false;
    n.measure_avail_w = -1.0f;
    n.measure_avail_h = -1.0f;
    n.measure_calls = 0;
    n.layout_dirty = false;
    n.height_filled = false;
    n.text_layout_valid = false;
    n.text_layout_gen = 0;
    n.text_layout_w = -1.0f;
    n.text_layout_rect_x = 0.0f;
    n.text_layout_rect_y = 0.0f;
    n.icon_hash_a = 0;
    n.icon_hash_b = 0;
    n.paint_rects.clear();
    n.scroll_offset = 0.0f;
    n.scroll_max = 0.0f;
    n.scroll_content_h = 0.0f;
    n.scroll_target = 0.0f;
    n.scroll_animating = false;
    n.scrollbar_visible = false;
    n.scrollbar_hovered = false;
    n.scroll_container_hovered = false;
    n.scrollbar_track = Rect{};
    n.scrollbar_thumb = Rect{};
    n.scroll_offset_x = 0.0f;
    n.scroll_max_x = 0.0f;
    n.scroll_content_w = 0.0f;
    n.scroll_target_x = 0.0f;
    n.scroll_animating_x = false;
    n.scrollbar_x_visible = false;
    n.scrollbar_x_hovered = false;
    n.scrollbar_x_track = Rect{};
    n.scrollbar_x_thumb = Rect{};
    n.intrinsic_w = 0.0f;
    n.intrinsic_h = 0.0f;
    n.text_lines = 0;
    n.text_last_line_x = 0.0f;
    n.text_last_line_y = 0.0f;
    n.text_last_line_w = 0.0f;
    n.text_last_line_h = 0.0f;
    // Paint/identity state must not leak from the previous tenant of this
    // pool slot: a reused slot otherwise keeps painting the old node's
    // shape (e.g. a removed selection overlay's polygon landing on the
    // next div created in its place).
    n.shape_paint = ShapePaint{};
    n.selection_bezier = false;
    n.inspector_chrome = false;
    n.virtualized = false;
    n.virtual_row_height = 0.0f;
    n.virtual_overscan_rows = 12.0f;
    n.focusable = false;
    n.baseline = 0.0f;
    return id;
}

void Frame::append(NodeId parent, NodeId child) {
    assert(parent < m_nodes.size() && child < m_nodes.size());
    if (parent >= m_nodes.size() || child >= m_nodes.size()) {
        // A component rebuilt the frame mid-tree (hot reload does this). Keep
        // the pool large enough that the append can never write past the end.
        m_nodes.resize(std::max<std::size_t>(m_nodes.size(),
                                             std::size_t(std::max(parent, child)) + 1));
    }
    Node& p = m_nodes[parent];
    p.children.push_back(child);
    m_nodes[child].parent = parent;
}

namespace detail {

Frame& frame() {
    assert(g_frame != nullptr && "bamboo::detail::frame() used outside App::run()");
    return *g_frame;
}

Frame* current_frame() { return g_frame; }

void set_frame(Frame* f) { g_frame = f; }

} // namespace detail

} // namespace bamboo
