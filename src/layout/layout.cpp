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

#include "layout.hpp"

#include <bamboo/ui/theme.hpp>

#include "../text/text_internal.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <new>
#include <vector>

namespace bamboo::layout {

namespace {

float resolve_length(Length length, float base, float fallback) {
    switch (length.unit) {
        case Length::Unit::Px: return length.value;
        case Length::Unit::Percent: return base * (length.value / 100.0f);
        case Length::Unit::Fit:
        case Length::Unit::Auto:
        default: return fallback;
    }
}

// ── Per-pass scratch (P2.1) ────────────────────────────────────────────────
// Chunked bump arena reused across layout passes (thread_local; reset at the
// start of each top-level measure/arrange pass). Chunks never move, so raw
// pointers stay valid across recursive calls. ScratchGuard rewinds to its mark
// on return, reusing memory between siblings; steady-state passes allocate
// nothing here.
class ScratchArena {
public:
    static constexpr size_t kChunkBytes = 64 * 1024;
    struct Mark {
        size_t block = 0;
        size_t offset = 0;
    };
    struct Block {
        std::unique_ptr<std::byte[]> data{};
        size_t size = 0;
    };

    void reset() {
        m_block = 0;
        m_offset = 0;
    }
    [[nodiscard]] Mark mark() const { return {m_block, m_offset}; }
    void rewind(Mark mark) {
        m_block = mark.block;
        m_offset = mark.offset;
    }

    template <typename T>
    T* alloc(size_t count) {
        if (count == 0) return nullptr;
        const size_t bytes = count * sizeof(T);
        const size_t align = alignof(T);
        for (;;) {
            if (m_block >= m_blocks.size()) {
                const size_t size = std::max(kChunkBytes, bytes + align);
                auto data = std::make_unique<std::byte[]>(size);
                m_blocks.push_back(Block{std::move(data), size});
            }
            Block& block = m_blocks[m_block];
            const size_t offset = (m_offset + align - 1) / align * align;
            if (offset + bytes <= block.size) {
                m_offset = offset + bytes;
                T* ptr = reinterpret_cast<T*>(block.data.get() + offset);
                // Scratch entries are trivially copyable pods; zero the block
                // exactly like the zero-initialized vectors they replaced.
                std::memset(static_cast<void*>(ptr), 0, bytes);
                return ptr;
            }
            ++m_block;
            m_offset = 0;
        }
    }

private:
    std::vector<Block> m_blocks{};
    size_t m_block = 0;
    size_t m_offset = 0;
};

struct LayoutScratch {
    ScratchArena arena{};
    // Reused occupancy map for grid placement; capacity survives passes.
    std::vector<uint8_t> grid_occupied{};
};

LayoutScratch& layout_scratch() {
    thread_local LayoutScratch scratch;
    return scratch;
}

struct ScratchGuard {
    ScratchArena& arena;
    ScratchArena::Mark mark;
    explicit ScratchGuard(ScratchArena& a) : arena(a), mark(a.mark()) {}
    ~ScratchGuard() { arena.rewind(mark); }
    ScratchGuard(const ScratchGuard&) = delete;
    ScratchGuard& operator=(const ScratchGuard&) = delete;
};

// Shared flex main-axis sizing (P1.2): one item struct and one resolver used
// by measure, arrange and wrapped layout for basis/grow/shrink. Shrink applies
// to every flex item (CSS-style shrink*base weights, floored by min main size)
// unless the caller disables it (scroll containers keep natural content size;
// block flow is not flex).
struct FlexItem {
    NodeId id = kInvalidNode;
    float base = 0.0f;
    float grow = 0.0f;
    float shrink = 0.0f;
    float margin = 0.0f;
    float floor = 0.0f;
    float shrink_weight = 0.0f; // internal: shrink * initial base
};

struct FlexLineResult {
    float total = 0.0f;    // pre-distribution main size incl. margins/gaps
    float free = 0.0f;     // avail_main - total before distribution
    float total_grow = 0.0f;
    float total_shrink = 0.0f;
    float used = 0.0f;     // post-distribution main size incl. margins/gaps
    float residual = 0.0f; // avail_main - used; negative = still overflowing
};

inline float apply_flex_basis(float base, const Style& style, float avail_main) {
    if (!style.flex_basis.is_definite()) return base;
    return resolve_length(style.flex_basis, avail_main, base);
}

FlexLineResult resolve_flex_line(FlexItem* items, size_t count, float avail_main, float gap,
                                 bool allow_shrink) {
    FlexLineResult out;
    out.total = gap * float(count > 1 ? count - 1 : 0);
    for (size_t i = 0; i < count; ++i) {
        FlexItem& item = items[i];
        out.total += item.base + item.margin;
        out.total_grow += item.grow;
        item.shrink_weight = item.shrink > 0.0f && item.base > 0.0f
                                 ? item.shrink * item.base
                                 : 0.0f;
        out.total_shrink += item.shrink_weight;
    }
    out.free = avail_main - out.total;

    if (out.free > 0.0f && out.total_grow > 0.0f) {
        for (size_t i = 0; i < count; ++i) {
            FlexItem& item = items[i];
            if (item.grow > 0.0f) item.base += out.free * (item.grow / out.total_grow);
        }
    } else if (out.free < 0.0f && allow_shrink && out.total_shrink > 0.0f) {
        constexpr float kShrinkEps = 0.001f;
        float deficit = -out.free;
        // Iterative freeze at min floors: CSS flex-shrink redistributes the
        // deficit among the items that still have room instead of stopping at
        // the first item clamped by its min size.
        for (size_t pass = 0; pass <= count && deficit > kShrinkEps; ++pass) {
            float active_weight = 0.0f;
            for (size_t i = 0; i < count; ++i) {
                const FlexItem& item = items[i];
                if (item.shrink_weight > 0.0f && item.base > item.floor + kShrinkEps) {
                    active_weight += item.shrink_weight;
                }
            }
            if (!(active_weight > 0.0f)) break;
            const float round_deficit = deficit;
            float applied_total = 0.0f;
            for (size_t i = 0; i < count; ++i) {
                FlexItem& item = items[i];
                if (!(item.shrink_weight > 0.0f && item.base > item.floor + kShrinkEps)) {
                    continue;
                }
                const float share =
                    round_deficit * (item.shrink_weight / active_weight);
                const float room = std::max(0.0f, item.base - item.floor);
                const float applied = std::min(share, room);
                item.base -= applied;
                applied_total += applied;
            }
            if (!(applied_total > kShrinkEps)) break;
            deficit = std::max(0.0f, deficit - applied_total);
        }
    }

    out.used = gap * float(count > 1 ? count - 1 : 0);
    for (size_t i = 0; i < count; ++i) {
        out.used += items[i].base + items[i].margin;
    }
    out.residual = avail_main - out.used;
    return out;
}

// Overflow diagnostics (P0.3): controlled by BAMBOO_LAYOUT_DEBUG, cached once.
// 0/off/false disables; 1/true warns on residual overflow after shrink; 2 also
// prints per-item detail and overflows that shrink resolved. Unset defaults to
// level 1 in debug builds (!NDEBUG) and 0 in release builds.
int layout_debug_level() {
    static const int level = [] {
        const char* value = std::getenv("BAMBOO_LAYOUT_DEBUG");
        if (value && *value) {
            if (std::strcmp(value, "0") == 0 || std::strcmp(value, "false") == 0 ||
                std::strcmp(value, "off") == 0) {
                return 0;
            }
            const int parsed = std::atoi(value);
            return parsed < 0 ? 0 : parsed;
        }
#ifdef NDEBUG
        return 0;
#else
        return 1;
#endif
    }();
    return level;
}

void log_layout_overflow(NodeId parent, const FlexLineResult& result,
                         const FlexItem* items, size_t count) {
    const int level = layout_debug_level();
    if (level <= 0) return;
    if (result.residual < -1.0f) {
        std::fprintf(stderr,
                     "[overflow] parent=%u avail=%.1f total=%.1f free=%.1f used=%.1f "
                     "residual=%.1f total_shrink=%.1f kids=%zu\n",
                     parent, result.used + result.residual, result.total, result.free,
                     result.used, result.residual, result.total_shrink, count);
        if (level >= 2) {
            for (size_t i = 0; i < count; ++i) {
                const FlexItem& item = items[i];
                std::fprintf(stderr,
                             "   child=%u base=%.1f grow=%.1f shrink=%.1f floor=%.1f\n",
                             item.id, item.base, item.grow, item.shrink, item.floor);
            }
        }
    } else if (level >= 2 && result.free < -1.0f) {
        std::fprintf(stderr,
                     "[overflow:shrunk] parent=%u avail=%.1f free=%.1f residual=%.1f "
                     "total_shrink=%.1f kids=%zu\n",
                     parent, result.used + result.residual, result.free, result.residual,
                     result.total_shrink, count);
    }
}

// Width used while computing an element's *intrinsic* size. CSS treats a
// percentage width as `auto` during intrinsic sizing: a `width:100%` child of
// an auto-width box does not make that box as wide as the viewport, it lets the
// child contribute its own content size. Resolving the percentage against the
// available width here is what made auto-sized rows blow past the page.
float intrinsic_width(const Node& child, float avail) {
    if (child.style.width.is_definite() &&
        child.style.width.unit == Length::Unit::Percent &&
        child.style.width.value >= 99.0f) {
        return child.intrinsic_w;
    }
    return resolve_length(child.style.width, avail, child.intrinsic_w);
}

// A percentage height only means something when the parent's height is
// definite. Against an auto-height parent CSS treats `height:100%` as auto,
// so the child grows with its content instead of collapsing and letting the
// next sibling paint over it. A parent that arrange filled from its container
// is definite even when its style says auto.
bool height_behaves_auto(const Node& parent, const Style& child) {
    if (!(child.height.is_definite() &&
          child.height.unit == Length::Unit::Percent)) {
        return false;
    }
    return !parent.style.height.is_definite() && !parent.height_filled;
}

// Recompute the scrollbar thumbs from the viewport, the content size and the
// offset. Scrolling only moves content, so the thumb must follow without the
// layout pass that originally produced it.
void update_scrollbars(Node& node) {
    if (node.scrollbar_track.h > 0.0f) {
        const float track_h = node.scrollbar_track.h;
        const float avail = std::max(0.0f, node.scroll_content_h - node.scroll_max);
        float thumb_h = track_h;
        if (node.scroll_content_h > 0.0f) {
            thumb_h = track_h * std::clamp(avail / node.scroll_content_h, 0.0f, 1.0f);
        }
        thumb_h = std::clamp(std::max(thumb_h, node.style.scroll.min_thumb), 0.0f,
                             track_h);
        const float travel = std::max(0.0f, track_h - thumb_h);
        const float progress =
            node.scroll_max > 0.0f ? node.scroll_offset / node.scroll_max : 0.0f;
        node.scrollbar_thumb =
            Rect{node.scrollbar_track.x, node.scrollbar_track.y + progress * travel,
                 node.scrollbar_track.w, thumb_h};
    }
    if (node.scrollbar_x_track.w > 0.0f) {
        const float track_w = node.scrollbar_x_track.w;
        const float avail = std::max(0.0f, node.scroll_content_w - node.scroll_max_x);
        float thumb_w = track_w;
        if (node.scroll_content_w > 0.0f) {
            thumb_w = track_w * std::clamp(avail / node.scroll_content_w, 0.0f, 1.0f);
        }
        thumb_w = std::clamp(std::max(thumb_w, node.style.scroll.min_thumb), 0.0f,
                             track_w);
        const float travel = std::max(0.0f, track_w - thumb_w);
        const float progress =
            node.scroll_max_x > 0.0f ? node.scroll_offset_x / node.scroll_max_x : 0.0f;
        node.scrollbar_x_thumb =
            Rect{node.scrollbar_x_track.x + progress * travel, node.scrollbar_x_track.y,
                 thumb_w, node.scrollbar_x_track.h};
    }
}

// A scroll moves its content as one block. Rects stay the single source of
// truth for painting and hit-testing, so shifting them is equivalent to a full
// arrange at the new offset - without measuring text or traversing layout.
void shift_subtree(Frame& frame, NodeId id, float dx, float dy) {
    if (dx == 0.0f && dy == 0.0f) return;
    for (const NodeId child : frame.node(id).children) {
        Node& node = frame.node(child);
        node.rect.x += dx;
        node.rect.y += dy;
        // Layout-animated nodes derive their box from this anchor; scroll
        // shifts must move it too or the next incremental relayout would snap
        // the node back to its pre-scroll content position.
        if (node.css_layout_base.valid) {
            node.css_layout_base.base_rect.x += dx;
            node.css_layout_base.base_rect.y += dy;
        }
        shift_subtree(frame, child, dx, dy);
    }
}

// Keep the animation target inside the (possibly just recomputed) bounds. A
// layout pass that follows a resize or a rebuild must not leave a target past
// the end of the content, or the viewport would animate forever.
void sync_scroll_targets(Node& node) {
    if (!node.scroll_animating) {
        node.scroll_target = node.scroll_offset;
    } else {
        node.scroll_target = std::clamp(node.scroll_target, 0.0f, node.scroll_max);
    }
    if (!node.scroll_animating_x) {
        node.scroll_target_x = node.scroll_offset_x;
    } else {
        node.scroll_target_x =
            std::clamp(node.scroll_target_x, 0.0f, node.scroll_max_x);
    }
}

// CSS lays an absolutely positioned box against its containing block's
// padding box, not its content box: `inset: 0` covers the padding too. Using
// the content rect here insets every overlay/background by the parent's
// padding (a button's inner background ends up narrower than the button).
Rect padding_box_of(const Rect& content, float content_y, const Style& style) {
    return Rect{content.x - style.padding.left, content_y - style.padding.top,
                content.w + style.padding.left + style.padding.right,
                content.h + style.padding.top + style.padding.bottom};
}

float intrinsic_height(const Node& child) {
    if (child.style.height.is_definite() &&
        child.style.height.unit == Length::Unit::Percent) {
        return child.intrinsic_h;
    }
    return resolve_length(child.style.height, 0.0f, child.intrinsic_h);
}

float clamp_size(float value, const Style& style, float base_w, float base_h, bool horizontal) {
    const float min_v = horizontal ? resolve_length(style.min_w, base_w, 0.0f)
                                   : resolve_length(style.min_h, base_h, 0.0f);
    const float max_v = horizontal ? resolve_length(style.max_w, base_w, 1.0e30f)
                                   : resolve_length(style.max_h, base_h, 1.0e30f);
    return std::clamp(value, min_v, max_v);
}

// A margin of kAuto absorbs free space instead of adding to the box sums.
bool auto_margin(float value) { return value < kAuto * 0.5f; }
float margin_or0(float value) { return auto_margin(value) ? 0.0f : value; }

float margin_x(const Style& s) {
    return margin_or0(s.margin.left) + margin_or0(s.margin.right);
}

float margin_y(const Style& s) {
    return margin_or0(s.margin.top) + margin_or0(s.margin.bottom);
}

float main_margin(const Style& s, bool row) {
    return row ? margin_x(s) : margin_y(s);
}

float cross_margin(const Style& s, bool row) {
    return row ? margin_y(s) : margin_x(s);
}

// Stable CSS `order` for flex/grid items; tree order wins ties. Insertion
// sort is allocation-free (std::stable_sort may allocate a temporary buffer
// per node per pass).
void order_flow(Frame& frame, NodeId* flow, size_t count) {
    if (count < 2) return;
    bool any = false;
    for (size_t i = 0; i < count; ++i) {
        if (frame.node(flow[i]).style.order != 0) {
            any = true;
            break;
        }
    }
    if (!any) return;
    for (size_t i = 1; i < count; ++i) {
        const NodeId key = flow[i];
        const int key_order = frame.node(key).style.order;
        size_t j = i;
        while (j > 0 && frame.node(flow[j - 1]).style.order > key_order) {
            flow[j] = flow[j - 1];
            --j;
        }
        flow[j] = key;
    }
}

// Tail shared by every measure branch: definite sizes win (a percentage still
// behaves as auto while sizing intrinsically), then min/max and aspect-ratio.
void finish_intrinsic(Node& node, const Style& style, float avail_w) {
    if (!(style.width.is_definite() && style.width.unit == Length::Unit::Percent)) {
        node.intrinsic_w = resolve_length(style.width, avail_w, node.intrinsic_w);
    }
    if (!(style.height.is_definite() && style.height.unit == Length::Unit::Percent)) {
        node.intrinsic_h = resolve_length(style.height, 0.0f, node.intrinsic_h);
    }
    node.intrinsic_w = clamp_size(node.intrinsic_w, style, avail_w, 0.0f, true);
    node.intrinsic_h = clamp_size(node.intrinsic_h, style, 0.0f, 0.0f, false);
    if (style.aspect_ratio > 0.0f) {
        float ratio_width = node.intrinsic_w;
        if (style.width.is_definite() && style.width.unit == Length::Unit::Percent) {
            ratio_width = avail_w * style.width.value / 100.0f;
        }
        if (style.width.is_definite() && !style.height.is_definite()) {
            node.intrinsic_h = ratio_width / style.aspect_ratio;
        } else if (style.height.is_definite() && !style.width.is_definite()) {
            node.intrinsic_w = node.intrinsic_h * style.aspect_ratio;
        }
    }
}

void inherit_text(Frame& frame, NodeId id, uint32_t font, float size, Color color) {
    Node& node = frame.node(id);
    if (node.style.font_size > 0.0f) size = node.style.font_size;
    if (node.style.text_color.visible()) color = node.style.text_color;
    if (node.font == 0) node.font = font;
    node.resolved_font_size = size;
    node.resolved_text_color = color;
    for (const NodeId child : node.children) {
        inherit_text(frame, child, font, size, color);
    }
}

float padding_w(const Style& s) { return s.padding.left + s.padding.right + s.border_width * 2.0f; }
float padding_h(const Style& s) { return s.padding.top + s.padding.bottom + s.border_width * 2.0f; }

// CSS row-gap / column-gap with the legacy single `gap` fallback.
float gap_row(const Style& s) { return s.row_gap >= 0.0f ? s.row_gap : s.gap; }
float gap_col(const Style& s) { return s.column_gap >= 0.0f ? s.column_gap : s.gap; }
float main_gap(const Style& s, bool row) { return row ? gap_col(s) : gap_row(s); }
float cross_gap(const Style& s, bool row) { return row ? gap_row(s) : gap_col(s); }

float scroll_gutter(const Style& style) {
    if (!style.scroll.enabled || style.scroll.axis == ScrollAxis::Horizontal ||
        style.scroll.mode == ScrollbarMode::Hidden || !style.scroll.reserve_space) {
        return 0.0f;
    }
    // Reserve the expanded width too: hovering the bar must not make it jump
    // into the text, which is exactly what an overlay scrollbar would do.
    return std::max(style.scroll.width, style.scroll.hover_width) + style.scroll.inset + 2.0f;
}

// A horizontal bar owns a lane at the bottom of a column viewport. It is
// reserved like the vertical gutter, so content never sits under the bar.
float scroll_gutter_x(const Style& style) {
    if (!style.scroll.enabled || style.scroll.axis == ScrollAxis::Vertical ||
        bamboo::horizontal_scrollbar_mode(style.scroll) == ScrollbarMode::Hidden ||
        !style.scroll.reserve_space) {
        return 0.0f;
    }
    return std::max(style.scroll.width, style.scroll.hover_width) + style.scroll.inset + 2.0f;
}

void measure_grid(Frame& frame, NodeId id, float avail_w, LayoutScratch& scratch);

void invalidate_measure_subtree(Frame& frame, NodeId id) {
    Node& n = frame.node(id);
    n.measure_valid = false;
    n.measure_avail_w = -1.0f;
    n.measure_avail_h = -1.0f;
    for (NodeId child : n.children) invalidate_measure_subtree(frame, child);
}

// Remembers, on every exit path, that this node was measured at this size.
struct MeasureMemo {
    Node& node;
    float avail_w;
    float avail_h;

    ~MeasureMemo() {
        node.measure_valid = true;
        node.measure_avail_w = avail_w;
        node.measure_avail_h = avail_h;
    }
    // The key is the exact (avail_w, avail_h) pair: the height limit matters
    // for wrapped columns (line capacity) and percent-height behavior, so a
    // measurement at another height must not be reused. Exact float equality
    // is deliberate (same tradeoff as the old width-only key): it needs no
    // epsilon bookkeeping and only loses reuse on sub-ULP width changes, which
    // are far cheaper than a wrong measurement.
};

void measure(Frame& frame, NodeId id, float avail_w, LayoutScratch& scratch,
             float avail_h = std::numeric_limits<float>::infinity()) {
    ScratchGuard guard(scratch.arena);
    Node& node = frame.node(id);
    if (node.measure_valid && node.measure_avail_w == avail_w &&
        node.measure_avail_h == avail_h) {
        return;
    }
    const MeasureMemo memo{node, avail_w, avail_h};
    ++node.measure_calls;
    const Style& style = node.style;

    const float inner_avail =
        std::max(0.0f, avail_w - padding_w(style) - scroll_gutter(style));
    const float inner_avail_h = std::isfinite(avail_h)
                                    ? std::max(0.0f, avail_h - padding_h(style) -
                                                          scroll_gutter_x(style))
                                    : avail_h;

    if (node.kind == NodeKind::Text) {
        // Re-measuring the same text at many candidate widths dominates
        // frame time. Two exact reuses: nowrap text measures identically at
        // every width, and text that already fit on one line measures
        // identically at any width that still fits. (measure_valid is
        // per-generation, cleared in compute() and on node recycling.)
        const bool nowrap_reuse = node.measure_valid &&
                                  style.text_wrap == TextWrap::NoWrap &&
                                  style.line_clamp <= 1;
        const bool single_line_reuse = node.measure_valid &&
                                       node.text_lines <= 1 &&
                                       inner_avail >= node.measured_text_w;
        if (nowrap_reuse || single_line_reuse) {
            node.intrinsic_w = node.measured_text_w + padding_w(style);
            node.intrinsic_h = node.measured_text_h + padding_h(style);
            return;
        }
        txt::TextProps props =
            txt::props_from_style(style, node.resolved_font_size, node.text);
        props.runs = node.runs;
        const txt::Metrics metrics = txt::measure(node.font, props, node.text, inner_avail);
        node.measured_text_w = metrics.width;
        node.measured_text_h = metrics.height;
        node.text_lines = metrics.lines;
        node.intrinsic_w = metrics.width + padding_w(style);
        node.intrinsic_h = metrics.height + padding_h(style);
        return;
    }

    const bool block = style.display == Display::Block;
    const bool row = !block && style.direction == FlexDirection::Row;

    if (style.display == Display::Grid) {
        measure_grid(frame, id, inner_avail, scratch);
        return;
    }

    // Wrapped flow: the intrinsic main size is the widest line, and the
    // intrinsic cross size is the sum of the line cross sizes (plus the gaps
    // between lines). A wrap container needs a finite main-axis limit; without
    // one it behaves like a single line, which is what an auto-sized row does.
    if (!block && style.wrap == FlexWrap::Wrap) {
        const float capacity = row ? inner_avail : inner_avail_h;
        float line_main = 0.0f;
        float line_cross = 0.0f;
        float content_main = 0.0f;
        float content_cross = 0.0f;
        int line_items = 0;
        int lines = 0;

        for (const NodeId child : node.children) {
            measure(frame, child, inner_avail, scratch,
                    row ? std::numeric_limits<float>::infinity() : inner_avail_h);
            const Node& cn = frame.node(child);
            if (cn.style.position == PositionMode::Absolute) continue;

            const float cw = intrinsic_width(cn, inner_avail);
            // A fixed-width card must be measured at that width, not at the
            // container width, or wrapped text under-reports its line height.
            if (cw != inner_avail) {
                measure(frame, child, cw, scratch,
                        row ? std::numeric_limits<float>::infinity() : inner_avail_h);
            }
            const float ch = intrinsic_height(cn);
            const float main = row ? cw : ch;
            const float cross = row ? ch : cw;
            const float used = main + main_margin(cn.style, row);

            if (line_items > 0 && std::isfinite(capacity) &&
                line_main + main_gap(style, row) + used > capacity + 0.01f) {
                content_main = std::max(content_main, line_main);
                if (lines > 0) content_cross += cross_gap(style, row);
                content_cross += line_cross;
                ++lines;
                line_main = 0.0f;
                line_cross = 0.0f;
                line_items = 0;
            }
            if (line_items > 0) line_main += main_gap(style, row);
            line_main += used;
            line_cross = std::max(line_cross, cross + cross_margin(cn.style, row));
            ++line_items;
        }

        if (line_items > 0) {
            content_main = std::max(content_main, line_main);
            if (lines > 0) content_cross += cross_gap(style, row);
            content_cross += line_cross;
        }

        node.intrinsic_w =
            (row ? content_main : content_cross) + padding_w(style);
        node.intrinsic_h =
            (row ? content_cross : content_main) + padding_h(style);

        // Definite sizes win, except percentages: during intrinsic sizing a
        // percentage width behaves like `auto`, otherwise every `width:100%`
        // box would claim the whole viewport while its parent is being sized.
        if (!(style.width.is_definite() &&
              style.width.unit == Length::Unit::Percent)) {
            node.intrinsic_w = resolve_length(style.width, avail_w, node.intrinsic_w);
        }
        if (!(style.height.is_definite() &&
              style.height.unit == Length::Unit::Percent)) {
            node.intrinsic_h = resolve_length(style.height, 0.0f, node.intrinsic_h);
        }
        node.intrinsic_w = clamp_size(node.intrinsic_w, style, avail_w, 0.0f, true);
        node.intrinsic_h = clamp_size(node.intrinsic_h, style, 0.0f, 0.0f, false);
        if (style.aspect_ratio > 0.0f) {
            float ratio_width = node.intrinsic_w;
            if (style.width.is_definite() && style.width.unit == Length::Unit::Percent) {
                ratio_width = avail_w * style.width.value / 100.0f;
            }
            if (style.width.is_definite() && !style.height.is_definite()) {
                node.intrinsic_h = ratio_width / style.aspect_ratio;
            } else if (style.height.is_definite() && !style.width.is_definite()) {
                node.intrinsic_w = node.intrinsic_h * style.aspect_ratio;
            }
        }
        return;
    }

    float total_main = 0.0f;
    float max_cross = 0.0f;
    int in_flow = 0;

    // Rows need the children's final main sizes before the cross axis (their
    // height) can be known: two `flex: 1 1 0%` columns each get half the row,
    // and measuring either at the full row width under-reports the height of
    // its wrapped text, so the next section paints on top of it. Resolve the
    // bases and distribute the free space with the shared sizing pass used by
    // arrange() (P1.2).
    FlexItem* row_items =
        row ? scratch.arena.alloc<FlexItem>(node.children.size()) : nullptr;
    size_t row_count = 0;

    for (const NodeId child : node.children) {
        measure(frame, child, inner_avail, scratch,
                row ? std::numeric_limits<float>::infinity() : inner_avail_h);
        const Node& cn = frame.node(child);
        if (cn.style.position == PositionMode::Absolute) continue;

        float cw = intrinsic_width(cn, inner_avail);
        if (block && cn.style.width.is_auto()) {
            // Block boxes fill the line: measure at the full width so text
            // wraps like it will once arranged, but contribute only the
            // shrink-to-fit width to the parent's intrinsic size.
            cw = std::max(0.0f, inner_avail - cross_margin(cn.style, row));
            measure(frame, child, cw, scratch, inner_avail_h);
        }
        const float ch = intrinsic_height(frame.node(child));
        const float main = row ? cw : ch;
        const float cross = row ? ch : (block ? std::min(frame.node(child).intrinsic_w, cw) : cw);

        total_main += main + main_margin(cn.style, row);
        max_cross = std::max(max_cross, cross + cross_margin(cn.style, row));
        ++in_flow;

        if (!row) continue;
        FlexItem& item = row_items[row_count++];
        item.id = child;
        item.base = clamp_size(apply_flex_basis(main, cn.style, inner_avail),
                               cn.style, inner_avail, inner_avail, true);
        item.grow = cn.style.grow;
        item.shrink = cn.resizable ? 0.0f : cn.style.shrink;
        item.margin = main_margin(cn.style, row);
        item.floor = resolve_length(cn.style.min_w, inner_avail, 0.0f);
    }

    if (row && row_count > 0 && std::isfinite(inner_avail)) {
        resolve_flex_line(row_items, row_count, inner_avail, main_gap(style, row),
                          !style.scroll.enabled);
        // The arranged width decides how text wraps, so the cross size must be
        // measured at that width instead of the max-content one.
        max_cross = 0.0f;
        for (size_t i = 0; i < row_count; ++i) {
            const FlexItem& item = row_items[i];
            measure(frame, item.id, item.base, scratch);
            const Node& cn = frame.node(item.id);
            max_cross = std::max(max_cross,
                                 intrinsic_height(cn) + cross_margin(cn.style, row));
        }
    }

    if (in_flow > 1) total_main += main_gap(style, row) * float(in_flow - 1);

    const float content_w = row ? total_main : max_cross;
    const float content_h = row ? max_cross : total_main;

    node.intrinsic_w = content_w + padding_w(style);
    node.intrinsic_h = content_h + padding_h(style);

    // Definite sizes win, except percentages (see the wrapped path above).
    if (!(style.width.is_definite() &&
          style.width.unit == Length::Unit::Percent)) {
        node.intrinsic_w = resolve_length(style.width, avail_w, node.intrinsic_w);
    }
    if (!(style.height.is_definite() &&
          style.height.unit == Length::Unit::Percent)) {
        node.intrinsic_h = resolve_length(style.height, 0.0f, node.intrinsic_h);
    }
    node.intrinsic_w = clamp_size(node.intrinsic_w, style, avail_w, 0.0f, true);
    node.intrinsic_h = clamp_size(node.intrinsic_h, style, 0.0f, 0.0f, false);
    if (style.aspect_ratio > 0.0f) {
        float ratio_width = node.intrinsic_w;
        if (style.width.is_definite() && style.width.unit == Length::Unit::Percent) {
            ratio_width = avail_w * style.width.value / 100.0f;
        }
        if (style.width.is_definite() && !style.height.is_definite()) {
            node.intrinsic_h = ratio_width / style.aspect_ratio;
        } else if (style.height.is_definite() && !style.width.is_definite()) {
            node.intrinsic_w = node.intrinsic_h * style.aspect_ratio;
        }
    }
}

bool overlaps(const Rect& a, const Rect& b) {
    return a.x < b.x + b.w && a.x + a.w > b.x && a.y < b.y + b.h && a.y + a.h > b.y;
}

// `ends` is the running maximum of the placed boxes' ends on one axis, so it
// never decreases. Every box before the returned index ends at or before
// `start` and cannot overlap a box that begins there.
size_t first_overlap_candidate(const float* ends, size_t count, float start) {
    return size_t(std::partition_point(ends, ends + count,
                                       [start](float end) { return end <= start; }) - ends);
}

void arrange(Frame& frame, NodeId id, Rect rect, Rect containing, LayoutScratch& scratch);

// Wrapped flow. Lines are formed on the main axis, then each line distributes
// its own free space (grow/shrink/justify) before the next line is placed on
// the cross axis. This is the part that turns a vertical list into a grid.
void arrange_wrapped(Frame& frame, NodeId id, Rect content, const Rect& viewport,
                     Rect containing, LayoutScratch& scratch) {
    ScratchGuard guard(scratch.arena);
    Node& node = frame.node(id);
    const Style& style = node.style;
    const bool row = style.direction == FlexDirection::Row;
    const float avail_main = row ? content.w : content.h;
    const float avail_cross = row ? content.h : content.w;
    const size_t child_capacity = node.children.size();

    NodeId* flow = scratch.arena.alloc<NodeId>(child_capacity);
    size_t flow_count = 0;
    for (const NodeId child : node.children) {
        if (frame.node(child).style.position != PositionMode::Absolute) {
            flow[flow_count++] = child;
        }
    }
    order_flow(frame, flow, flow_count);

    // A wrapped column needs a width before it can know the height of each
    // child, so measure at the resolved cross width first. A wrapped row waits
    // until flex growth has fixed the final widths.
    if (!row) {
        for (size_t fi = 0; fi < flow_count; ++fi) {
            const NodeId child_id = flow[fi];
            const Node& child = frame.node(child_id);
            const float width =
                resolve_length(child.style.width, avail_cross, child.intrinsic_w);
            measure(frame, child_id, width, scratch, avail_main);
        }
    }

    struct WrapItem {
        NodeId id = kInvalidNode;
        float base = 0.0f;
        float cross = 0.0f;
        float main_margin = 0.0f;
        float cross_margin = 0.0f;
        float grow = 0.0f;
        float shrink = 0.0f;
        float floor = 0.0f;
    };
    struct WrapLine {
        size_t begin = 0;
        size_t end = 0;
        float main = 0.0f;
        float cross = 0.0f;
        float cursor = 0.0f;
        float extra_gap = 0.0f;
    };

    WrapItem* items = scratch.arena.alloc<WrapItem>(flow_count);
    for (size_t fi = 0; fi < flow_count; ++fi) {
        const NodeId child_id = flow[fi];
        const Node& child = frame.node(child_id);
        const Style& cs = child.style;

        float base = row ? resolve_length(cs.width, avail_main, child.intrinsic_w)
                         : (height_behaves_auto(node, cs)
                                ? child.intrinsic_h
                                : resolve_length(cs.height, avail_main, child.intrinsic_h));
        base = clamp_size(apply_flex_basis(base, cs, avail_main), cs, avail_main,
                          avail_main, row);

        WrapItem& item = items[fi];
        item.id = child_id;
        item.base = base;
        item.cross = row ? (height_behaves_auto(node, cs)
                                ? child.intrinsic_h
                                : resolve_length(cs.height, avail_cross, child.intrinsic_h))
                         : resolve_length(cs.width, avail_cross, child.intrinsic_w);
        item.main_margin = main_margin(cs, row);
        item.cross_margin = cross_margin(cs, row);
        item.grow = cs.grow;
        item.shrink = child.resizable ? 0.0f : cs.shrink;
        item.floor = resolve_length(row ? cs.min_w : cs.min_h, avail_main, 0.0f);
    }

    WrapLine* lines = scratch.arena.alloc<WrapLine>(flow_count);
    size_t line_count = 0;
    WrapLine line{};
    bool line_open = false;
    for (size_t i = 0; i < flow_count; ++i) {
        const float used = items[i].base + items[i].main_margin;
        if (line_open && line.main + main_gap(style, row) + used > avail_main + 0.01f) {
            lines[line_count++] = line;
            line = WrapLine{};
            line.begin = i;
            line_open = false;
        }
        if (line_open) line.main += main_gap(style, row);
        line.main += used;
        line.end = i + 1;
        line_open = true;
    }
    if (line_open) lines[line_count++] = line;

    FlexItem* line_items = scratch.arena.alloc<FlexItem>(flow_count);
    for (size_t li = 0; li < line_count; ++li) {
        WrapLine& current = lines[li];
        const size_t line_len = current.end - current.begin;
        for (size_t k = 0; k < line_len; ++k) {
            const WrapItem& wrap = items[current.begin + k];
            FlexItem& item = line_items[k];
            item.id = wrap.id;
            item.base = wrap.base;
            item.grow = wrap.grow;
            item.shrink = wrap.shrink;
            item.margin = wrap.main_margin;
            item.floor = wrap.floor;
        }
        const FlexLineResult sizing = resolve_flex_line(
            line_items, line_len, avail_main, main_gap(style, row), !style.scroll.enabled);
        for (size_t k = 0; k < line_len; ++k) {
            items[current.begin + k].base = line_items[k].base;
        }
        current.main = sizing.used;
        if (!style.scroll.enabled) {
            log_layout_overflow(id, sizing, line_items, line_len);
        }
        if (sizing.free > 0.0f && sizing.total_grow <= 0.0f) {
            switch (style.justify) {
                case Justify::Center: current.cursor = sizing.free * 0.5f; break;
                case Justify::End: current.cursor = sizing.free; break;
                case Justify::SpaceBetween:
                    if (line_len > 1) {
                        current.extra_gap = sizing.free / float(line_len - 1);
                    }
                    break;
                case Justify::SpaceAround:
                    if (line_len > 0) {
                        current.extra_gap = sizing.free / float(line_len);
                        current.cursor = current.extra_gap * 0.5f;
                    }
                    break;
                default: break;
            }
        }

        // Resolve cross sizes line by line. Rows re-measure at the final
        // widths; columns already know their widths.
        if (row) {
            for (size_t i = current.begin; i < current.end; ++i) {
                const Node& child = frame.node(items[i].id);
                measure(frame, items[i].id, items[i].base, scratch, avail_cross);
                items[i].cross = resolve_length(child.style.height, avail_cross,
                                                frame.node(items[i].id).intrinsic_h);
                current.cross = std::max(current.cross,
                                         items[i].cross + items[i].cross_margin);
            }
        } else {
            for (size_t i = current.begin; i < current.end; ++i) {
                current.cross = std::max(current.cross,
                                         items[i].cross + items[i].cross_margin);
            }
        }

        // Stretch is relative to the line, not to the whole container.
        for (size_t i = current.begin; i < current.end; ++i) {
            WrapItem& item = items[i];
            const Style& cs = frame.node(item.id).style;
            Align align = style.align_items;
            if (cs.align_self != Align::Auto) align = cs.align_self;
            const bool cross_fit = row ? cs.height.is_fit() : cs.width.is_fit();
            const bool cross_definite =
                row ? (cs.height.is_definite() && !height_behaves_auto(node, cs))
                    : cs.width.is_definite();
            if (align == Align::Stretch && !cross_definite && !cross_fit) {
                item.cross = std::max(0.0f, current.cross - item.cross_margin);
            }
        }
    }

    float content_main = 0.0f;
    for (size_t li = 0; li < line_count; ++li) {
        content_main = std::max(content_main, lines[li].main);
    }

    if (!row && style.scroll.enabled) {
        node.scroll_content_h = content_main;
        node.scroll_max = std::max(0.0f, content_main - avail_main);

        node.scroll_offset = style.scroll.auto_bottom
            ? node.scroll_max
            : std::clamp(node.scroll_offset, 0.0f, node.scroll_max);

        const float inset = std::clamp(style.scroll.inset, 0.0f,
                                       std::min(viewport.w, viewport.h) * 0.5f);
        const float bar_w = std::clamp(style.scroll.width, 1.0f,
                                       std::max(1.0f, viewport.w - inset * 2.0f));
        const float track_h = std::max(0.0f, viewport.h - inset * 2.0f);
        const float bar_x = style.scroll.side == ScrollbarSide::Right
                                ? viewport.x + viewport.w - inset - bar_w
                                : viewport.x + inset;
        node.scrollbar_track = Rect{bar_x, viewport.y + inset, bar_w, track_h};

        float thumb_h = track_h;
        if (node.scroll_content_h > 0.0f) {
            thumb_h = track_h * std::clamp(avail_main / node.scroll_content_h, 0.0f, 1.0f);
        }
        thumb_h = std::clamp(std::max(thumb_h, style.scroll.min_thumb), 0.0f, track_h);
        const float travel = std::max(0.0f, track_h - thumb_h);
        const float progress = node.scroll_max > 0.0f ? node.scroll_offset / node.scroll_max : 0.0f;
        node.scrollbar_thumb =
            Rect{bar_x, node.scrollbar_track.y + progress * travel, bar_w, thumb_h};

        switch (style.scroll.mode) {
            case ScrollbarMode::Hidden: node.scrollbar_visible = false; break;
            case ScrollbarMode::Always: node.scrollbar_visible = true; break;
            case ScrollbarMode::Hover:
                node.scrollbar_visible = node.scroll_max > 0.0f;
                break;
            case ScrollbarMode::Auto:
            default: node.scrollbar_visible = node.scroll_max > 0.0f; break;
        }
        sync_scroll_targets(node);
    } else {
        node.scroll_content_h = 0.0f;
        node.scroll_max = 0.0f;
        node.scroll_offset = 0.0f;
        node.scroll_target = 0.0f;
        node.scroll_animating = false;
        node.scrollbar_visible = false;
        node.scrollbar_track = Rect{};
        node.scrollbar_thumb = Rect{};
    }

    const float content_y = content.y - (row ? 0.0f : node.scroll_offset);

    // align-content distributes the wrapped lines in the leftover cross space.
    float total_cross = cross_gap(style, row) * float(line_count > 1 ? line_count - 1 : 0);
    for (size_t li = 0; li < line_count; ++li) total_cross += lines[li].cross;
    float cross_cursor = 0.0f;
    float line_extra_gap = 0.0f;
    float line_grow = 0.0f;
    const float cross_free = avail_cross - total_cross;
    if (cross_free > 0.0f) {
        switch (style.align_content) {
            case AlignContent::Center: cross_cursor = cross_free * 0.5f; break;
            case AlignContent::End: cross_cursor = cross_free; break;
            case AlignContent::SpaceBetween:
                if (line_count > 1) line_extra_gap = cross_free / float(line_count - 1);
                break;
            case AlignContent::SpaceAround:
                if (line_count > 0) {
                    line_extra_gap = cross_free / float(line_count);
                    cross_cursor = line_extra_gap * 0.5f;
                }
                break;
            case AlignContent::Stretch:
                if (line_count > 0) line_grow = cross_free / float(line_count);
                break;
            default: break;
        }
    }
    Rect* placed = scratch.arena.alloc<Rect>(flow_count);
    float* placed_ends = scratch.arena.alloc<float>(flow_count);
    size_t placed_count = 0;

    for (size_t li = 0; li < line_count; ++li) {
        WrapLine& current = lines[li];
        const float line_cross = current.cross + line_grow;
        const float line_cross_start = (row ? content.y : content.x) + cross_cursor;
        float cursor = current.cursor;

        for (size_t i = current.begin; i < current.end; ++i) {
            WrapItem& item = items[i];
            const Style& cs = frame.node(item.id).style;

            Align align = style.align_items;
            if (cs.align_self != Align::Auto) align = cs.align_self;
            const float cross_free = line_cross - item.cross - item.cross_margin;
            float offset = 0.0f;
            switch (align) {
                case Align::Center: offset = cross_free * 0.5f; break;
                case Align::End: offset = cross_free; break;
                default: offset = 0.0f; break;
            }

            Rect child_rect;
            if (row) {
                child_rect.x = content.x + cursor + cs.margin.left;
                child_rect.y = line_cross_start + offset + cs.margin.top;
                child_rect.w = item.base;
                child_rect.h = item.cross;
            } else {
                child_rect.x = line_cross_start + offset + cs.margin.left;
                child_rect.y = content_y + cursor + cs.margin.top;
                child_rect.w = item.cross;
                child_rect.h = item.base;
            }

            // User-resized boxes are clamped by a parent axis that has a
            // definite size, so a drag can never escape its container.
            if (frame.node(item.id).resizable) {
                if (style.width.is_definite()) {
                    child_rect.w = std::min(child_rect.w, content.w);
                }
                if (style.height.is_definite()) {
                    child_rect.h = std::min(child_rect.h, content.h);
                }
            }

            float shifted = 0.0f;
            if (cs.overlap == Overlap::Avoid) {
                bool collision = true;
                int guard = 0;
                while (collision && guard++ < int(placed_count) + 2) {
                    collision = false;
                    for (size_t pi = first_overlap_candidate(
                             placed_ends, placed_count, row ? child_rect.y : child_rect.x);
                         pi < placed_count; ++pi) {
                        const Rect& previous = placed[pi];
                        if (!overlaps(child_rect, previous)) continue;
                        const float delta = row
                                                ? previous.x + previous.w + main_gap(style, row) - child_rect.x
                                                : previous.y + previous.h + main_gap(style, row) - child_rect.y;
                        const float move = std::max(delta, 0.0f);
                        if (move <= 0.0f) continue;
                        if (row) child_rect.x += move;
                        else child_rect.y += move;
                        shifted += move;
                        collision = true;
                        break;
                    }
                }
                // Lines stack on the cross axis, so earlier lines are skipped.
                const float placed_end =
                    row ? child_rect.y + child_rect.h : child_rect.x + child_rect.w;
                placed_ends[placed_count] =
                    placed_count > 0 ? std::max(placed_ends[placed_count - 1], placed_end)
                                     : placed_end;
                placed[placed_count++] = child_rect;
            }

            arrange(frame, item.id, child_rect, containing, scratch);
            cursor += shifted + item.base + item.main_margin + main_gap(style, row) + current.extra_gap;
        }

        cross_cursor += line_cross;
        if (li + 1 < line_count) cross_cursor += cross_gap(style, row) + line_extra_gap;
    }

    // Baseline of the box = baseline of its first in-flow child.
    node.baseline = style.padding.top + style.border_width;
    for (const NodeId child_id : node.children) {
        const Node& child = frame.node(child_id);
        if (child.style.position == PositionMode::Absolute) continue;
        node.baseline += (child.rect.y - node.rect.y) + child.baseline;
        break;
    }

    for (const NodeId child_id : node.children) {
        const Node& child = frame.node(child_id);
        if (child.style.position != PositionMode::Absolute) continue;
        const Style& cs = child.style;

        const Rect box = padding_box_of(content, content_y, style);
        float cw = resolve_length(cs.width, box.w, child.intrinsic_w);
        float ch = resolve_length(cs.height, box.h, child.intrinsic_h);

        // Both edges given and no explicit size: span them. A modal scrim
        // covers its parent without knowing its size, and the edges answer what
        // a percentage alone cannot (the parent's padding included).
        if (cs.width.is_auto() && cs.left != kAuto && cs.right != kAuto) {
            cw = std::max(0.0f, box.w - cs.left - cs.right);
        }
        if (cs.height.is_auto() && cs.top != kAuto && cs.bottom != kAuto) {
            ch = std::max(0.0f, box.h - cs.top - cs.bottom);
        }

        float x = box.x;
        float y = box.y;
        if (cs.left != kAuto) x = box.x + cs.left;
        else if (cs.right != kAuto) x = box.x + box.w - cw - cs.right;
        if (cs.top != kAuto) y = box.y + cs.top;
        else if (cs.bottom != kAuto) y = box.y + box.h - ch - cs.bottom;

        arrange(frame, child_id, Rect{x, y, cw, ch}, containing, scratch);
    }
}

// ── Grid ───────────────────────────────────────────────────────────────────
// Track-based layout: a practical subset of CSS grid with explicit templates
// (px / fr / auto), repeat(auto-fill, minmax(min, 1fr)), explicit placement,
// spans and auto row-major flow. Items are measured at their cell width so
// wrapped text contributes its real height.

struct GridItem {
    NodeId id = kInvalidNode;
    int col = 0;
    int row = 0;
    int col_span = 1;
    int row_span = 1;
};

int grid_column_count(const Style& style, float available) {
    if (style.grid_cols.auto_fill > 0.0f) {
        const float min_w = style.grid_cols.auto_fill;
        const int fit =
            int(std::floor((available + gap_col(style)) / (min_w + gap_col(style)) + 0.0001f));
        return std::max(1, fit);
    }
    if (style.grid_cols.count > 0) return style.grid_cols.count;
    return 1;
}

// Places every in-flow child. Explicit placements own their cells first, then
// the rest flows row-major into the free ones (CSS sparse flow). Arrays live
// in the per-pass scratch arena (P2.1); the occupancy bitmap is reused.
size_t place_grid_items(Frame& frame, NodeId id, int columns, int& out_rows,
                        LayoutScratch& scratch, GridItem* items) {
    Node& parent = frame.node(id);
    const size_t child_capacity = parent.children.size();
    NodeId* flow = scratch.arena.alloc<NodeId>(child_capacity);
    size_t flow_count = 0;
    for (const NodeId child : parent.children) {
        if (frame.node(child).style.position != PositionMode::Absolute) {
            flow[flow_count++] = child;
        }
    }
    order_flow(frame, flow, flow_count);

    int stride = std::max(1, columns);
    for (size_t fi = 0; fi < flow_count; ++fi) {
        const Style& cs = frame.node(flow[fi]).style;
        if (cs.grid_row >= 0 || cs.grid_column >= 0) {
            stride = std::max(stride, std::max(0, cs.grid_column) +
                                          std::max(1, cs.grid_column_span));
        }
    }
    std::vector<uint8_t>& occupied = scratch.grid_occupied;
    occupied.clear();
    int occ_rows = 0;
    auto ensure = [&](int rows) {
        if (rows <= occ_rows) return;
        occupied.resize(size_t(rows) * size_t(stride), 0);
        occ_rows = rows;
    };
    auto at = [&](int row, int col) -> uint8_t& {
        return occupied[size_t(row) * size_t(stride) + size_t(col)];
    };
    auto fits = [&](int row, int col, int row_span, int col_span) {
        if (col < 0 || col + col_span > columns) return false;
        ensure(row + row_span);
        for (int r = row; r < row + row_span; ++r) {
            for (int c = col; c < col + col_span; ++c) {
                if (at(r, c)) return false;
            }
        }
        return true;
    };
    auto mark = [&](const GridItem& item) {
        ensure(item.row + item.row_span);
        for (int r = item.row; r < item.row + item.row_span; ++r) {
            for (int c = item.col; c < item.col + item.col_span; ++c) {
                at(r, c) = 1;
            }
        }
    };

    size_t count = 0;
    for (size_t fi = 0; fi < flow_count; ++fi) {
        const NodeId child = flow[fi];
        const Style& cs = frame.node(child).style;
        if (cs.grid_row < 0 && cs.grid_column < 0) continue;
        GridItem& item = items[count++];
        item.id = child;
        item.col = std::max(0, cs.grid_column);
        item.row = std::max(0, cs.grid_row);
        item.col_span = std::clamp(cs.grid_column_span, 1, columns);
        item.row_span = std::max(1, cs.grid_row_span);
        mark(item);
    }

    int cursor_row = 0;
    int cursor_col = 0;
    for (size_t fi = 0; fi < flow_count; ++fi) {
        const NodeId child = flow[fi];
        const Style& cs = frame.node(child).style;
        if (cs.grid_row >= 0 || cs.grid_column >= 0) continue;
        GridItem& item = items[count++];
        item.id = child;
        item.col_span = std::clamp(cs.grid_column_span, 1, columns);
        item.row_span = std::max(1, cs.grid_row_span);
        int row = cursor_row;
        int col = cursor_col;
        if (col + item.col_span > columns) {
            col = 0;
            ++row;
        }
        while (!fits(row, col, item.row_span, item.col_span)) {
            ++col;
            if (col + item.col_span > columns) {
                col = 0;
                ++row;
            }
        }
        item.row = row;
        item.col = col;
        mark(item);
        cursor_row = row;
        cursor_col = col + item.col_span;
        while (cursor_col >= columns) {
            cursor_col -= columns;
            ++cursor_row;
        }
    }

    out_rows = occ_rows;
    return count;
}

// Resolves one template into track sizes. Fixed tracks keep their size, auto
// tracks take their content size, and fractions split whatever is left.
void resolve_grid_tracks(const GridTemplate& tpl, float available, float gap, int count,
                         const float* auto_sizes, int auto_count, float* out) {
    for (int i = 0; i < count; ++i) out[i] = 0.0f;
    if (tpl.auto_fill > 0.0f) {
        const float total_gap = gap * float(std::max(0, count - 1));
        const float each =
            std::max(tpl.auto_fill, (available - total_gap) / float(std::max(1, count)));
        for (int i = 0; i < count; ++i) out[i] = each;
        return;
    }

    float fixed = 0.0f;
    float total_fr = 0.0f;
    for (int i = 0; i < count; ++i) {
        // CSS default: without a template a track is auto (sized by content),
        // not a fraction - a 1fr fallback collapsed auto rows to zero whenever
        // the container had no definite size to share.
        const GridTrack track =
            i < int(tpl.count) ? tpl.tracks[i] : GridTrack{GridTrack::Unit::Auto, 0.0f};
        switch (track.unit) {
            case GridTrack::Unit::Px:
                out[i] = std::max(0.0f, track.value);
                fixed += out[i];
                break;
            case GridTrack::Unit::Auto:
                out[i] = i < auto_count ? auto_sizes[i] : 0.0f;
                fixed += out[i];
                break;
            case GridTrack::Unit::Fr:
                total_fr += std::max(0.0f, track.value);
                break;
        }
    }

    const float leftover =
        std::max(0.0f, available - fixed - gap * float(std::max(0, count - 1)));
    if (total_fr <= 0.0f) return;
    for (int i = 0; i < count; ++i) {
        const GridTrack track =
            i < int(tpl.count) ? tpl.tracks[i] : GridTrack{GridTrack::Unit::Auto, 0.0f};
        if (track.unit != GridTrack::Unit::Fr) continue;
        out[i] = leftover * (std::max(0.0f, track.value) / total_fr);
    }
}

float grid_span_size(const float* tracks, int track_count, int start, int span, float gap) {
    if (start < 0 || start >= track_count || span <= 0) return 0.0f;
    const int count = std::min(span, track_count - start);
    float total = 0.0f;
    for (int i = start; i < start + count; ++i) total += tracks[i];
    if (count > 1) {
        total += gap * float(count - 1);
    }
    return total;
}

void measure_grid(Frame& frame, NodeId id, float avail_w, LayoutScratch& scratch) {
    ScratchGuard guard(scratch.arena);
    Node& node = frame.node(id);
    const Style& style = node.style;
    const float inner = std::max(0.0f, avail_w - padding_w(style));

    const int columns = grid_column_count(style, inner);
    int rows = 0;
    GridItem* items = scratch.arena.alloc<GridItem>(node.children.size());
    const size_t item_count = place_grid_items(frame, id, columns, rows, scratch, items);

    // Content sizes per auto track, from max-content widths.
    float* auto_cols = scratch.arena.alloc<float>(size_t(columns));
    for (size_t ii = 0; ii < item_count; ++ii) {
        const GridItem& item = items[ii];
        if (item.col_span != 1) continue;
        const Node& child = frame.node(item.id);
        measure(frame, item.id, inner, scratch);
        auto_cols[size_t(std::min(item.col, columns - 1))] =
            std::max(auto_cols[size_t(std::min(item.col, columns - 1))],
                     child.intrinsic_w + margin_x(child.style));
    }

    float* cols = scratch.arena.alloc<float>(size_t(columns));
    resolve_grid_tracks(style.grid_cols, inner, gap_col(style), columns, auto_cols, columns,
                        cols);

    // Row sizes from the items measured at their final column widths.
    const int row_count = std::max({rows, int(style.grid_rows.count), 1});
    float* row_sizes = scratch.arena.alloc<float>(size_t(row_count));
    for (size_t ii = 0; ii < item_count; ++ii) {
        const GridItem& item = items[ii];
        const int col = std::min(item.col, columns - 1);
        const float cell_w =
            grid_span_size(cols, columns, col, item.col_span, gap_col(style));
        measure(frame, item.id, std::max(0.0f, cell_w), scratch);
        const Node& child = frame.node(item.id);
        const float height = child.intrinsic_h + margin_y(child.style);
        const int last = std::min(item.row + item.row_span - 1, row_count - 1);
        row_sizes[last] = std::max(row_sizes[last], height);
    }
    float* grid_rows = scratch.arena.alloc<float>(size_t(row_count));
    // Intrinsic sizing: fr rows have no space to claim yet, so only fixed and
    // content rows contribute to the intrinsic height.
    resolve_grid_tracks(style.grid_rows, 0.0f, gap_row(style), row_count, row_sizes,
                        row_count, grid_rows);

    float width = gap_col(style) * float(std::max(0, columns - 1));
    for (int i = 0; i < columns; ++i) width += cols[i];
    float height = gap_row(style) * float(std::max(0, row_count - 1));
    for (int i = 0; i < row_count; ++i) height += grid_rows[i];

    node.intrinsic_w = width + padding_w(style);
    node.intrinsic_h = height + padding_h(style);
    finish_intrinsic(node, style, avail_w);
}

void arrange_grid(Frame& frame, NodeId id, Rect content, const Rect& viewport,
                  Rect containing, LayoutScratch& scratch) {
    ScratchGuard guard(scratch.arena);
    Node& node = frame.node(id);
    const Style& style = node.style;

    const int columns = grid_column_count(style, content.w);
    int rows = 0;
    GridItem* items = scratch.arena.alloc<GridItem>(node.children.size());
    const size_t item_count = place_grid_items(frame, id, columns, rows, scratch, items);

    float* auto_cols = scratch.arena.alloc<float>(size_t(columns));
    for (size_t ii = 0; ii < item_count; ++ii) {
        const GridItem& item = items[ii];
        if (item.col_span != 1) continue;
        const Node& child = frame.node(item.id);
        measure(frame, item.id, content.w, scratch);
        auto_cols[size_t(std::min(item.col, columns - 1))] =
            std::max(auto_cols[size_t(std::min(item.col, columns - 1))],
                     child.intrinsic_w + margin_x(child.style));
    }
    float* cols = scratch.arena.alloc<float>(size_t(columns));
    resolve_grid_tracks(style.grid_cols, content.w, gap_col(style), columns, auto_cols,
                        columns, cols);

    const int row_count = std::max({rows, int(style.grid_rows.count), 1});
    float* row_sizes = scratch.arena.alloc<float>(size_t(row_count));
    for (size_t ii = 0; ii < item_count; ++ii) {
        const GridItem& item = items[ii];
        const int col = std::min(item.col, columns - 1);
        const float cell_w =
            grid_span_size(cols, columns, col, item.col_span, gap_col(style));
        measure(frame, item.id, std::max(0.0f, cell_w), scratch);
        const Node& child = frame.node(item.id);
        const float height = child.intrinsic_h + margin_y(child.style);
        const int last = std::min(item.row + item.row_span - 1, row_count - 1);
        row_sizes[last] = std::max(row_sizes[last], height);
    }
    float* grid_rows = scratch.arena.alloc<float>(size_t(row_count));
    resolve_grid_tracks(style.grid_rows, content.h, gap_row(style), row_count, row_sizes,
                        row_count, grid_rows);

    float* col_pos = scratch.arena.alloc<float>(size_t(columns) + 1);
    col_pos[0] = content.x;
    for (int i = 0; i < columns; ++i) {
        col_pos[i + 1] = col_pos[i] + cols[i] + gap_col(style);
    }
    float* row_pos = scratch.arena.alloc<float>(size_t(row_count) + 1);
    row_pos[0] = content.y;
    for (int i = 0; i < row_count; ++i) {
        row_pos[i + 1] = row_pos[i] + grid_rows[i] + gap_row(style);
    }

    for (size_t ii = 0; ii < item_count; ++ii) {
        const GridItem& item = items[ii];
        const Style& cs = frame.node(item.id).style;
        const int col = std::min(item.col, columns - 1);
        const int row = std::min(item.row, row_count - 1);
        const float cell_x = col_pos[col];
        const float cell_y = row_pos[row];
        const float cell_w =
            grid_span_size(cols, columns, col, item.col_span, gap_col(style));
        const float cell_h =
            grid_span_size(grid_rows, row_count, row, item.row_span, gap_row(style));

        const Node& child = frame.node(item.id);
        float w = resolve_length(cs.width, cell_w, child.intrinsic_w);
        float h = resolve_length(cs.height, cell_h, child.intrinsic_h);
        if (cs.width.is_auto()) w = std::max(0.0f, cell_w - margin_x(cs));
        if (cs.height.is_auto()) h = std::max(0.0f, cell_h - margin_y(cs));
        w = clamp_size(w, cs, cell_w, cell_h, true);
        h = clamp_size(h, cs, cell_w, cell_h, false);

        Align align = style.align_items;
        if (cs.align_self != Align::Auto) align = cs.align_self;
        float offset_y = 0.0f;
        if (align == Align::Center) offset_y = (cell_h - h) * 0.5f;
        else if (align == Align::End) offset_y = cell_h - h;

        const Rect child_rect{cell_x + margin_or0(cs.margin.left),
                              cell_y + offset_y + margin_or0(cs.margin.top), w, h};
        arrange(frame, item.id, child_rect, containing, scratch);
    }

    // Absolutely positioned children resolve against the padding box.
    for (const NodeId child_id : node.children) {
        const Node& child = frame.node(child_id);
        if (child.style.position != PositionMode::Absolute) continue;
        const Style& cs = child.style;
        const Rect box = padding_box_of(content, content.y, style);
        const float base_w = box.w > 0.0f ? box.w : containing.w;
        const float base_h = box.h > 0.0f ? box.h : containing.h;
        float cw = resolve_length(cs.width, base_w, child.intrinsic_w);
        float ch = resolve_length(cs.height, base_h, child.intrinsic_h);
        if (cs.width.is_auto() && cs.left != kAuto && cs.right != kAuto) {
            cw = std::max(0.0f, base_w - cs.left - cs.right);
        }
        if (cs.height.is_auto() && cs.top != kAuto && cs.bottom != kAuto) {
            ch = std::max(0.0f, base_h - cs.top - cs.bottom);
        }
        float x = box.x;
        float y = box.y;
        if (cs.left != kAuto) x = box.x + cs.left;
        else if (cs.right != kAuto) x = box.x + box.w - cw - cs.right;
        if (cs.top != kAuto) y = box.y + cs.top;
        else if (cs.bottom != kAuto) y = box.y + box.h - ch - cs.bottom;
        arrange(frame, child_id, Rect{x, y, cw, ch}, containing, scratch);
    }
    (void)viewport;

    // Baseline of the box = baseline of its first in-flow child.
    node.baseline = style.padding.top + style.border_width;
    for (const NodeId child_id : node.children) {
        const Node& child = frame.node(child_id);
        if (child.style.position == PositionMode::Absolute) continue;
        node.baseline += (child.rect.y - node.rect.y) + child.baseline;
        break;
    }
}

void arrange(Frame& frame, NodeId id, Rect rect, Rect containing, LayoutScratch& scratch) {
    ScratchGuard guard(scratch.arena);
    Node& node = frame.node(id);
    const Style& style = node.style;
    // An aspect ratio fills the axis CSS leaves auto. This is what keeps an
    // image wrapper (width:100%; aspect-ratio:3/4) from collapsing to 0 height.
    if (style.aspect_ratio > 0.0f) {
        if (style.height.is_auto()) rect.h = rect.w / style.aspect_ratio;
        else if (style.width.is_auto()) rect.w = rect.h * style.aspect_ratio;
    }
    // Relative positioning offsets the painted/arranged box without changing
    // the sibling flow (the parent already assigned this slot). right/bottom
    // invert the offset, matching CSS inset semantics.
    if (style.position == PositionMode::Relative) {
        if (style.left != kAuto) rect.x += style.left;
        else if (style.right != kAuto) rect.x -= style.right;
        if (style.top != kAuto) rect.y += style.top;
        else if (style.bottom != kAuto) rect.y -= style.bottom;
    }
    // CSS transforms never reflow siblings; shifting this node's box before its
    // children are arranged moves the whole subtree, which is the same paint
    // result. Percentage translates resolve against the node's own size.
    if (style.translate_pct_x != 0.0f || style.translate_pct_y != 0.0f) {
        rect.x += rect.w * style.translate_pct_x * 0.01f;
        rect.y += rect.h * style.translate_pct_y * 0.01f;
    }
    node.rect = rect;

    if (node.kind == NodeKind::Text) {
        txt::TextProps props =
            txt::props_from_style(style, node.resolved_font_size, node.text);
        props.runs = node.runs;
        const float inner_w =
            std::max(0.0f, rect.w - style.padding.left - style.padding.right - style.border_width * 2.0f);
        const float base_x = rect.x + style.padding.left + style.border_width +
                             style.text_offset_x;
        const float base_y = rect.y + style.padding.top + style.border_width +
                             style.text_offset_y;
        // Same text, same width, same generation: a reflow only moved the box,
        // so the line layout is reused and the link boxes shift with it.
        if (node.text_layout_valid && node.text_layout_gen == frame.generation() &&
            node.text_layout_w == inner_w) {
            const float dx = base_x - node.text_layout_rect_x;
            const float dy = base_y - node.text_layout_rect_y;
            for (LinkRegion& link : node.links) {
                link.rect.x += dx;
                link.rect.y += dy;
            }
            node.text_layout_rect_x = base_x;
            node.text_layout_rect_y = base_y;
            return;
        }
        const txt::Layout& text_layout = txt::layout(node.font, props, node.text, inner_w);
        node.measured_text_w = text_layout.width;
        node.measured_text_h = text_layout.height;
        node.text_lines = int(text_layout.lines.size());
        node.text_last_line_h = text_layout.line_height;
        node.text_last_line_x = 0.0f;
        node.text_last_line_y = 0.0f;
        node.text_last_line_w = 0.0f;
        if (!text_layout.lines.empty()) {
            const txt::Line& last = text_layout.lines.back();
            float line_x = base_x - rect.x;
            if (style.text_align == TextAlign::Center) {
                line_x += (inner_w - last.width) * 0.5f;
            } else if (style.text_align == TextAlign::End) {
                line_x += inner_w - last.width;
            }
            node.text_last_line_x = line_x;
            node.text_last_line_w = last.width;
            node.text_last_line_y =
                (base_y - rect.y) +
                float(text_layout.lines.size() - 1) * text_layout.line_height;
        }
        node.baseline = style.padding.top + style.border_width +
                        (text_layout.lines.empty() ? 0.0f : text_layout.lines[0].baseline);
        node.text_layout_valid = true;
        node.text_layout_gen = frame.generation();
        node.text_layout_w = inner_w;
        node.text_layout_rect_x = base_x;
        node.text_layout_rect_y = base_y;

        // Inline links need window-space hit boxes. They are produced here, not
        // in the renderer, so input can query them before/without painting.
        node.links.clear();
        for (size_t i = 0; i < text_layout.lines.size(); ++i) {
            const txt::Line& line = text_layout.lines[i];
            float x = base_x;
            if (style.text_align == TextAlign::Center) {
                x += (inner_w - line.width) * 0.5f;
            } else if (style.text_align == TextAlign::End) {
                x += inner_w - line.width;
            }
            for (const txt::LineSpan& span : line.spans) {
                if (span.run >= props.runs.size()) continue;
                const TextRun& run = props.runs[span.run];
                if (!run.link || run.href.empty() || span.width <= 0.0f) continue;
                node.links.push_back(LinkRegion{
                    Rect{x + span.x, base_y + float(i) * text_layout.line_height, span.width,
                         text_layout.line_height},
                    run.href, id});
            }
        }
        return;
    }

    const Rect viewport{
        rect.x + style.padding.left + style.border_width,
        rect.y + style.padding.top + style.border_width,
        std::max(0.0f, rect.w - padding_w(style)),
        std::max(0.0f, rect.h - padding_h(style)),
    };
    Rect content = viewport;
    // The box an absolute descendant resolves against: the nearest ancestor
    // that actually has a size on each axis (a browser uses the nearest
    // positioned one, which is usually the same box).
    Rect child_containing = containing;
    child_containing.x = content.x;
    child_containing.y = content.y;
    if (content.w > 0.0f) child_containing.w = content.w;
    if (content.h > 0.0f) child_containing.h = content.h;

    const float gutter = std::min(scroll_gutter(style), viewport.w);
    if (gutter > 0.0f) {
        if (style.scroll.side == ScrollbarSide::Right) {
            content.w = std::max(0.0f, content.w - gutter);
        } else {
            content.x += gutter;
            content.w = std::max(0.0f, content.w - gutter);
        }
    }
    const float h_lane = std::min(scroll_gutter_x(style), viewport.h);
    if (h_lane > 0.0f) content.h = std::max(0.0f, content.h - h_lane);

    const bool block = style.display == Display::Block;
    if (style.display == Display::Grid) {
        arrange_grid(frame, id, content, viewport, child_containing, scratch);
        return;
    }
    if (!block && style.wrap == FlexWrap::Wrap) {
        arrange_wrapped(frame, id, content, viewport, child_containing, scratch);
        return;
    }

    const bool row = !block && style.direction == FlexDirection::Row;

    const size_t flow_capacity = node.children.size();
    NodeId* flow = scratch.arena.alloc<NodeId>(flow_capacity);
    size_t flow_count = 0;
    for (const NodeId child : node.children) {
        if (frame.node(child).style.position != PositionMode::Absolute) {
            flow[flow_count++] = child;
        }
    }
    order_flow(frame, flow, flow_count);

    const float avail_main = row ? content.w : content.h;
    const float avail_cross = row ? content.h : content.w;

    float* bases = scratch.arena.alloc<float>(flow_count);
    float* crosses = scratch.arena.alloc<float>(flow_count);
    FlexItem* items = scratch.arena.alloc<FlexItem>(flow_count);

    // A column knows its final width before its final height. Re-measure every
    // child at that width so wrapped text contributes its real line count to
    // the main axis; otherwise a label measured at the wide provisional width
    // keeps a one-line height and the next sibling is drawn over its new lines.
    if (!row) {
        for (size_t i = 0; i < flow_count; ++i) {
            const NodeId child_id = flow[i];
            const Node& child = frame.node(child_id);
            const Style& cs = child.style;

            Align align = style.align_items;
            if (cs.align_self != Align::Auto) align = cs.align_self;

            float cross = resolve_length(cs.width, avail_cross, child.intrinsic_w);
            // Block boxes fill their line whatever align-items says; Fit
            // (shrink-to-content) opts out of cross-axis stretching.
            if ((block || align == Align::Stretch) && !cs.width.is_definite() &&
                !cs.width.is_fit()) {
                cross = std::max(0.0f, avail_cross - cross_margin(cs, row));
            }
            // min_w/max_w are constraints, not hints: a child that is wider
            // than the viewport is what gives a horizontal scroll something
            // to scroll, so the clamp may push the cross size past avail.
            cross = clamp_size(cross, cs, avail_cross, avail_main, true);
            // Re-measure at the width the child will actually be arranged at.
            // Stretching an auto-width block changes how its text wraps, and a
            // stale one-line height is exactly what makes the next sibling
            // paint on top of it.
            measure(frame, child_id, cross, scratch, avail_main);
            crosses[i] = cross;
        }
    }

    for (size_t i = 0; i < flow_count; ++i) {
        const Node& child = frame.node(flow[i]);
        const Style& cs = child.style;

        const float raw_base =
            row ? resolve_length(cs.width, avail_main, child.intrinsic_w)
                : (height_behaves_auto(node, cs)
                       ? child.intrinsic_h
                       : resolve_length(cs.height, avail_main, child.intrinsic_h));
        FlexItem& item = items[i];
        item.id = flow[i];
        item.base = clamp_size(apply_flex_basis(raw_base, cs, avail_main), cs,
                               avail_main, avail_main, row);
        item.grow = cs.grow;
        item.shrink = child.resizable ? 0.0f : cs.shrink;
        item.margin = main_margin(cs, row);
        item.floor = resolve_length(row ? cs.min_w : cs.min_h, avail_main, 0.0f);
    }

    // Shared sizing pass (P1.2): grow when there is slack; CSS-compatible
    // shrink for every flex item when content overflows, except scroll
    // containers (which keep their natural content size) and block flow.
    const FlexLineResult sizing =
        resolve_flex_line(items, flow_count, avail_main, main_gap(style, row),
                          !block && !style.scroll.enabled);
    for (size_t i = 0; i < flow_count; ++i) bases[i] = items[i].base;
    const float total = sizing.total;
    const float total_grow = sizing.total_grow;
    const float free_space = sizing.free;
    if (!block && !style.scroll.enabled) {
        log_layout_overflow(id, sizing, items, flow_count);
    }
    // Short content in an auto_bottom viewport sits at the bottom (Discord's
    // chat does) instead of at the top.
    float cursor = (!row && style.scroll.enabled && style.scroll.auto_bottom && free_space > 0.0f)
                       ? free_space
                       : 0.0f;
    float extra_gap = 0.0f;

    // Scroll is vertical: content keeps its natural main-axis size and is
    // shifted by a pixel offset inside the fixed viewport. The clamp lives
    // here so a resize or a shorter tree can never leave a stale offset.
    if (!row && style.scroll.enabled) {
        node.scroll_content_h = total;
        node.scroll_max = std::max(0.0f, total - avail_main);

        node.scroll_offset = style.scroll.auto_bottom
            ? node.scroll_max
            : std::clamp(node.scroll_offset, 0.0f, node.scroll_max);

        const float inset = std::clamp(style.scroll.inset, 0.0f,
                                       std::min(viewport.w, viewport.h) * 0.5f);
        const float bar_w = std::clamp(style.scroll.width, 1.0f,
                                       std::max(1.0f, viewport.w - inset * 2.0f));
        const float track_h = std::max(0.0f, viewport.h - inset * 2.0f);
        const float bar_x = style.scroll.side == ScrollbarSide::Right
                                ? viewport.x + viewport.w - inset - bar_w
                                : viewport.x + inset;
        node.scrollbar_track = Rect{bar_x, viewport.y + inset, bar_w, track_h};

        float thumb_h = track_h;
        if (node.scroll_content_h > 0.0f) {
            thumb_h = track_h * std::clamp(avail_main / node.scroll_content_h, 0.0f, 1.0f);
        }
        thumb_h = std::clamp(std::max(thumb_h, style.scroll.min_thumb), 0.0f, track_h);
        const float travel = std::max(0.0f, track_h - thumb_h);
        const float progress = node.scroll_max > 0.0f ? node.scroll_offset / node.scroll_max : 0.0f;
        node.scrollbar_thumb =
            Rect{bar_x, node.scrollbar_track.y + progress * travel, bar_w, thumb_h};

        switch (style.scroll.mode) {
            case ScrollbarMode::Hidden: node.scrollbar_visible = false; break;
            case ScrollbarMode::Always: node.scrollbar_visible = true; break;
            case ScrollbarMode::Hover:
                node.scrollbar_visible = node.scroll_max > 0.0f;
                break;
            case ScrollbarMode::Auto:
            default: node.scrollbar_visible = node.scroll_max > 0.0f; break;
        }

        // The cross axis mirrors the main one: content keeps its natural width
        // and the bar at the bottom reaches whatever overflows the viewport.
        float content_cross = 0.0f;
        if (style.scroll.axis != ScrollAxis::Vertical) {
            for (size_t i = 0; i < flow_count; ++i) {
                content_cross = std::max(
                    content_cross,
                    crosses[i] + cross_margin(frame.node(flow[i]).style, row));
            }
        }
        node.scroll_content_w = content_cross;
        node.scroll_max_x = std::max(0.0f, content_cross - avail_cross);
        node.scroll_offset_x = std::clamp(node.scroll_offset_x, 0.0f, node.scroll_max_x);

        const float inset_x = std::clamp(style.scroll.inset, 0.0f,
                                         std::min(viewport.w, viewport.h) * 0.5f);
        const float bar_h = std::clamp(style.scroll.width, 1.0f,
                                       std::max(1.0f, viewport.h - inset_x * 2.0f));
        const float track_w = std::max(0.0f, viewport.w - inset_x * 2.0f);
        node.scrollbar_x_track = Rect{viewport.x + inset_x,
                                      viewport.y + viewport.h - inset_x - bar_h, track_w, bar_h};

        float thumb_w = track_w;
        if (node.scroll_content_w > 0.0f) {
            thumb_w = track_w * std::clamp(avail_cross / node.scroll_content_w, 0.0f, 1.0f);
        }
        thumb_w = std::clamp(std::max(thumb_w, style.scroll.min_thumb), 0.0f, track_w);
        const float travel_x = std::max(0.0f, track_w - thumb_w);
        const float progress_x =
            node.scroll_max_x > 0.0f ? node.scroll_offset_x / node.scroll_max_x : 0.0f;
        node.scrollbar_x_thumb = Rect{node.scrollbar_x_track.x + progress_x * travel_x,
                                      node.scrollbar_x_track.y, thumb_w, bar_h};

        switch (bamboo::horizontal_scrollbar_mode(style.scroll)) {
            case ScrollbarMode::Hidden: node.scrollbar_x_visible = false; break;
            case ScrollbarMode::Always: node.scrollbar_x_visible = true; break;
            case ScrollbarMode::Hover:
                node.scrollbar_x_visible = node.scroll_max_x > 0.0f;
                break;
            case ScrollbarMode::Auto:
            case ScrollbarMode::Inherit:
            default: node.scrollbar_x_visible = node.scroll_max_x > 0.0f; break;
        }
        sync_scroll_targets(node);
    } else {
        node.scroll_content_h = 0.0f;
        node.scroll_max = 0.0f;
        node.scroll_offset = 0.0f;
        node.scroll_target = 0.0f;
        node.scroll_animating = false;
        node.scrollbar_visible = false;
        node.scrollbar_track = Rect{};
        node.scrollbar_thumb = Rect{};
        node.scroll_content_w = 0.0f;
        node.scroll_max_x = 0.0f;
        node.scroll_offset_x = 0.0f;
        node.scroll_target_x = 0.0f;
        node.scroll_animating_x = false;
        node.scrollbar_x_visible = false;
        node.scrollbar_x_track = Rect{};
        node.scrollbar_x_thumb = Rect{};
    }

    // Grow and shrink were already applied by the shared sizing pass. Here we
    // only distribute leftover slack with justify-content when no item grew.
    if (free_space > 0.0f && total_grow <= 0.0f) {
        switch (style.justify) {
            case Justify::Center: cursor = free_space * 0.5f; break;
            case Justify::End: cursor = free_space; break;
            case Justify::SpaceBetween:
                if (flow_count > 1) extra_gap = free_space / float(flow_count - 1);
                break;
            case Justify::SpaceAround:
                if (flow_count > 0) {
                    extra_gap = free_space / float(flow_count);
                    cursor = extra_gap * 0.5f;
                }
                break;
            default: break;
        }
    }

    // A row learns its children's final widths only after flex growth/shrink.
    // Measure again at those widths before resolving cross-axis heights.
    if (row) {
        for (size_t i = 0; i < flow_count; ++i) {
            const NodeId child_id = flow[i];
            measure(frame, child_id, bases[i], scratch, avail_cross);
            const Node& child = frame.node(child_id);
            const Style& cs = child.style;

            Align align = style.align_items;
            if (cs.align_self != Align::Auto) align = cs.align_self;

            float cross = height_behaves_auto(node, cs)
                              ? child.intrinsic_h
                              : resolve_length(cs.height, avail_cross, child.intrinsic_h);
            if (align == Align::Stretch && !cs.height.is_fit() &&
                (!cs.height.is_definite() || height_behaves_auto(node, cs))) {
                cross = std::max(0.0f, avail_cross - cross_margin(cs, row));
            }
            crosses[i] = cross;
        }
    }

    if (!row && style.scroll.enabled) cursor -= node.scroll_offset;

    const float content_y = content.y - (row ? 0.0f : node.scroll_offset);
    // Horizontal scroll shifts the whole content box, so flow and absolute
    // children move together instead of each carrying its own offset.
    if (!row && style.scroll.enabled) content.x -= node.scroll_offset_x;
    Rect* placed = scratch.arena.alloc<Rect>(flow_count);
    float* placed_ends = scratch.arena.alloc<float>(flow_count);
    size_t placed_count = 0;

    // Auto margins absorb free space before justify-content (CSS). A margin of
    // kAuto is a request for slack, not a real inset, so it never adds to the
    // box sums above.
    float* lead = scratch.arena.alloc<float>(flow_count);
    float* trail = scratch.arena.alloc<float>(flow_count);
    int auto_count = 0;
    for (size_t i = 0; i < flow_count; ++i) {
        const Style& cs = frame.node(flow[i]).style;
        lead[i] = row ? margin_or0(cs.margin.left) : margin_or0(cs.margin.top);
        trail[i] = row ? margin_or0(cs.margin.right) : margin_or0(cs.margin.bottom);
        if (row ? auto_margin(cs.margin.left) : auto_margin(cs.margin.top)) ++auto_count;
        if (row ? auto_margin(cs.margin.right) : auto_margin(cs.margin.bottom)) ++auto_count;
    }
    if (auto_count > 0 && free_space > 0.0f && total_grow <= 0.0f) {
        const float share = free_space / float(auto_count);
        for (size_t i = 0; i < flow_count; ++i) {
            const Style& cs = frame.node(flow[i]).style;
            if (row ? auto_margin(cs.margin.left) : auto_margin(cs.margin.top)) lead[i] += share;
            if (row ? auto_margin(cs.margin.right) : auto_margin(cs.margin.bottom)) trail[i] += share;
        }
        cursor = 0.0f;
        extra_gap = 0.0f;
    }

    Rect* child_rects = scratch.arena.alloc<Rect>(flow_count);
    bool any_baseline = false;
    for (size_t i = 0; i < flow_count; ++i) {
        const NodeId child_id = flow[i];
        const Style& cs = frame.node(child_id).style;

        Align align = style.align_items;
        if (cs.align_self != Align::Auto) align = cs.align_self;
        if (row && align == Align::Baseline) any_baseline = true;

        float cross = crosses[i];
        const bool cross_fit = row ? cs.height.is_fit() : cs.width.is_fit();
        const bool cross_definite =
            row ? (cs.height.is_definite() && !height_behaves_auto(node, cs))
                : cs.width.is_definite();
        if (align == Align::Stretch && !cross_definite && !cross_fit) {
            cross = std::max(0.0f, avail_cross - cross_margin(cs, row));
        }
        if (!row) cross = clamp_size(cross, cs, avail_cross, avail_main, true);

        float offset = 0.0f;
        const float cross_free = avail_cross - cross - cross_margin(cs, row);
        // Auto margins on the cross axis centre the item instead of aligning it.
        const bool cross_auto =
            row ? (auto_margin(cs.margin.top) || auto_margin(cs.margin.bottom))
                : (auto_margin(cs.margin.left) || auto_margin(cs.margin.right));
        if (cross_auto) {
            offset = cross_free * 0.5f;
        } else {
            switch (align) {
                case Align::Center: offset = cross_free * 0.5f; break;
                case Align::End: offset = cross_free; break;
                default: offset = 0.0f; break;
            }
        }

        Rect child_rect;
        if (row) {
            child_rect.x = content.x + cursor + lead[i];
            child_rect.y = content.y + offset + margin_or0(cs.margin.top);
            child_rect.w = bases[i];
            child_rect.h = cross;
        } else {
            child_rect.x = content.x + offset + margin_or0(cs.margin.left);
            child_rect.y = content.y + cursor + lead[i];
            child_rect.w = cross;
            child_rect.h = bases[i];
        }

        if (frame.node(child_id).resizable) {
            if (style.width.is_definite()) child_rect.w = std::min(child_rect.w, content.w);
            if (style.height.is_definite()) child_rect.h = std::min(child_rect.h, content.h);
        }

        // A child whose height came from the container (stretch across a row,
        // grow or a definite basis down a column) has a definite height even
        // when its own style says auto: percentage heights inside it must
        // resolve against it instead of falling back to their content. The
        // flag propagates top-down, so it is settled before the node is
        // arranged and its own children are measured.
        {
            const bool parent_definite =
                style.height.is_definite() || node.height_filled;
            bool filled = false;
            if (parent_definite) {
                // Across a row the cross axis is height, so stretch fills it.
                // Down a column only grow (when it actually has slack to
                // distribute) or a definite basis hands the item a height.
                filled = row ? (align == Align::Stretch)
                             : ((cs.grow > 0.0f && free_space > 0.0f) ||
                                cs.flex_basis.is_definite());
            }
            frame.node(child_id).height_filled = filled;
        }

        float shifted = 0.0f;
        if (cs.overlap == Overlap::Avoid) {
            bool collision = true;
            int guard = 0;
            while (collision && guard++ < int(placed_count) + 2) {
                collision = false;
                for (size_t pi = first_overlap_candidate(
                         placed_ends, placed_count, row ? child_rect.x : child_rect.y);
                     pi < placed_count; ++pi) {
                    const Rect& previous = placed[pi];
                    if (!overlaps(child_rect, previous)) continue;
                    const float delta = row
                                            ? previous.x + previous.w + main_gap(style, row) - child_rect.x
                                            : previous.y + previous.h + main_gap(style, row) - child_rect.y;
                    const float move = std::max(delta, 0.0f);
                    if (move <= 0.0f) continue;
                    if (row) child_rect.x += move;
                    else child_rect.y += move;
                    shifted += move;
                    collision = true;
                    break;
                }
            }
            const float placed_end = row ? child_rect.x + child_rect.w : child_rect.y + child_rect.h;
            placed_ends[placed_count] =
                placed_count > 0 ? std::max(placed_ends[placed_count - 1], placed_end) : placed_end;
            placed[placed_count++] = child_rect;
        }

        child_rects[i] = child_rect;
        cursor += shifted + lead[i] + bases[i] + trail[i] + main_gap(style, row) + extra_gap;
    }

    for (size_t i = 0; i < flow_count; ++i) {
        arrange(frame, flow[i], child_rects[i], child_containing, scratch);
    }

    // Baseline alignment: arrange once, line the first baselines up, and
    // re-arrange only the items that actually move.
    if (row && any_baseline) {
        float max_baseline = -std::numeric_limits<float>::max();
        for (size_t i = 0; i < flow_count; ++i) {
            const Style& cs = frame.node(flow[i]).style;
            Align align = style.align_items;
            if (cs.align_self != Align::Auto) align = cs.align_self;
            if (align != Align::Baseline) continue;
            max_baseline = std::max(max_baseline, child_rects[i].y + frame.node(flow[i]).baseline);
        }
        for (size_t i = 0; i < flow_count; ++i) {
            const Style& cs = frame.node(flow[i]).style;
            Align align = style.align_items;
            if (cs.align_self != Align::Auto) align = cs.align_self;
            if (align != Align::Baseline) continue;
            const float delta = max_baseline - (child_rects[i].y + frame.node(flow[i]).baseline);
            if (std::abs(delta) < 0.01f) continue;
            child_rects[i].y += delta;
            arrange(frame, flow[i], child_rects[i], child_containing, scratch);
        }
    }


    // Baseline of the box = baseline of its first in-flow child.
    node.baseline = style.padding.top + style.border_width;
    for (const NodeId child_id : node.children) {
        const Node& child = frame.node(child_id);
        if (child.style.position == PositionMode::Absolute) continue;
        node.baseline += (child.rect.y - node.rect.y) + child.baseline;
        break;
    }

    // Absolutely positioned children.
    for (const NodeId child_id : node.children) {
        const Node& child = frame.node(child_id);
        if (child.style.position != PositionMode::Absolute) continue;
        const Style& cs = child.style;

        // CSS resolves an absolute box against its containing block's padding
        // box, which is usually bigger than the parent content rect. When the
        // parent has no size on an axis (an auto wrapper), the nearest sized
        // ancestor keeps percentages meaningful instead of collapsing to 0.
        const Rect box = padding_box_of(content, content_y, style);
        const float base_w = box.w > 0.0f ? box.w : containing.w;
        const float base_h = box.h > 0.0f ? box.h : containing.h;

        float cw = resolve_length(cs.width, base_w, child.intrinsic_w);
        float ch = resolve_length(cs.height, base_h, child.intrinsic_h);

        // An absolute box's height is resolved numerically here, so its
        // descendants may resolve percentages against it.
        frame.node(child_id).height_filled =
            cs.height.is_definite() || cs.top != kAuto || cs.bottom != kAuto;

        // Both edges given and no explicit size: span them. A modal scrim
        // covers its parent without knowing its size, and the edges answer what
        // a percentage alone cannot (the parent's padding included).
        if (cs.width.is_auto() && cs.left != kAuto && cs.right != kAuto) {
            cw = std::max(0.0f, base_w - cs.left - cs.right);
        }
        if (cs.height.is_auto() && cs.top != kAuto && cs.bottom != kAuto) {
            ch = std::max(0.0f, base_h - cs.top - cs.bottom);
        }

        float x = box.x;
        float y = box.y;
        if (cs.left != kAuto) x = box.x + cs.left;
        else if (cs.right != kAuto) x = box.x + box.w - cw - cs.right;
        if (cs.top != kAuto) y = box.y + cs.top;
        else if (cs.bottom != kAuto) y = box.y + box.h - ch - cs.bottom;

        arrange(frame, child_id, Rect{x, y, cw, ch}, child_containing, scratch);
    }
}

} // namespace

void compute(Frame& frame, NodeId root, float width, float height, float scale) {
    (void)scale;
    if (root == kInvalidNode) return;

    resolve_inheritance(frame, root);

    // The measure cache is per tree generation: a reflow (scroll, sibling
    // resize) reuses it, while a rebuild - or any compute() on a frame whose
    // nodes changed since the last measurement - invalidates it.
    if (frame.measured_generation() != frame.generation() ||
        frame.measured_node_count() != frame.node_count()) {
        for (NodeId id = 0; id < frame.node_count(); ++id) frame.node(id).measure_valid = false;
        frame.set_measured_generation(frame.generation());
        frame.set_measured_node_count(frame.node_count());
    }

    // The root fills the viewport, so it counts as a definite-height
    // container even when its style is auto.
    frame.node(root).height_filled = true;
    LayoutScratch& scratch = layout_scratch();
    scratch.arena.reset();
    measure(frame, root, width, scratch);
    scratch.arena.reset();
    arrange(frame, root, Rect{0.0f, 0.0f, width, height},
            Rect{0.0f, 0.0f, width, height}, scratch);
    // Post-layout hooks see final boxes (terminals derive their grid from the
    // area the frame actually gave them). They run after arrange, so a hook
    // that schedules a repaint cannot invalidate this pass.
    for (NodeId id = 0; id < frame.node_count(); ++id) {
        Node& node = frame.node(id);
        if (node.on_layout) node.on_layout(node.rect);
        node.layout_dirty = false;
    }
    frame.bump_layout_epoch();
}

void resolve_inheritance(Frame& frame, NodeId root) {
    if (root == kInvalidNode) return;
    inherit_text(frame, root, txt::default_font(), Theme::current().font_size,
                 Theme::current().fg);
}

void run_layout_hooks(Frame& frame, NodeId root) {
    (void)root;
    for (NodeId id = 0; id < NodeId(frame.node_count()); ++id) {
        Node& node = frame.node(id);
        if (node.on_layout) node.on_layout(node.rect);
    }
}

bool relayout_subtree(Frame& frame, NodeId root, float scale) {
    (void)scale;
    if (root == kInvalidNode || root >= frame.node_count()) return false;
    Node& node = frame.node(root);
    const Rect box = node.rect;
    if (box.w <= 0.0f && box.h <= 0.0f) return false;
    invalidate_measure_subtree(frame, root);
    LayoutScratch& scratch = layout_scratch();
    scratch.arena.reset();
    measure(frame, root, box.w, scratch, box.h);
    scratch.arena.reset();
    arrange(frame, root, box, box, scratch);
    frame.bump_layout_epoch();
    return true;
}

namespace {

void collect_dirty_nodes(Frame& frame, NodeId id, std::vector<NodeId>& out) {
    Node& node = frame.node(id);
    if (node.layout_dirty) out.push_back(id);
    for (const NodeId child : node.children) collect_dirty_nodes(frame, child, out);
}

void clear_dirty_subtree(Frame& frame, NodeId id) {
    Node& node = frame.node(id);
    node.layout_dirty = false;
    for (const NodeId child : node.children) clear_dirty_subtree(frame, child);
}

void run_hooks_subtree(Frame& frame, NodeId id) {
    Node& node = frame.node(id);
    if (node.on_layout) node.on_layout(node.rect);
    for (const NodeId child : node.children) run_hooks_subtree(frame, child);
}

} // namespace

bool relayout_animated_node(Frame& frame, NodeId id, float scale) {
    (void)scale;
    if (id >= frame.node_count() || frame.root() == kInvalidNode) return false;
    if (frame.measured_generation() != frame.generation() ||
        frame.measured_node_count() != frame.node_count()) {
        return false;
    }
    Node& node = frame.node(id);
    const Style& style = node.style;
    const CssBaseLayout& base = node.css_layout_base;
    Rect box = node.rect;
    Rect parent_content{};
    const bool has_parent = node.parent != kInvalidNode && node.parent < frame.node_count();
    if (has_parent) {
        const Node& parent = frame.node(node.parent);
        parent_content.x = parent.rect.x + parent.style.padding.left + parent.style.border_width;
        parent_content.y = parent.rect.y + parent.style.padding.top + parent.style.border_width;
        parent_content.w = std::max(0.0f, parent.rect.w - parent.style.padding.left -
                                             parent.style.padding.right -
                                             parent.style.border_width * 2.0f);
        parent_content.h = std::max(0.0f, parent.rect.h - parent.style.padding.top -
                                             parent.style.padding.bottom -
                                             parent.style.border_width * 2.0f);
    } else {
        parent_content = Rect{0.0f, 0.0f, frame.viewport().w, frame.viewport().h};
        if (node.style.width.is_auto() && box.w <= 0.0f) box.w = frame.viewport().w;
        if (node.style.height.is_auto() && box.h <= 0.0f) box.h = frame.viewport().h;
    }
    const float ref_w = parent_content.w > 0.0f ? parent_content.w : box.w;
    const float ref_h = parent_content.h > 0.0f ? parent_content.h : box.h;

    const Rect base_rect = base.valid ? base.base_rect : box;
    const float base_w = base.valid ? resolve_length(base.width, ref_w, base_rect.w)
                                    : base_rect.w;
    const float base_h = base.valid ? resolve_length(base.height, ref_h, base_rect.h)
                                    : base_rect.h;
    const Edges base_margin = base.valid ? base.margin : style.margin;
    const float base_left_edge = base.valid ? base.left : style.left;
    const float base_top_edge = base.valid ? base.top : style.top;
    const float base_right_edge = base.valid ? base.right : style.right;
    const float base_bottom_edge = base.valid ? base.bottom : style.bottom;

    const float new_w = resolve_length(style.width, ref_w, base_w);
    const float new_h = resolve_length(style.height, ref_h, base_h);

    invalidate_measure_subtree(frame, id);
    LayoutScratch& scratch = layout_scratch();
    scratch.arena.reset();
    measure(frame, id, ref_w, scratch);
    float box_w = style.width.is_auto() ? base_rect.w : new_w;
    float box_h = style.height.is_auto() ? std::max(0.0f, node.intrinsic_h) : new_h;
    if (box_w <= 0.0f) box_w = base_rect.w;
    if (box_h <= 0.0f && !style.height.is_auto()) box_h = base_rect.h;

    float x = base_rect.x;
    float y = base_rect.y;
    const float margin_dx = style.margin.left - base_margin.left;
    const float margin_dy = style.margin.top - base_margin.top;
    const bool positional_anim =
        style.position == PositionMode::Absolute ||
        style.margin.top != base_margin.top || style.margin.right != base_margin.right ||
        style.margin.bottom != base_margin.bottom || style.margin.left != base_margin.left ||
        style.left != base_left_edge || style.right != base_right_edge ||
        style.top != base_top_edge || style.bottom != base_bottom_edge;
    if (!positional_anim) {
        // Keep the position the parent/scroll currently assigned; only the
        // animated size/spacing inside the subtree changes.
        x = box.x;
        y = box.y;
    } else {
        x += margin_dx;
        y += margin_dy;
    }
    if (style.position == PositionMode::Absolute) {
        x = parent_content.x + margin_dx;
        y = parent_content.y + margin_dy;
        if (style.left != kAuto) x = parent_content.x + style.left + style.margin.left;
        else if (style.right != kAuto)
            x = parent_content.x + parent_content.w - box_w - style.right - style.margin.right;
        if (style.top != kAuto) y = parent_content.y + style.top + style.margin.top;
        else if (style.bottom != kAuto)
            y = parent_content.y + parent_content.h - box_h - style.bottom - style.margin.bottom;
    } else {
        const float cur_rel_x = style.left != kAuto ? style.left
                                : (style.right != kAuto ? -style.right : 0.0f);
        const float base_rel_x = base_left_edge != kAuto ? base_left_edge
                                 : (base_right_edge != kAuto ? -base_right_edge : 0.0f);
        const float cur_rel_y = style.top != kAuto ? style.top
                                : (style.bottom != kAuto ? -style.bottom : 0.0f);
        const float base_rel_y = base_top_edge != kAuto ? base_top_edge
                                 : (base_bottom_edge != kAuto ? -base_bottom_edge : 0.0f);
        x += (cur_rel_x - base_rel_x) - cur_rel_x;
        y += (cur_rel_y - base_rel_y) - cur_rel_y;
    }
    const Rect new_box{x, y, box_w, box_h};
    scratch.arena.reset();
    arrange(frame, id, new_box, Rect{0.0f, 0.0f, frame.viewport().w, frame.viewport().h},
            scratch);
    run_hooks_subtree(frame, id);
    frame.bump_layout_epoch();
    return true;
}

bool relayout_dirty(Frame& frame, NodeId root, float scale) {
    (void)scale;
    if (root == kInvalidNode) root = frame.root();
    if (root == kInvalidNode || root >= frame.node_count()) return false;
    // The contract requires an already measured frame in the same generation
    // and shape: non-dirty subtrees keep their memo/geometry from that pass.
    if (frame.measured_generation() != frame.generation() ||
        frame.measured_node_count() != frame.node_count()) {
        return false;
    }

    static thread_local std::vector<NodeId> dirty;
    static thread_local std::vector<NodeId> candidates;
    static thread_local std::vector<NodeId> roots;
    dirty.clear();
    candidates.clear();
    roots.clear();
    collect_dirty_nodes(frame, root, dirty);
    if (dirty.empty()) return false;

    static thread_local std::vector<NodeId> animated_roots;
    animated_roots.clear();
    for (const NodeId dirty_id : dirty) {
        Node& dirty_node = frame.node(dirty_id);
        if (dirty_node.css_layout_base.valid) {
            animated_roots.push_back(dirty_id);
            continue;
        }
        NodeId candidate = kInvalidNode;
        NodeId cur = dirty_id;
        while (cur != kInvalidNode && cur < frame.node_count()) {
            const Node& node = frame.node(cur);
            if (node.style.width.is_definite() && node.style.height.is_definite()) {
                candidate = cur;
                break;
            }
            if (cur == root) break;
            const NodeId parent = node.parent;
            if (parent == kInvalidNode || parent >= frame.node_count()) break;
            cur = parent;
        }
        if (candidate == kInvalidNode) return false;
        candidates.push_back(candidate);
    }

    // Keep only topmost roots (preorder: an ancestor covers its descendants).
    for (const NodeId candidate : candidates) {
        bool covered = false;
        for (const NodeId existing : roots) {
            for (NodeId cur = candidate; cur != kInvalidNode;
                 cur = frame.node(cur).parent) {
                if (cur == existing) {
                    covered = true;
                    break;
                }
                if (cur == root) break;
            }
            if (covered) break;
        }
        if (!covered) roots.push_back(candidate);
    }

    for (const NodeId candidate : roots) {
        const Rect box = frame.node(candidate).rect;
        if (box.w <= 0.0f && box.h <= 0.0f) return false;
    }

    resolve_inheritance(frame, root);
    clear_dirty_subtree(frame, root);
    for (const NodeId animated : animated_roots) {
        if (!relayout_animated_node(frame, animated, scale)) return false;
    }
    LayoutScratch& scratch = layout_scratch();
    for (const NodeId candidate : roots) {
        const Rect box = frame.node(candidate).rect;
        invalidate_measure_subtree(frame, candidate);
        scratch.arena.reset();
        measure(frame, candidate, box.w, scratch, box.h);
        scratch.arena.reset();
        arrange(frame, candidate, box, box, scratch);
        run_hooks_subtree(frame, candidate);
    }
    frame.bump_layout_epoch();
    return true;
}

bool set_scroll_offset(Frame& frame, NodeId id, float offset, float offset_x) {
    if (id >= frame.node_count()) return false;
    Node& node = frame.node(id);
    if (!node.style.scroll.enabled) return false;

    const float next = std::clamp(offset, 0.0f, node.scroll_max);
    const float next_x =
        node.scroll_max_x > 0.0f ? std::clamp(offset_x, 0.0f, node.scroll_max_x)
                                 : node.scroll_offset_x;
    if (next == node.scroll_offset && next_x == node.scroll_offset_x) {
        if (!node.scroll_animating) node.scroll_target = node.scroll_offset;
        if (!node.scroll_animating_x) node.scroll_target_x = node.scroll_offset_x;
        return false;
    }

    // The content moves the opposite way the offset grows.
    shift_subtree(frame, id, node.scroll_offset_x - next_x, node.scroll_offset - next);
    // Rects moved, so every consumer keyed on the layout epoch must rebuild:
    // the input bounds index prunes hit-testing by subtree bounds, and the
    // renderer's blur fingerprint folds the epoch in. Without this a scrolled
    // list keeps answering hover/clicks for the rows that USED to be under
    // the pointer - the further the scroll, the deader the items.
    frame.bump_layout_epoch();
    node.scroll_offset = next;
    node.scroll_offset_x = next_x;
    update_scrollbars(node);
    if (!node.scroll_animating) node.scroll_target = node.scroll_offset;
    if (!node.scroll_animating_x) node.scroll_target_x = node.scroll_offset_x;
    // Call in place without copying the std::function/captures: scroll
    // followers run every glide frame and may capture host props. By
    // contract an on_scroll handler only adjusts existing nodes/state and
    // must not rebuild the frame.
    if (node.on_scroll) {
        node.on_scroll(node.scroll_offset, node.scroll_offset_x, node.scroll_max,
                       node.scroll_max_x);
    }
    return true;
}

bool step_scroll(Frame& frame, float dt_seconds) {
    if (!(dt_seconds > 0.0f)) return false;
    // ~65 ms time constant: the viewport covers 63% of the remaining distance
    // in that time and settles in roughly four of them, which reads as a smooth
    // glide instead of a per-notch jump. The speed cap keeps a big flick from
    // teleporting across a long list.
    constexpr float kTau = 0.055f;
    constexpr float kMaxSpeed = 9000.0f;
    constexpr float kSnap = 0.4f;
    const float ease = 1.0f - std::exp(-dt_seconds / kTau);
    const float cap = kMaxSpeed * dt_seconds;

    // Keep every glide step on whole logical pixels. The renderer can then
    // translate the retained scene by an integer delta, so glyphs and their
    // backgrounds are copied together instead of being re-rasterized at
    // different subpixel phases (the subtle "letters lag behind" effect).
    // Hold on the current pixel until the eased delta reaches the next one;
    // the move stays monotonic and still lands exactly on the target.
    auto quantize_step = [](float offset, float target, float next) {
        // Always advance at least one whole pixel toward the target while a
        // glide is active. Without this floor, high-refresh displays (or a
        // small eased delta) round every step back to the current pixel and
        // the animation sticks a few pixels short of the target forever.
        if (target > offset) {
            float q = std::round(next);
            if (q <= offset) q = offset + 1.0f;
            return std::min(q, target);
        }
        if (target < offset) {
            float q = std::round(next);
            if (q >= offset) q = offset - 1.0f;
            return std::max(q, target);
        }
        return target;
    };

    bool active = false;
    for (NodeId id = 0; id < frame.node_count(); ++id) {
        Node& node = frame.node(id);
        if (!node.scroll_animating && !node.scroll_animating_x) continue;

        // Integer targets keep the final frame on the same grid as every
        // intermediate step (a fractional target forces one last
        // non-translated frame, which is exactly when text visibly jumps).
        node.scroll_target = std::clamp(
            std::round(node.scroll_target), 0.0f, std::floor(node.scroll_max));
        node.scroll_target_x = std::clamp(
            std::round(node.scroll_target_x), 0.0f, std::floor(node.scroll_max_x));

        float next = node.scroll_offset;
        float next_x = node.scroll_offset_x;
        if (node.scroll_animating) {
            float delta = (node.scroll_target - node.scroll_offset) * ease;
            delta = std::clamp(delta, -cap, cap);
            next = node.scroll_offset + delta;
            if (std::abs(node.scroll_target - next) <= kSnap) {
                next = node.scroll_target;
                node.scroll_animating = false;
            } else {
                next = quantize_step(node.scroll_offset, node.scroll_target, next);
            }
        }
        if (node.scroll_animating_x) {
            float delta = (node.scroll_target_x - node.scroll_offset_x) * ease;
            delta = std::clamp(delta, -cap, cap);
            next_x = node.scroll_offset_x + delta;
            if (std::abs(node.scroll_target_x - next_x) <= kSnap) {
                next_x = node.scroll_target_x;
                node.scroll_animating_x = false;
            } else {
                next_x = quantize_step(node.scroll_offset_x, node.scroll_target_x, next_x);
            }
        }
        set_scroll_offset(frame, id, next, next_x);
        if (node.scroll_animating || node.scroll_animating_x) active = true;
    }
    return active;
}

} // namespace bamboo::layout
