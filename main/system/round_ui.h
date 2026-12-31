#pragma once
#include "ui.h"
#include <algorithm>
#include <cmath>
#include <cstring>

// Shared geometry in 466 px page coordinates.
namespace toolbox::round_ui {
// Keep the panel neutral after RGB565 truncation.
constexpr uint32_t card = 0x202020, button = 0x212121, ink = 0xf3f3f3, muted = 0xb9b9b9;
constexpr uint32_t blue = 0x83c2ff, purple = 0xcda2ff, teal = 0x52dfc9, amber = 0xffc16e;
// The shell reserves the top edge for the pull gesture. Only tagged controls receive a tap there.
constexpr auto header_control = LV_OBJ_FLAG_USER_4;
constexpr int pitch = 100, height = 90;
constexpr int header_left = 116, header_top = 33, header_size = 54;
constexpr int header_right = 466 - header_left - header_size;

inline void pill(lv_obj_t* obj, int radius = LV_RADIUS_CIRCLE) {
    lv_obj_set_style_radius(obj, radius, 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(0x383838), LV_STATE_PRESSED);
}

inline lv_obj_t* circle(lv_obj_t* parent, const lv_image_dsc_t* icon, bool right,
                        lv_event_cb_t cb = [](lv_event_t*) {}) {
    auto* b = ui::icon_button(parent, icon, right ? header_right : header_left, header_top, header_size, header_size, cb, button);
    pill(b);
    lv_obj_add_flag(b, header_control);
    lv_obj_set_style_image_recolor(lv_obj_get_child(b, 1), lv_color_hex(ink), 0);
    return b;
}

inline lv_obj_t* back_button(lv_obj_t* parent, lv_event_cb_t cb = [](lv_event_t*) {}) {
    return circle(parent, &toolbox_icon_back_28, false, cb);
}

inline lv_obj_t* heading(lv_obj_t* parent, const char* title, lv_event_cb_t cb = [](lv_event_t*) {},
                         const char* subtitle = nullptr) {
    lv_point_t size{};
    lv_text_get_size(&size, title, &toolbox_misans_26, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    const auto* font = size.x > 122
                           ? &toolbox_misans_semibold_23 : &toolbox_misans_26;
    auto* name = ui::text(parent, title, 162, subtitle ? 32 : 60-font->line_height/2, 142, font, ink);
    lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(name, font->line_height);
    auto* back = back_button(parent, cb);
    if (subtitle) ui::text(parent, subtitle, 164, 66, 138, &toolbox_misans_16, muted);
    return back;
}

inline void edge_style(lv_obj_t* b, bool right) {
    pill(b, 8);
    auto* label = lv_obj_get_child(b, 0);
    lv_obj_set_width(label, 136);
    lv_obj_align(label, LV_ALIGN_TOP_MID, right ? -53 : 53, 8);
    lv_obj_set_style_text_color(label, lv_color_hex(right ? 0x101010 : ink), 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(right ? ink : button), 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(right ? 0xd0d0d0 : 0x383838), LV_STATE_PRESSED);
}

// Chord through the centres of the two semicircular ends, inset 10 px from the glass.
int row_width(int cy, int h = height);
void draw_scroll_bar(lv_layer_t* layer, const lv_area_t& area, int cy, int total, int offset);
lv_obj_t* list(lv_obj_t* parent, int top = 97, int step = pitch);
inline int row_pitch(lv_obj_t* v) { return int(reinterpret_cast<uintptr_t>(lv_obj_get_user_data(v))); }
void layout_rows(lv_obj_t* list);

inline lv_obj_t* row(lv_obj_t* v, int index, const char* name, const char* detail = nullptr,
                     const lv_image_dsc_t* glyph = nullptr, uint32_t color = blue, bool chevron = false) {
    const int step = row_pitch(v), h = step - 10;
    auto* box = ui::panel(v, 0, 0, 380, h, card, LV_RADIUS_CIRCLE);
    lv_obj_align(box, LV_ALIGN_TOP_MID, 0, index*step);
    if (lv_obj_get_child_count(v) <= 4) layout_rows(v);
    lv_obj_add_flag(box, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SNAPPABLE));
    pill(box);
    const int left = glyph ? 83 : 21;
    auto* title = ui::text(box, name, left, h/2 - (detail ? 26 : 13), glyph ? 210 : 154, &toolbox_misans_semibold_23, ink);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_height(title, toolbox_misans_semibold_23.line_height);
    lv_label_set_long_mode(title, LV_LABEL_LONG_MODE_DOTS);
    if (detail) {
        auto* sub = ui::text(box, detail, left, h/2 + 7, glyph ? 210 : 152, &toolbox_misans_16, muted);
        lv_obj_set_style_text_align(sub, LV_TEXT_ALIGN_LEFT, 0);
        lv_obj_set_height(sub, toolbox_misans_16.line_height);
        lv_label_set_long_mode(sub, LV_LABEL_LONG_MODE_DOTS);
    }
    if (glyph) {
        auto* dot = ui::panel(box, 21, h/2-24, 48, 48, color, 24);
        lv_obj_set_style_bg_opa(dot, 43, 0);
        lv_obj_center(ui::icon(dot, glyph, 0, 0, color));
    }
    if (chevron) lv_obj_align(ui::icon(box, &toolbox_icon_right_28, 0, 0, muted), LV_ALIGN_RIGHT_MID, -20, 0);
    return box;
}

inline lv_obj_t* value(lv_obj_t* row, const char* text, int width = 158) {
    auto* out = ui::text(row, text, 0, 0, width, &toolbox_misans_20, muted);
    lv_obj_set_style_text_align(out, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_height(out, toolbox_misans_20.line_height);
    lv_label_set_long_mode(out, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_align(out, LV_ALIGN_RIGHT_MID, -25, 0);
    return out;
}
} // namespace toolbox::round_ui
