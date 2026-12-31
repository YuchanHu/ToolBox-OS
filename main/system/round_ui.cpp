#include "round_ui.h"
#include "list_motion.h"
#include "touch_input.h"
#include <src/core/lv_obj_scroll_private.h>
#include <array>
#include <new>
#include <src/misc/lv_area_private.h>

namespace toolbox::round_ui {
namespace {
constexpr int diameter = 466, center = diameter / 2;

int extent(lv_obj_t* v)
{
    return std::max(0, int(lv_obj_get_child_count(v)) * row_pitch(v) - 10);
}

// The track is symmetric about the equator. Tabulate its inner and outer
// x coordinates in 8.8 fixed point, once at compile time.
struct Edges { uint16_t inner, outer; };
constexpr auto arc_edges = [] {
    std::array<Edges, 200> table{};
    for (unsigned y = 0; y < table.size(); ++y) {
        auto edge = [y](unsigned twice_radius) {
            const unsigned dy = 2*y + 1;
            const uint32_t square = (twice_radius*twice_radius - dy*dy) << 14;
            unsigned x = 0;
            for (unsigned bit = 1u << 15; bit; bit >>= 1) {
                const unsigned next = x | bit;
                if (next * next <= square) x = next;
            }
            return uint16_t(x);
        };
        table[y] = {edge(459), edge(465)};
    }
    return table;
}();

// Convert scroll fraction to arc length, then to scanline boundaries.
void scroll_bar(lv_obj_t* v, lv_layer_t* layer)
{
    lv_area_t area;
    lv_obj_get_coords(v, &area);
    draw_scroll_bar(layer, area, area.y1 + center - lv_obj_get_y(v), extent(v), lv_obj_get_scroll_y(v));
}
} // namespace

void draw_scroll_bar(lv_layer_t* layer, const lv_area_t& area, int cy, int total, int offset)
{
    const int visible = lv_area_get_height(&area);
    const auto clip = layer->_clip_area;
    if (total <= visible || visible <= 0 || clip.x2 < area.x1 + 340) return;
    const int y = std::clamp(offset, 0, total - visible);
    constexpr float radius = 231.f;
    const float start = std::asin(std::clamp((area.y1-cy)/radius, -1.f, 1.f));
    const float end = std::asin(std::clamp((area.y2+1-cy)/radius, -1.f, 1.f));
    auto at = [&](int offset) {
        return cy + int(std::lround(radius * std::sin(start + (end-start) * offset / total)));
    };
    const int first = at(y), last = std::max(at(y + visible), first + 1);
#if LV_USE_OS == LV_OS_NONE && LV_DRAW_SW_DRAW_UNIT_CNT == 1
    // Only the outer three pixels are ink. Rasterize the two edges at
    // subpixel precision instead of allocating three large LVGL arc masks.
    if (layer->draw_buf && layer->color_format == LV_COLOR_FORMAT_RGB565_SWAPPED &&
        layer->opa >= LV_OPA_MAX) {
        auto grey = [](int c) {
            return lv_color_swap_16(uint16_t(((c >> 3) << 11) | ((c >> 2) << 5) | (c >> 3)));
        };
        const int cx = area.x1 + center;
        for (int sy = std::max(area.y1, clip.y1); sy <= std::min(area.y2, clip.y2); ++sy) {
            const unsigned dy = sy < cy ? cy - sy - 1 : sy - cy;
            if (dy >= arc_edges.size()) continue;
            const auto [inner, outer] = arc_edges[dy];
            const int left = cx + (inner>>8), right = cx + (outer>>8);
            const int begin = std::max<int>(left, clip.x1), end = std::min<int>(right, clip.x2);
            if (begin > end) continue;
            const int c = sy >= first && sy < last ? 179 : 56;
            auto* dst = static_cast<uint16_t*>(lv_draw_buf_goto_xy(layer->draw_buf,
                    begin - layer->buf_area.x1, sy - layer->buf_area.y1));
            for (int px = begin; px <= end; ++px) {
                int a = px == left ? 256 - (inner & 255) : px == right ? outer & 255 : 256;
                *dst++ = grey((a*c + 128) >> 8);
            }
        }
        return;
    }
#endif
    lv_draw_arc_dsc_t arc;
    lv_draw_arc_dsc_init(&arc);
    arc.center = {area.x1 + center, cy};
    arc.radius = 232;
    arc.width = 3;
    arc.start_angle = 300;
    arc.end_angle = 60;
    auto band = [&](int top, int bottom, uint32_t color) {
        lv_area_t bounds{area.x1 + 360, top, area.x2, bottom - 1};
        if (bottom <= top || !lv_area_intersect(&layer->_clip_area, &clip, &bounds)) return;
        arc.color = lv_color_hex(color);
        lv_draw_arc(layer, &arc);
    };
    band(area.y1, first, 0x383838);
    band(first, last, 0xb3b3b3);
    band(last, area.y2 + 1, 0x383838);
    layer->_clip_area = clip;
}

namespace {
struct FingerScroll {
    ListMotion motion;
    int origin = 0, last_y = 0;
    uint32_t last_tick = 0;
    bool tracking = false, throwing = false, correcting = false;
    // Calculate the release once. LVGL can skip frames or query the final
    // position for a key press without changing the trajectory.
    static constexpr int step_ms = 8;
    std::array<int32_t, 161> samples{};
    static int32_t path(const lv_anim_t* a) {
        const auto& data = static_cast<const FingerScroll*>(a->user_data)->samples;
        const int t = std::max(0, int(a->act_time));
        if (t >= a->duration) return a->end_value;
        const int i = t / step_ms;
        return data[i] + (data[i+1] - data[i]) * (t % step_ms) / step_ms;
    }
    void animate(lv_anim_t* a, int limit) {
        throwing = false;
        motion.limit = limit;
        motion.position = -a->start_value;
        motion.release();
        samples[0] = a->start_value;
        int n = 0;
        while (motion.moving && n < int(samples.size()) - 1) {
            motion.step(step_ms);
            samples[++n] = -std::lround(motion.position);
        }
        a->end_value = samples[n] = -std::lround(motion.goal);
        while (n > 1 && samples[n-1] == samples[n]) --n;
        lv_anim_set_duration(a, n * step_ms);
        lv_anim_set_user_data(a, this);
        lv_anim_set_path_cb(a, path);
    }
    void begin(lv_obj_t* v) {
        auto* indev = lv_indev_active();
        tracking = lv_indev_get_scroll_obj(indev) == v && lv_indev_get_state(indev) == LV_INDEV_STATE_PRESSED;
        throwing = false;
        if (!tracking) return;
        lv_point_t point{}, delta{};
        lv_indev_get_point(indev, &point);
        lv_indev_get_vect(indev, &delta);
        last_y = point.y - delta.y;
        last_tick = previous_touch_tick();
        motion = {};
        motion.pitch = row_pitch(v);
        motion.limit = std::max(0, extent(v) - int(lv_obj_get_height(v)));
        origin = lv_obj_get_scroll_y(v) + last_y;
    }
    bool drag(lv_obj_t* v) {
        if (!tracking || correcting) return false;
        auto* indev = lv_indev_active();
        if (lv_indev_get_scroll_obj(indev) != v) return false;
        lv_point_t point{};
        lv_indev_get_point(indev, &point);
        const auto now = touch_sample_tick();
        const float speed = (last_y - point.y) * 1000.f / std::max<uint32_t>(6, now - last_tick);
        motion.drag(origin - point.y, .36f * motion.velocity + .64f * speed);
        last_y = point.y;
        last_tick = now;
        const int adjust = lv_obj_get_scroll_y(v) - std::lround(motion.position);
        if (!adjust) return false;
        correcting = true;
        lv_obj_scroll_by_raw(v, 0, adjust);
        correcting = false;
        return true;
    }
};

void settle(lv_event_t* event)
{
    auto* a = static_cast<lv_anim_t*>(lv_event_get_param(event));
    auto* finger = static_cast<FingerScroll*>(lv_event_get_user_data(event));
    auto* v = lv_event_get_current_target_obj(event);
    if (!a) {
        if (finger) finger->begin(v);
        return;
    }
    const int limit = std::max(0, extent(v) - int(lv_obj_get_height(v)));
    if (finger && finger->throwing) {
        finger->animate(a, limit);
        return;
    }
    // Key navigation and explicit page jumps retain their short, exact tween.
    a->end_value = std::clamp(int(a->end_value), -limit, 0);
    const int distance = std::abs(a->end_value - a->start_value);
    lv_anim_set_duration(a, std::clamp(125 + distance, 140, 410));
    lv_anim_set_path_cb(a, lv_anim_path_custom_bezier3);
    lv_anim_set_bezier3_param(a, 220, 625, 330, 1024);
}

// A pill's left and right contents translate independently. Keep their
// native pixels and stretch only the solid gap. Live widgets own all input.
struct RowPixels {
    lv_obj_t* row = nullptr;
    lv_draw_buf_t* image = nullptr;
    int right = 0, left = 0;
    void clear() {
        if (image) lv_draw_buf_destroy(image);
        *this = {};
    }
};

struct ListCache {
    lv_obj_t* view;
    FingerScroll finger{};
    lv_timer_t* timer = nullptr;
    std::array<RowPixels, 10> rows{};
    bool pending_layout = false;
    uint32_t moved = 0;
    void sync() {
        if (!pending_layout) return;
        pending_layout = false;
        layout_rows(view);
    }
    void reset() {
        sync();
        for (auto& item : rows) item.clear();
        lv_timer_resume(timer);
    }
    RowPixels* find(lv_obj_t* row) {
        for (auto& item : rows) if (item.row == row) return &item;
        return nullptr;
    }
};

void prepare(lv_timer_t* timer)
{
    auto& cache = *static_cast<ListCache*>(lv_timer_get_user_data(timer));
    auto* v = cache.view;
    if (cache.pending_layout && lv_tick_elaps(cache.moved) < 42) return;
    lv_timer_pause(timer);
    cache.sync();
    if (!lv_obj_is_visible(v) || lv_obj_get_style_bg_opa(v, LV_PART_MAIN) < LV_OPA_MAX) return;
    lv_obj_update_layout(v);
    if (extent(v) <= lv_obj_get_height(v)) return;
    const int count = lv_obj_get_child_count(v);
    const int first = std::clamp(int(lv_obj_get_scroll_y(v)) / row_pitch(v) - 2, 0,
                                 std::max(0, count - int(cache.rows.size())));
    const int last = std::min(count, first + int(cache.rows.size()));
    for (auto& item : cache.rows) {
        if (!item.row) continue;
        const int i = lv_obj_get_index(item.row);
        if (i < first || i >= last) item.clear();
    }
    for (int i = first; i < last; ++i) {
        auto* row = lv_obj_get_child(v, i);
        if (cache.find(row) || lv_obj_has_state(row, LV_STATE_PRESSED) ||
            lv_obj_get_width(row) < 350 || lv_obj_get_style_border_width(row, LV_PART_MAIN)) continue;
        // A marquee must remain live so a long value can be read in full.
        auto* tail = lv_obj_get_child(row, -1);
        if (tail && lv_obj_check_type(tail, &lv_label_class) &&
            lv_label_get_long_mode(tail) == LV_LABEL_LONG_MODE_SCROLL_CIRCULAR) continue;
        auto* slot = cache.find(nullptr);
        if (!slot) return;
        auto* image = lv_snapshot_take(row, LV_COLOR_FORMAT_RGB565_SWAPPED);
        if (!image) return;
        int right = image->header.h/2;
        for (unsigned j = 0; j < lv_obj_get_child_count(row); ++j) {
            auto* child = lv_obj_get_child(row, j);
            if (lv_obj_get_style_align(child, LV_PART_MAIN) == LV_ALIGN_RIGHT_MID)
                right = std::max(right, int(image->header.w - lv_obj_get_x(child)));
        }
        // Locate the flat, stretchable gap once. Avoid reading solid areas
        // back from external RAM at every frame.
        int left = image->header.h/2;
        const auto fill = lv_color_swap_16(lv_color_to_u16(lv_color_hex(card)));
        for (unsigned y = 0; y < image->header.h; ++y) {
            const auto* src = reinterpret_cast<const uint16_t*>(image->data + y * image->header.stride);
            int x = image->header.w - right;
            while (x > left && src[x-1] == fill) --x;
            left = x;
        }
        *slot = {row, image, right, left};
        lv_timer_resume(timer);
        return;
    }
}

bool paint(ListCache& cache, lv_layer_t* layer)
{
#if LV_USE_OS == LV_OS_NONE && LV_DRAW_SW_DRAW_UNIT_CNT == 1
    auto* v = cache.view;
    const auto clip = layer->_clip_area;
    lv_area_t area;
    lv_obj_get_coords(v, &area);
    if (lv_obj_get_style_bg_opa(v, LV_PART_MAIN) < LV_OPA_MAX ||
        !layer->draw_buf || layer->color_format != LV_COLOR_FORMAT_RGB565_SWAPPED ||
        layer->opa < LV_OPA_MAX || clip.x1 < area.x1 || clip.x2 > area.x2 ||
        lv_area_get_width(&area) != diameter) return false;

    if (extent(v) <= lv_obj_get_height(v)) return false;
    const int offset = lv_obj_get_scroll_y(v), step = row_pitch(v), h = step - 10;
    const int first = std::max(0, int(offset + clip.y1 - area.y1) / step);
    const int last = std::min(int(lv_obj_get_child_count(v)), int(offset + clip.y2 - area.y1) / step + 1);
    for (int i = first; i < last; ++i) {
        auto* row = lv_obj_get_child(v, i);
        auto* item = cache.find(row);
        if (!item || item->image->header.h != h || lv_obj_has_state(row, LV_STATE_PRESSED) ||
            lv_obj_get_width(row) < h) return false;
    }

    auto line = [&](int y) {
        return static_cast<uint16_t*>(lv_draw_buf_goto_xy(layer->draw_buf,
                    clip.x1 - layer->buf_area.x1, y - layer->buf_area.y1));
    };
    const int bytes = lv_area_get_width(&clip)*2;
    int y = clip.y1;
    auto clear_to = [&](int end) {
        for (; y < end; ++y) std::memset(line(y), 0, bytes);
    };
    // Compose one scanline in internal memory, then stream it to PSRAM.
    // The 466px canvas starts one pixel into the 468px DIRECT buffer.
    // Match its word alignment for the bulk copy on Xtensa.
    alignas(16) uint16_t scratch[diameter + 1];
    auto* strip = scratch + ((area.x1 - layer->buf_area.x1) & 1);
    for (int i = first; i < last; ++i) {
        auto* row = lv_obj_get_child(v, i);
        auto* item = cache.find(row);
        auto* image = item->image;
        const int top = area.y1 - offset + i * step;
        const int width = row_width(top - area.y1 + lv_obj_get_y(v) + h/2, h);
        const int margin = (diameter-width)/2;
        const int right = std::min(item->right, width - h/2);
        const int left = std::min(item->left, width - right);
        clear_to(std::min(top, int(clip.y2) + 1));
        std::memset(strip, 0, margin*2);
        std::memset(strip + margin + width, 0, margin*2);
        auto* dst = strip + margin;
        std::fill(dst + left, dst + width - right, lv_color_swap_16(lv_color_to_u16(lv_color_hex(card))));
        for (; y < std::min(top + h, int(clip.y2)+1); ++y) {
            auto* src = reinterpret_cast<const uint16_t*>(image->data + (y-top)*image->header.stride);
            std::memcpy(dst, src, left * 2);
            std::memcpy(dst + width - right, src + image->header.w - right, right * 2);
            std::memcpy(line(y), strip + (clip.x1 - area.x1), bytes);
        }
    }
    clear_to(clip.y2 + 1);
    return true;
#else
    return false;
#endif
}
} // namespace

int row_width(int cy, int h)
{
    const int d = cy - center, radius = center - 10 - h/2;
    return h + 2 * int(std::lround(std::sqrt(float(std::max(0, radius*radius - d*d)))));
}

void layout_rows(lv_obj_t* v)
{
    const int offset = lv_obj_get_scroll_y(v), top = lv_obj_get_style_y(v, LV_PART_MAIN);
    const int step = row_pitch(v), h = step - 10, visible = lv_obj_get_style_height(v, LV_PART_MAIN);
    const int count = lv_obj_get_child_count(v);
    const int pad = std::max(0, (visible - extent(v))/2);
    const int end = std::min(count, (offset + visible + step-1)/step);
    for (int i = std::max(0, offset/step); i < end; ++i) {
        auto* r = lv_obj_get_child(v, i);
        if (count <= 4 && lv_obj_get_style_y(r, LV_PART_MAIN) != pad + i * step)
            lv_obj_set_y(r, pad + i * step);
        const int width = row_width(top + pad - offset + h/2 + i*step, h);
        if (lv_obj_get_style_width(r, LV_PART_MAIN) != width) lv_obj_set_width(r, width);
    }
}

lv_obj_t* list(lv_obj_t* parent, int top, int step)
{
    auto* v = ui::scroll_panel(parent, 0, top, diameter, 3*step - 10);
    lv_obj_set_user_data(v, reinterpret_cast<void*>(uintptr_t(step)));
    lv_obj_set_scrollbar_mode(v, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_flag(v, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scroll_snap_y(v, LV_SCROLL_SNAP_START);
    lv_obj_add_event_cb(v, [](lv_event_t* e) {
        scroll_bar(lv_event_get_current_target_obj(e), lv_event_get_layer(e));
    }, LV_EVENT_DRAW_POST, nullptr);

    auto* cache = new (std::nothrow) ListCache{v};
    if (cache) cache->timer = lv_timer_create(prepare, 24, cache);
    if (!cache || !cache->timer) {
        delete cache;
        lv_obj_add_event_cb(v, settle, LV_EVENT_SCROLL_BEGIN, nullptr);
        lv_obj_add_event_cb(v, [](lv_event_t* e) {
            layout_rows(lv_event_get_current_target_obj(e));
        }, LV_EVENT_SCROLL, nullptr);
        return v;
    }
    lv_obj_add_event_cb(v, settle, LV_EVENT_SCROLL_BEGIN, &cache->finger);
    lv_obj_add_flag(v, LV_OBJ_FLAG_ADV_HITTEST);
    lv_obj_add_event_cb(v, [](lv_event_t* e) {
        auto* c = static_cast<ListCache*>(lv_event_get_user_data(e));
        switch (lv_event_get_code(e)) {
        case LV_EVENT_HIT_TEST:
            // The viewport is tested before LVGL descends into its children.
            // A tap can interrupt the animation before the idle timer fires.
            if (c->pending_layout) {
                c->sync();
                lv_obj_update_layout(c->view);
            }
            break;
        case LV_EVENT_SCROLL_THROW_BEGIN:
            c->finger.throwing = c->finger.tracking;
            c->finger.tracking = false;
            if (touch_sample_tick() - c->finger.last_tick > 50) c->finger.motion.velocity = 0;
            break;
        case LV_EVENT_SCROLL_END:
            if (lv_event_get_param(e) && c->finger.throwing) {
                // An exact LVGL snap point can still be past the last full page.
                // Request a scroll animation so the same release path runs.
                lv_obj_scroll_by(c->view, 0, 1, LV_ANIM_ON);
            }
            break;
        case LV_EVENT_SCROLL: {
            if (c->finger.drag(c->view)) return;
            // LVGL already translated every row vertically. The cached renderer
            // computes the chord directly, so defer expensive label reflow.
            auto* view = c->view;
            const int step = row_pitch(view);
            const int offset = lv_obj_get_scroll_y(view);
            const int first = std::max(0, offset / step);
            const int last = std::min(int(lv_obj_get_child_count(view)),
                                      (offset + int(lv_obj_get_height(view)) + step - 1) / step);
            c->pending_layout = true;
            for (int i = first; i < last; ++i) {
                auto* row = lv_obj_get_child(view, i);
                if (!c->find(row) || lv_obj_has_state(row, LV_STATE_PRESSED)) {
                    c->sync();
                    break;
                }
            }
            c->moved = lv_tick_get();
            if (lv_timer_get_paused(c->timer)) lv_timer_resume(c->timer);
            break;
        }
        case LV_EVENT_DRAW_MAIN_BEGIN: {
            auto* layer = lv_event_get_layer(e);
            if (paint(*c, layer)) {
                scroll_bar(c->view, layer);
                layer->_clip_area = {0, 0, -1, -1};
            } else if (lv_timer_get_paused(c->timer) && extent(c->view) > lv_obj_get_height(c->view)) {
                lv_timer_resume(c->timer);
            }
            break;
        }
        case LV_EVENT_CHILD_DELETED:
        case LV_EVENT_REFRESH:
            c->reset();
            break;
        case LV_EVENT_DELETE:
            lv_timer_delete(c->timer);
            for (auto& item : c->rows) item.clear();
            delete c;
            break;
        default: break;
        }
    }, LV_EVENT_ALL, cache);
    return v;
}
} // namespace toolbox::round_ui
