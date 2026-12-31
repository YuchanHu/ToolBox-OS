#include "panel.h"
#include <hal/hal.h>
#include <system/ui.h>
#include <system/round_ui.h>
#include <cstdio>
#include <src/misc/lv_area_private.h>
#include <src/misc/lv_text_private.h>
#include <system/fonts.h>
#include <cmath>

namespace toolbox::lighting {
bool Box::inside(int px, int py) const {
    if (px < x || px >= x + w || py < y || py >= y + h)
        return false;
    int r = h / 2;
    int dx = px - std::clamp(px, x + r, x + w - r), dy = py - y - r;
    return dx * dx + dy * dy <= r * r;
}
Box pill(int y, int height) {
    const int width = round_ui::row_width(y + height/2, height);
    return {(466 - width)/2, y, width, height};
}
Box footer(int n, int i) {
    constexpr int cuts[][5] = {{0}, {0, 466}, {0, 233, 466}, {0, 188, 278, 466}, {0, 152, 233, 314, 466}};
    int x = cuts[n][i] + (i ? 5 : 0), end = cuts[n][i + 1] - (i + 1 < n ? 5 : 0);
    int y = n < 3 ? 398 : 392;
    return {x, y, end - x, 466 - y};
}
Hit Panel::hit(int x, int y) const {
    int dx = x - 233, dy = y - 233;
    if (dx * dx + dy * dy > 233 * 233)
        return {};
    for (int i = 0; i < int(foot.size()); i++) {
        Box b = footer(foot.size(), i);
        if (y < b.y - 5 || x < b.x || x >= b.x + b.w)
            continue;
        int r = foot.size() == 2 ? 11 : 8;
        int cx = std::clamp(x, b.x + r, b.x + b.w - r);
        if (y < b.y - 5 + r && (x - cx) * (x - cx) + (b.y - 5 + r - y) * (b.y - 5 + r - y) > r * r)
            return {};
        return foot[i].hit;
    }
    if (y < 97) {
        if (Box{round_ui::header_left, round_ui::header_top, round_ui::header_size, round_ui::header_size}.inside(x, y))
            return {left};
        if (Box{round_ui::header_right, round_ui::header_top, round_ui::header_size, round_ui::header_size}.inside(x, y))
            return {right};
        if (x > 170 && x < 296 && y >= 25)
            return {center};
    }
    for (auto &t : tabs)
        if (t.hit.box.inside(x, y))
            return t.hit;
    if (y >= top && y < (total ? bottom() : foot.empty() ? 426 : footer(foot.size(), 0).y - 10))
        for (auto &r : rows)
            if (r.hit.box.inside(x, y))
                return r.hit;
    return {};
}
namespace {
constexpr uint32_t white = round_ui::ink, ink = 0x17181b, muted = round_ui::muted, grey = round_ui::button, orange = 0xffba63;
struct Paint {
    lv_layer_t *l;
    int x, y;
    bool clear_sides = false;
    lv_area_t area(Box b) const { return {x + b.x, y + b.y, x + b.x + b.w - 1, y + b.y + b.h - 1}; }
    template <class Fn> void clip(Box b, Fn fn) const {
        auto saved = l->_clip_area, a = area(b);
        if (lv_area_intersect(&l->_clip_area, &saved, &a))
            fn();
        l->_clip_area = saved;
    }
    // The S3 port and the preview both use one synchronous SW draw unit. Write
    // only the clipped part of an opaque capsule into LVGL's current layer.
    // Two short scanlines suffice for the entire gradient, regardless of height.
    bool capsule(Box b, const Item &r, uint32_t bg, uint32_t start, uint32_t finish) const {
#if LV_USE_OS == LV_OS_NONE && LV_DRAW_SW_DRAW_UNIT_CNT == 1
        if (!l->draw_buf || l->color_format != LV_COLOR_FORMAT_RGB565_SWAPPED || l->opa < LV_OPA_MAX ||
            b.w > 466 || b.w < b.h || b.h < 2)
            return false;
        auto bounds = area(b);
        lv_area_t clip;
        if (!lv_area_intersect(&clip, &bounds, &l->_clip_area))
            return true;
        const bool slider = r.hit.slider();
        int split = std::clamp(b.w * r.fill / 1000, 0, b.w);
        auto pixel = [](lv_color_t c) { return lv_color_swap_16(lv_color_to_u16(c)); };
        const auto base = lv_color_hex(bg);
        uint16_t flat = pixel(base);
        uint16_t filled = pixel(lv_color_mix(lv_color_hex(r.color), base, 52));
        alignas(16) uint16_t track[466], spectrum[467];
        // Lists never use the slider spectrum. Reuse that internal memory
        // for a full, word-aligned row and write the PSRAM framebuffer once.
        auto* line = spectrum + ((l->_clip_area.x1 - l->buf_area.x1) & 1);
        const bool stream = clear_sides && !slider;
        bool stripe = slider && r.hit.action != Action::Level;
        if (slider) {
            constexpr uint32_t hue[] = {0xed4654, 0xe39937, 0xc2ce47, 0x56c778, 0x40bdd6,
                                        0x4980eb, 0x9655df, 0xe34a99, 0xed4654};
            constexpr uint32_t cct[] = {0xd57228, 0xdea25b, 0xc4b596, 0x80aacf, 0x5687e2};
            uint32_t plain[] = {start, finish};
            const auto *colors = r.hit.action == Action::Hue      ? hue
                                 : r.hit.action == Action::Kelvin ? cct
                                                                  : plain;
            const int n = colors == hue ? 8 : colors == cct ? 4 : 1;
            for (int i = clip.x1 - bounds.x1; i <= clip.x2 - bounds.x1; i++) {
                int t = i * n * 256 / b.w, k = t >> 8;
                auto color = lv_color_mix(lv_color_hex(colors[k + 1]), lv_color_hex(colors[k]), t & 255);
                auto mix = lv_color_mix(color, base, r.hit.action == Action::Hue ? 117 : 56);
                if (i < split)
                    mix = lv_color_mix(color, mix, 186);
                track[i] = pixel(mix);
                if (stripe)
                    spectrum[i] = pixel(color);
            }
        }
        if (!slider) {
            std::fill_n(track, split, filled);
            std::fill_n(track + split, b.w - split, flat);
        }
        const int left = clip.x1 - bounds.x1, right = clip.x2 - bounds.x1 + 1;
        const float radius = b.h * .5f;
        for (int sy = clip.y1; sy <= clip.y2; ++sy) {
            int row = sy - bounds.y1;
            float v = row + .5f - radius;
            float cut = radius - std::sqrt(std::max(0.f, radius * radius - v * v));
            int edge = int(cut);
            int begin = std::max(edge, left), end = std::min(b.w - edge, right);
            if (begin >= end) continue;
            const int margin = bounds.x1 - l->_clip_area.x1 + begin;
            auto* out = static_cast<uint16_t*>(lv_draw_buf_goto_xy(l->draw_buf,
                l->_clip_area.x1 - l->buf_area.x1, sy - l->buf_area.y1));
            auto* base_line = stream ? line : out;
            if (clear_sides) {
                std::memset(base_line, 0, 2 * margin);
                std::memset(base_line + margin + end - begin, 0, 2 * (l->_clip_area.x2 + 1 - bounds.x1 - end));
            }
            auto* dst = base_line + margin;
            std::memcpy(dst, track + begin, 2 * (end - begin));
            const int label_y = row - b.h/2 + label_h/2;
            if (r.pixels && b.w >= 230 && label_y >= 0 && label_y < label_h) {
                const auto& image = *r.pixels;
                auto paste = [&](int first, int last, int shift) {
                    first = std::max(first, begin);
                    last = std::min(last, end);
                    auto copy = [&](int a, int z, int offset) {
                        if (a >= z) return;
                        const auto* src = image.data + (label_y + offset) * image.header.stride;
                        std::memcpy(dst + a - begin, src + (a - shift) * 2, (z - a) * 2);
                    };
                    copy(first, std::min(split, last), label_h);
                    copy(std::max(split, first), last, 0);
                };
                if (r.badge.empty()) {
                    const int shift = (b.w - label_w)/2;
                    paste(shift + 10, shift + label_w - 10, shift);
                } else {
                    const int tail = r.hit.action == Action::Choose || r.right.empty() ? 69 : 128;
                    paste(20, std::min(label_w, b.w) - tail, 0);
                    paste(b.w - tail, b.w - 18, b.w - label_w);
                }
            }
            if (stripe && row >= b.h - 10 && row < b.h - 6) {
                int a = std::max(30, begin), z = std::min(b.w - 30, end);
                if (z > a)
                    std::memcpy(dst + (a - begin), spectrum + a, 2 * (z - a));
            }
            // Anti-alias the two outer pixels against the page's black backdrop.
            auto smooth = [&](uint16_t &px) {
                auto c = lv_color_swap_16(px);
                uint32_t opacity = uint32_t((1 + edge - cut) * 32 + .5f);
                uint32_t rb = (((c & 0xf81f) * opacity) >> 5) & 0xf81f;
                uint32_t g = (((c & 0x07e0) * opacity) >> 5) & 0x07e0;
                px = lv_color_swap_16(rb | g);
            };
            if (begin == edge)
                smooth(dst[0]);
            if (end == b.w - edge)
                smooth(dst[end - begin - 1]);
            if (stream) std::memcpy(out, line, 466 * sizeof(uint16_t));
        }
        return true;
#else
        return false;
#endif
    }
    void rect(Box b, uint32_t color, int radius = 0, int opacity = 255, uint32_t end = 0) const {
        if (b.w <= 0 || b.h <= 0)
            return;
        lv_draw_rect_dsc_t d;
        lv_draw_rect_dsc_init(&d);
        d.bg_color = lv_color_hex(color);
        d.radius = radius;
        d.bg_opa = opacity;
        if (end) {
            d.bg_grad.dir = LV_GRAD_DIR_HOR;
            d.bg_grad.stops[0].opa = d.bg_grad.stops[1].opa = LV_OPA_COVER;
            d.bg_grad.stops[0].color = d.bg_color;
            d.bg_grad.stops[1].color = lv_color_hex(end);
        }
        auto a = area(b);
        lv_draw_rect(l, &d, &a);
    }
    void text(std::string s, int left, int cy, int w, const lv_font_t *font, uint32_t color = white,
              lv_text_align_t align = LV_TEXT_ALIGN_CENTER) const {
        if (s.empty() || w < 8)
            return;
        lv_text_attributes_t attrs{};
        auto width = [&](const std::string &v) { return lv_text_get_width(v.c_str(), v.size(), font, &attrs); };
        if (width(s) > w) {
            do {
                size_t pos = s.size() - 1;
                while (pos && (uint8_t(s[pos]) & 192) == 128)
                    --pos;
                s.resize(pos);
            } while (!s.empty() && width(s + "...") > w);
            s += "...";
        }
        lv_draw_label_dsc_t d;
        lv_draw_label_dsc_init(&d);
        d.font = font;
        d.color = lv_color_hex(color);
        d.align = align;
        d.text_local = true;
        d.text = s.c_str();
        auto a = area({left, cy - font->line_height / 2, w, font->line_height});
        lv_draw_label(l, &d, &a);
    }
    void line(int x1, int y1, int x2, int y2, uint32_t c, int w = 2) const {
        lv_draw_line_dsc_t d;
        lv_draw_line_dsc_init(&d);
        d.p1.x = x + x1;
        d.p1.y = y + y1;
        d.p2.x = x + x2;
        d.p2.y = y + y2;
        d.color = lv_color_hex(c);
        d.width = w;
        d.round_start = d.round_end = 1;
        lv_draw_line(l, &d);
    }
    void arc(int cx, int cy, int radius, int from, int to, uint32_t c, int width = 2) const {
        lv_draw_arc_dsc_t d;
        lv_draw_arc_dsc_init(&d);
        d.center = {cx + x, cy + y};
        d.radius = radius;
        d.start_angle = from;
        d.end_angle = to;
        d.color = lv_color_hex(c);
        d.width = width;
        d.rounded = 1;
        lv_draw_arc(l, &d);
    }
    void symbol(Action a, int cx, int cy, uint32_t c) const {
        if (a == Action::Level) {
            arc(cx, cy, 6, 0, 360, c);
            for (int i = 0; i < 8; i++) {
                float angle = i * .78539816f;
                auto u = std::cos(angle), v = std::sin(angle);
                line(cx + std::lround(9 * u), cy + std::lround(9 * v), cx + std::lround(11 * u),
                     cy + std::lround(11 * v), c);
            }
        } else if (a == Action::Kelvin) {
            arc(cx - 3, cy + 6, 5, 0, 360, c);
            arc(cx - 3, cy - 7, 4, 180, 360, c);
            line(cx - 6, cy - 7, cx - 6, cy + 2, c);
            line(cx, cy - 7, cx, cy + 2, c);
            line(cx - 3, cy - 3, cx - 3, cy + 6, c);
            for (int k : {-7, -3, 1})
                line(cx + 4, cy + k, cx + 7, cy + k, c);
        } else if (a == Action::Hue || a == Action::Sat) {
            arc(cx, cy + 3, 8, 327, 213, c);
            line(cx - 6, cy - 2, cx, cy - 11, c);
            line(cx + 6, cy - 2, cx, cy - 11, c);
        } else if (a == Action::Choose) {
            arc(cx, cy - 3, 8, 115, 65, c);
            line(cx - 3, cy + 4, cx + 3, cy + 4, c);
            line(cx - 3, cy + 8, cx + 3, cy + 8, c);
            line(cx, cy + 3, cx, cy - 3, c);
        } else if (a == Action::Group) {
            for (int k : {-4, 0, 4}) {
                line(cx - 8, cy + k, cx, cy + k + 4, c);
                line(cx, cy + k + 4, cx + 8, cy + k, c);
            }
            line(cx - 8, cy - 4, cx, cy - 8, c);
            line(cx, cy - 8, cx + 8, cy - 4, c);
        } else if (a == Action::Stop) {
            line(cx - 5, cy - 5, cx + 5, cy + 5, c);
            line(cx - 5, cy + 5, cx + 5, cy - 5, c);
        } else if (a == Action::Save) {
            line(cx - 6, cy, cx - 2, cy + 4, c);
            line(cx - 2, cy + 4, cx + 6, cy - 5, c);
        }
    }
    void number(std::string value, int right, int cy, int width, const lv_font_t *font,
                bool row = false) const {
        std::string unit;
        if (!value.empty() && (value.back() == '%' || value.back() == 'K' || value.back() == char(0xb0))) {
            auto i = value.find_first_not_of("0123456789.-");
            if (i != std::string::npos) {
                unit = value.substr(i + (value[i] == ' '));
                value.resize(i);
            }
        }
        if (!unit.empty()) {
            int w = unit == "°" ? 13 : 23;
            text(unit, right - w, cy + 5, w, row ? &toolbox_misans_lighting_16 : &toolbox_misans_lighting_22,
                 row ? 0xc7cbd2 : white, LV_TEXT_ALIGN_RIGHT);
            right -= w;
            width -= w;
        }
        text(value, right - width, cy, width, font, white, LV_TEXT_ALIGN_RIGHT);
    }
    void caption(const Item& r, int x, int mid, int w) const {
        const auto* normal = &toolbox_misans_lighting_20;
        const auto* small = &toolbox_misans_lighting_16;
        const auto* medium = &toolbox_misans_lighting_22;
        if (!r.badge.empty()) {
            rect({x + 21, mid - 24, 48, 48}, r.color, 24, 44);
            if (r.hit.action == Action::Choose)
                symbol(Action::Choose, x + 45, mid, r.color);
            else if (r.badge == "全" || (r.badge[0] >= '1' && r.badge[0] <= '3'))
                symbol(Action::Group, x + 45, mid, r.color);
            else
                text(r.badge, x + 21, mid, 48, medium, r.color);
            int right = r.hit.action == Action::Choose || r.right.empty() ? 69 : 128;
            text(r.text, x + 83, mid - 13, w - 83 - right, medium, white, LV_TEXT_ALIGN_LEFT);
            text(r.sub, x + 83, mid + 16, w - 83 - right, small, muted, LV_TEXT_ALIGN_LEFT);
            if (r.hit.action == Action::Choose) {
                arc(x + w - 42, mid, 16, 0, 360, r.selected ? orange : 0x656978);
                if (r.selected)
                    rect({x + w - 51, mid - 9, 18, 18}, orange, 9);
            } else if (r.hit.action == Action::Group) {
                rect({x + w - 96, mid - 20, 70, 40}, r.selected ? 0x48343f : 0x303137, 20);
                text(r.right, x + w - 96, mid, 70, normal, r.selected ? 0xf8b9d0 : muted);
            } else if (r.right.empty()) {
                if (r.selected)
                    symbol(Action::Save, x + w - 39, mid, r.color);
                else {
                    line(x + w - 43, mid - 7, x + w - 36, mid, muted);
                    line(x + w - 43, mid + 7, x + w - 36, mid, muted);
                }
            } else if (r.right == "已关")
                text(r.right, x + w - 90, mid, 64, normal, muted, LV_TEXT_ALIGN_RIGHT);
            else
                number(r.right, x + w - 26, mid, 108,
                         r.right.size() > 4 ? &toolbox_misans_32 : &toolbox_misans_lighting_41, true);
        } else {
            if (r.color)
                rect({x + 28, mid - 7, 14, 14}, r.color, 7);
            text(r.text, x + 10, mid - (r.sub.empty() ? 0 : 14), w - 20, normal);
            text(r.sub, x + 10, mid + 15, w - 20, normal, muted);
        }
    }

    // Keep letter and badge pixels in two strips, one on each possible
    // background. The brightness boundary can cross any glyph during a drag.
    static constexpr int label_w = 366, label_h = 56;
    static uint32_t background(const Item& r) {
        if (r.hit.slider()) return 0x15171c;
        return r.selected && r.hit.action != Action::Group ? 0x303137 : round_ui::card;
    }
    static bool prepare(const Item& r) {
#if LV_USE_OS == LV_OS_NONE && LV_DRAW_SW_DRAW_UNIT_CNT == 1
        const auto bg = background(r);
        if (r.pixels) return true;
        const int h = r.fill > 0 ? label_h * 2 : label_h;
        auto* buffer = lv_draw_buf_create(label_w, h, LV_COLOR_FORMAT_RGB565_SWAPPED, 0);
        if (!buffer) return false;
        lv_layer_t tmp;
        lv_layer_init(&tmp);
        tmp.draw_buf = buffer;
        tmp.color_format = LV_COLOR_FORMAT_RGB565_SWAPPED;
        tmp.buf_area = tmp.phy_clip_area = tmp._clip_area = {0, 0, label_w - 1, h - 1};
        for (int y = 0; y < h; y += label_h) {
            auto color = lv_color_hex(bg);
            if (y) color = lv_color_mix(lv_color_hex(r.color), color, 52);
            Paint strip{&tmp, 0, y};
            strip.rect({0, 0, label_w, label_h}, lv_color_to_int(color), 0);
            strip.caption(r, 0, label_h / 2, label_w);
        }
        tmp.all_tasks_added = true;
        while (tmp.draw_task_head) lv_draw_dispatch_layer(lv_display_get_default(), &tmp);
        r.pixels.reset(buffer, lv_draw_buf_destroy);
        return true;
#else
        return false;
#endif
    }

    void icon(int cx, Action a, bool selected) const {
        if (a == Action::None)
            return;
        uint32_t c = selected ? ink : white;
        rect({cx - 27, 33, 54, 54}, selected ? white : grey, 27);
        if (a == Action::Back) {
            lv_draw_image_dsc_t d;
            lv_draw_image_dsc_init(&d);
            d.src = &toolbox_icon_back_28;
            d.recolor = lv_color_hex(round_ui::ink);
            d.recolor_opa = LV_OPA_COVER;
            auto bounds = area({cx - 14, 46, 28, 28});
            lv_draw_image(l, &d, &bounds);
        } else if (a == Action::Reset) {
            arc(cx, 60, 10, 10, 312, c);
            line(cx + 7, 51, cx + 7, 56, c);
            line(cx + 2, 56, cx + 7, 56, c);
        } else {
            arc(cx, 61, 10, 306, 234, c);
            line(cx, 50, cx, 59, c);
        }
    }
};
} // namespace
WaitScreen::WaitScreen(Stage s) : stage(s) {
    LvglLockGuard lock;
    timer = lv_timer_create(update, 140, this);
}
WaitScreen::~WaitScreen() {
    LvglLockGuard lock;
    if (timer)
        lv_timer_delete(timer);
    if (page)
        lv_obj_delete(page);
}
void WaitScreen::update(lv_timer_t *timer) {
    auto &w = *static_cast<WaitScreen *>(lv_timer_get_user_data(timer));
    if (!w.page) {
        w.page = ui::round_page(lv_screen_active());
        lv_obj_add_flag(w.page, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(w.page, draw, LV_EVENT_DRAW_MAIN, &w);
        lv_timer_set_period(timer, 32);
    } else {
        lv_area_t a;
        lv_obj_get_coords(w.page, &a);
        a.x1 += 178;
        a.x2 = a.x1 + 109;
        a.y1 += 140;
        a.y2 = a.y1 + 109;
        lv_obj_invalidate_area(w.page, &a);
    }
}
void WaitScreen::draw(lv_event_t *e) {
    auto &w = *static_cast<WaitScreen *>(lv_event_get_user_data(e));
    lv_area_t a;
    lv_obj_get_coords(w.page, &a);
    Paint p{lv_event_get_layer(e), a.x1, a.y1};
    const int angle = (lv_tick_get() * 3 / 8) % 360;
    p.arc(233, 195, 48, 0, 360, 0x23262e, 4);
    p.arc(233, 195, 48, angle, (angle + 96) % 360, orange, 4);
    p.arc(233, 188, 16, 120, 60, white, 3);
    p.line(233, 204, 233, 193, white);
    p.line(227, 188, 233, 193, orange);
    p.line(239, 188, 233, 193, orange);
    for (int y : {205, 212})
        p.rect({225, y - 2, 16, 4}, white, 2);
    p.text("灯光台", 84, 286, 298, &toolbox_misans_lighting_26);
    p.text(w.stage == Stage::Open    ? "正在读取灯位"
           : w.stage == Stage::Close ? "正在退出"
                                     : "正在启动扫描",
           84, 326, 298, &toolbox_misans_lighting_20, muted);
}
bool Panel::prepare_next() const {
    // Preheat one offscreen caption at a time, outside the first frame.
    if (total > visible && total <= 10) {
        for (const auto& row : rows)
            if (!row.pixels) return Paint::prepare(row);
    }
    return false;
}
void Panel::begin(lv_layer_t *layer, int dx, int dy) {
    direct_list = false;
#if LV_USE_OS == LV_OS_NONE && LV_DRAW_SW_DRAW_UNIT_CNT == 1
    // For a full-width list update every scanline is covered below. Avoid
    // writing the entire viewport black and then overwriting it again in PSRAM.
    auto clip = layer->_clip_area;
    if (!total || !layer->draw_buf || layer->color_format != LV_COLOR_FORMAT_RGB565_SWAPPED ||
        layer->opa < LV_OPA_MAX || clip.x1 != dx || clip.x2 != dx + 465 || clip.y1 < dy + top ||
        clip.y2 >= dy + bottom())
        return;
    for (auto &r : rows) {
        auto b = r.hit.box;
        if (b.h && (b.w < b.h || b.h < 2 || b.x < 0 || b.x + b.w > 466))
            return;
    }
    list_clip = clip;
    direct_list = true;
    layer->_clip_area = {0, 0, -1, -1};
#endif
}
void Panel::paint(lv_layer_t *layer, int dx, int dy) const {
    Paint p{layer, dx, dy, direct_list};
    if (direct_list) {
        layer->_clip_area = list_clip;
        int from = list_clip.y1 - dy;
        const int end = list_clip.y2 - dy + 1;
        for (const auto &r : rows) {
            auto b = r.hit.box;
            if (!b.h || b.y + b.h <= from || b.y >= end)
                continue;
            if (from < b.y)
                p.rect({0, from, 466, b.y - from}, 0);
            from = b.y + b.h;
        }
        if (from < end)
            p.rect({0, from, 466, end - from}, 0);
    }
    auto normal = &toolbox_misans_lighting_20, bold = &toolbox_misans_lighting_26;
    auto small = &toolbox_misans_lighting_16, medium = &toolbox_misans_lighting_22;
    if (layer->_clip_area.y1 < dy + 97) {
        p.icon(round_ui::header_left + round_ui::header_size / 2, left, false);
        p.icon(round_ui::header_right + round_ui::header_size / 2, right, on);
        if (center == Action::Select || center == Action::View) {
            p.text(title, 173, 47, 104, medium);
            p.line(283, 46, 288, 50, muted, 1);
            p.line(288, 50, 293, 46, muted, 1);
        } else
            p.text(title, 171, sub.empty() && notice.empty() ? 60 : 47, 124, bold);
        p.text(notice.empty() ? sub : notice, 168, 74, 130, small, notice.empty() ? muted : orange);
    }
    if (empty) {
        p.arc(233, 205, 16, 120, 60, orange, 4);
        for (int y : {222, 229})
            p.rect({225, y - 2, 16, 4}, orange, 2);
        p.line(233, 219, 233, 211, orange);
        p.line(228, 206, 233, 211, orange);
        p.line(238, 206, 233, 211, orange);
        p.text("还没有灯具", 65, 267, 336, bold);
    }
    if (layer->_clip_area.y1 < dy + 145 && layer->_clip_area.y2 >= dy + 97) {
        if (tabs.size() > 1)
            p.rect(pill(97, 48), 0x1a1b1e, 24);
        for (auto &t : tabs) {
            auto b = t.hit.box;
            if (t.selected && tabs.size() > 1)
                p.rect(b, 0x3b3c43, b.h / 2);
            p.text(t.text, b.x, 121, b.w, medium, t.selected ? white : muted);
        }
    }
    int end = total ? bottom() : foot.empty() ? 426 : footer(foot.size(), 0).y - 10;
    p.clip({0, top, 466, end - top}, [&] {
        for (auto &r : rows) {
            Box b = r.hit.box;
            if (dy + b.y > layer->_clip_area.y2 || dy + b.y + b.h <= layer->_clip_area.y1)
                continue;
            int mid = b.y + b.h / 2, x = b.x, w = b.w;
            bool slider = r.hit.slider();
            const uint32_t bg = Paint::background(r);
            const bool cached = total && !slider && b.w >= 230 && b.h >= 78 && layer->draw_buf &&
                                layer->color_format == LV_COLOR_FORMAT_RGB565_SWAPPED &&
                                layer->opa >= LV_OPA_MAX && Paint::prepare(r);
            if (r.fill >= 0) {
                int mark = x + w * r.fill / 1000;
                uint32_t start = r.color, finish = r.color;
                switch (r.hit.action) {
                case Action::Level:
                    start = 0x4e5e76;
                    finish = 0xbbcde4;
                    break;
                case Action::Kelvin:
                    start = 0xd57228;
                    finish = 0x5687e2;
                    break;
                case Action::Hue:
                    start = 0xed4654;
                    finish = 0x9655df;
                    break;
                case Action::Sat:
                    start = 0x666b76;
                    break;
                case Action::Red:
                    start = 0x7e232c;
                    finish = 0xfa5358;
                    break;
                case Action::Green:
                    start = 0x196042;
                    finish = 0x4fd394;
                    break;
                case Action::Blue:
                    start = 0x224582;
                    finish = 0x4594fd;
                    break;
                default:
                    break;
                }
                if (!p.capsule(b, r, bg, start, finish)) {
                    p.rect(b, bg, b.h / 2);
                    if (slider)
                        p.rect(b, start, b.h / 2, 56, finish);
                    if (mark > x)
                        p.clip({x, b.y, mark - x, b.h},
                               [&] { p.rect(b, start, b.h / 2, slider ? 186 : 52, slider ? finish : 0); });
                }
                int line = std::clamp(mark, x + 17, x + w - 17), radius = b.h / 2;
                int edge = std::max(0, radius - std::min(line - x, x + w - line));
                int inset = radius - int(std::sqrt(radius * radius - edge * edge)) + 4;
                int h = slider ? std::clamp(radius - inset - 21, 4, 12) : 10;
                if (slider && line > x + 138 && line < x + w - 44 - int(r.right.size()) * (b.h > 85 ? 25 : 20))
                    p.rect({line - 2, b.y + b.h / 5, 4, b.h * 3 / 5}, white, 2);
                else
                    for (int y : {b.y + inset, b.y + b.h - inset - h})
                        p.rect({line - 1, y, slider ? 4 : 2, h}, slider ? white : start, 2);
            } else if (!p.capsule(b, r, bg, 0, 0))
                p.rect(b, bg, b.h / 2);
            if (slider) {
                bool icon = r.hit.action == Action::Level || r.hit.action == Action::Kelvin ||
                            r.hit.action == Action::Hue || r.hit.action == Action::Sat;
                if (icon)
                    p.symbol(r.hit.action, x + 43, mid, white);
                p.text(r.text, x + (icon ? 64 : 30), mid, 99, medium, white, LV_TEXT_ALIGN_LEFT);
                p.number(r.right, x + w - 29, mid, w - 159,
                         b.h > 85 ? &toolbox_misans_lighting_45 : &toolbox_misans_32);
            } else if (r.text == "仅调节亮度") {
                p.text(r.text, 80, 343, 306, small, muted);
            } else if (!cached) {
                p.caption(r, x, mid, w);
            }
        }
        if (total > visible) {
            const int height = bottom() - top;
            const int total_height = (height + 10) * total / visible - 10;
            round_ui::draw_scroll_bar(layer, p.area({0, top, 466, height}), dy + 233,
                                      total_height, std::lround(offset * (total_height - height)));
        }
    });
    for (int i = 0; i < int(foot.size()); i++) {
        auto &f = foot[i];
        Box b = footer(foot.size(), i);
        if (layer->_clip_area.y2 < dy + b.y)
            break;
        int r = foot.size() == 2 ? 11 : 8;
        uint32_t color = f.selected ? (f.color ? f.color : white) : grey;
        p.clip(b, [&] {
            p.rect({0, 0, 466, 466}, color, 233);
            for (int k = 0; k < r; k++) {
                int cut = r - int(std::round(std::sqrt(float(r * r) - (r - k - .5f) * (r - k - .5f))));
                if (i)
                    p.rect({b.x, b.y + k, cut, 1}, 0);
                if (i + 1 < int(foot.size()))
                    p.rect({b.x + b.w - cut, b.y + k, cut, 1}, 0);
            }
        });
        int center = 233;
        if (foot.size() == 2)
            center = i ? 292 : 174;
        if (foot.size() == 3)
            center = 233 + (i - 1) * 90;
        if (foot.size() == 4)
            center = i == 0 ? 130 : i == 3 ? 336 : b.x + b.w / 2;
        int cy = foot.size() <= 2 ? 421 : (foot.size() == 4 && (i == 0 || i == 3) ? 413 : 424);
        auto fg = f.selected ? ink : (f.color ? f.color : white);
        if (f.hit.action == Action::Group || f.hit.action == Action::Save || f.hit.action == Action::Stop) {
            p.symbol(f.hit.action, center - (f.hit.action == Action::Group ? 22 : 42), cy, fg);
            center += 12;
        }
        p.text(f.text, center - 55, cy, 110, normal, fg);
    }
}
} // namespace toolbox::lighting
