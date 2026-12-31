#include "extension_ui.h"
#include "round_ui.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <src/misc/cache/instance/lv_image_cache.h>

namespace toolbox {
namespace {
void label(lv_obj_t *object, const std::string &text) {
    if (object && text != lv_label_get_text(object))
        lv_label_set_text(object, text.c_str());
}
const char *title(Extension kind) {
    switch (kind) {
    case Extension::Counter:
        return "计数器";
    case Extension::Timers:
        return "倒计时";
    case Extension::Level:
        return "水平仪设置";
    case Extension::Weather:
        return "天气";
    }
    return "";
}
std::string number(double value) {
    char text[32];
    snprintf(text, sizeof(text), "%05.2f", value);
    return text;
}

bool level_on_target(const ExtensionViewState& state)
{
    return state.valid && state.error <= state.tolerance;
}

int level_arrow_step(double direction)
{
    return std::lround(direction * 4);
}

std::array<lv_point_precise_t, 3> level_arrow(const lv_area_t& area, int step)
{
    const double angle = step * (.017453293 / 4);
    const double x = area.x1 + 233 + 146 * std::cos(angle);
    const double y = area.y1 + 233 + 146 * std::sin(angle);
    auto point = [](double x, double y) {
        return lv_point_precise_t{static_cast<lv_value_precise_t>(x), static_cast<lv_value_precise_t>(y)};
    };
    return {point(x, y), point(x - 20 * std::cos(angle - .5), y - 20 * std::sin(angle - .5)),
            point(x - 20 * std::cos(angle + .5), y - 20 * std::sin(angle + .5))};
}

void invalidate_level_arrow(lv_obj_t* object, const lv_area_t& area, int step)
{
    const auto points = level_arrow(area, step);
    const lv_area_t dirty{
        static_cast<int>(std::floor(std::min({points[0].x, points[1].x, points[2].x}))) - 2,
        static_cast<int>(std::floor(std::min({points[0].y, points[1].y, points[2].y}))) - 2,
        static_cast<int>(std::ceil(std::max({points[0].x, points[1].x, points[2].x}))) + 2,
        static_cast<int>(std::ceil(std::max({points[0].y, points[1].y, points[2].y}))) + 2,
    };
    lv_obj_invalidate_area(object, &dirty);
}
} // namespace

ExtensionView::ExtensionView(Extension kind) : kind_(kind) {
    root_ = ui::round_page(lv_screen_active());
    lv_obj_add_flag(root_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(root_, event, LV_EVENT_CLICKED, this);
    if (kind_ == Extension::Weather) {
        for (auto code : {LV_EVENT_PRESSED, LV_EVENT_PRESSING, LV_EVENT_RELEASED, LV_EVENT_PRESS_LOST})
            lv_obj_add_event_cb(root_, event, code, this);
    }
}
ExtensionView::~ExtensionView() {
    lv_obj_delete(root_);
}
ExtensionEvent ExtensionView::take_event() {
    auto event = pending_;
    pending_ = {};
    return event;
}

lv_obj_t *ExtensionView::button(lv_obj_t *parent, const char *caption, int x, int y, int width, int height,
                                ExtensionAction action, int value, bool accent) {
    auto *object =
        ui::button(parent, caption, x, y, width, height, [](lv_event_t *) {}, accent ? ui::accent : round_ui::card,
                   kind_ == Extension::Weather ? &toolbox_misans_20 : &toolbox_misans_23);
    round_ui::pill(object);
    bind_action(object, action, value);
    return object;
}

void ExtensionView::bind_action(lv_obj_t* object, ExtensionAction action, int value) {
    lv_obj_set_user_data(object, reinterpret_cast<void *>((static_cast<uintptr_t>(action) << 16) | (value & 0xffff)));
    lv_obj_add_event_cb(object, event, LV_EVENT_CLICKED, this);
}
void ExtensionView::event(lv_event_t *event) {
    auto *self = static_cast<ExtensionView *>(lv_event_get_user_data(event));
    auto *object = static_cast<lv_obj_t *>(lv_event_get_target(event));
    if (object == self->root_) {
        const auto code = lv_event_get_code(event);
        if (self->kind_ == Extension::Weather && self->state_.page == ExtensionPage::Main && self->pull_hint_) {
            auto *input = lv_event_get_indev(event);
            lv_point_t point{};
            if (input) lv_indev_get_point(input, &point);
            if (code == LV_EVENT_PRESSED) self->pull_origin_ = point;
            if (code == LV_EVENT_PRESSING) {
                const int dy = point.y - self->pull_origin_.y;
                self->pulling_ = dy > 58 && dy > std::abs(point.x - self->pull_origin_.x) && !self->state_.weather.busy;
                lv_obj_set_flag(self->pull_hint_, LV_OBJ_FLAG_HIDDEN, !self->pulling_);
            }
            if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
                if (self->pulling_ && code == LV_EVENT_RELEASED) self->pending_.action = ExtensionAction::Refresh;
                if (code == LV_EVENT_RELEASED && !self->pulling_) {
                    const int dx = point.x - self->pull_origin_.x, dy = point.y - self->pull_origin_.y;
                    if (std::abs(dx) > 45 && std::abs(dx) > std::abs(dy)) {
                        self->pending_.action = ExtensionAction::Day;
                        self->pending_.value = int(self->state_.day) + (dx < 0 ? 1 : -1);
                    } else if (std::abs(dx) < 12 && std::abs(dy) < 12 && point.y > 120 && point.y < 330)
                        self->pending_.action = ExtensionAction::Edit;
                }
                self->pulling_ = false;
                lv_obj_add_flag(self->pull_hint_, LV_OBJ_FLAG_HIDDEN);
            }
        }
        if (code == LV_EVENT_CLICKED) self->reveal(lv_tick_get());
        return;
    }
    if (self->pending_.action != ExtensionAction::None && self->pending_.action != ExtensionAction::SetTime)
        return;
    const uintptr_t code = reinterpret_cast<uintptr_t>(lv_obj_get_user_data(object));
    self->pending_.action = static_cast<ExtensionAction>(code >> 16);
    self->pending_.value = static_cast<int16_t>(code & 0xffff);
    if (self->state_.page == ExtensionPage::Custom) {
        for (int i = 0; i < 3; ++i) self->pending_.time[i] = self->wheels_[i].value;
        if (self->pending_.action == ExtensionAction::Save || self->pending_.action == ExtensionAction::Confirm) {
            const auto& t = self->pending_.time;
            label(self->message_, !(t[0] || t[1] || t[2]) ? "时长不能为零" :
                  self->pending_.action == ExtensionAction::Save ? "已保存常用" : "自定义时间");
        }
    }
    if (self->input_)
        self->pending_.text = lv_textarea_get_text(self->input_);
    self->reveal(lv_tick_get());
}
void ExtensionView::reveal(uint32_t now) {
    if (!controls_)
        return;
    revealed_at_ = now;
    lv_obj_remove_flag(controls_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_opa(controls_, 255, 0);
}

// Five live labels per column. Only the selected values cross the LVGL/task boundary.
void ExtensionView::Wheel::position(int pixels) {
    const int step = std::lround(pixels / 64.f);
    value = ((initial + step) % count + count) % count;
    for (int j = 0; j < 5; ++j) {
        auto* label = labels[j];
        const float d = j - 2 - (pixels - step * 64) / 64.f;
        const float distance = std::abs(d);
        const auto* font = distance < .5f ? &toolbox_misans_lighting_45 :
                           distance < 1.5f ? &toolbox_misans_semibold_36 : &toolbox_misans_26;
        if (lv_obj_get_style_text_font(label, LV_PART_MAIN) != font) lv_obj_set_style_text_font(label, font, 0);
        ui::set_text_fmt(label, "%02d", (value + j - 2 + count) % count);
        lv_obj_set_style_text_opa(label, std::max(0, 255 - int(distance * 101)), 0);
        lv_obj_set_y(label, 148 + int(128 * std::sin(.52f*d)) - font->line_height/2);
    }
}

void ExtensionView::wheel_event(lv_event_t* event) {
    auto* self = static_cast<ExtensionView*>(lv_event_get_user_data(event));
    auto* col = lv_event_get_current_target_obj(event);
    auto& wheel = self->wheels_[reinterpret_cast<uintptr_t>(lv_obj_get_user_data(col))];
    auto* indev = lv_event_get_indev(event);
    if (!indev) return;
    lv_point_t point;
    lv_indev_get_point(indev, &point);
    const auto code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
        lv_anim_delete(col, nullptr);
        wheel.origin = point.y;
        wheel.initial = wheel.value;
        wheel.dragged = false;
        return;
    }
    const int dy = wheel.origin - point.y;
    wheel.dragged |= std::abs(dy) > 6;
    if (code == LV_EVENT_PRESSING) {
        if (wheel.dragged) wheel.position(dy);
        return;
    }
    if (code == LV_EVENT_PRESS_LOST) { wheel.position(0); return; }
    lv_area_t area;
    lv_obj_get_coords(col, &area);
    const int delta = std::lround((wheel.dragged ? dy : point.y - area.y1 - 148) / 64.f);
    const int selected = ((wheel.initial + delta) % wheel.count + wheel.count) % wheel.count;
    auto& pending = self->pending_;
    pending.action = ExtensionAction::SetTime;
    for (int i=0; i<3; ++i) pending.time[i] = self->wheels_[i].value;
    pending.time[&wheel - self->wheels_.data()] = selected;
    wheel.value = selected;
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, col);
    lv_anim_set_user_data(&a, &wheel);
    lv_anim_set_values(&a, wheel.dragged ? dy : 0, delta * 64);
    lv_anim_set_duration(&a, 150);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_custom_exec_cb(&a, [](lv_anim_t* anim, int32_t px) {
        auto& w = *static_cast<Wheel*>(lv_anim_get_user_data(anim));
        const int target = w.value;
        w.position(px);
        w.value = target;
    });
    lv_anim_start(&a);
}

void ExtensionView::time_picker() {
    const char* units[] = {"时","分","秒"};
    ui::panel(content_, 37, 206, 392, 72, 0x232323, 29);
    for (int i=0; i<3; ++i) {
        auto& w = wheels_[i];
        w.count = i ? 60 : 100;
        w.initial = state_.values[i];
        w.column = ui::panel(content_, 38+130*i, 94, 130, 296);
        lv_obj_set_style_bg_opa(w.column, LV_OPA_TRANSP, 0);
        lv_obj_add_flag(w.column, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK));
        lv_obj_set_user_data(w.column, reinterpret_cast<void*>(uintptr_t(i)));
        for (auto code : {LV_EVENT_PRESSED, LV_EVENT_PRESSING, LV_EVENT_RELEASED, LV_EVENT_PRESS_LOST})
            lv_obj_add_event_cb(w.column, wheel_event, code, this);
        for (auto& label : w.labels) label = ui::text(w.column, "", 8, 0, 86, &toolbox_misans_26);
        ui::text(w.column, units[i], 89, 132, 34, &toolbox_misans_26, round_ui::amber);
        if (i) ui::panel(w.column, 0, 125, 1, 46, 0x494949);
        w.position(0);
    }
    round_ui::edge_style(button(content_, "保存常用", 0,398,228,68,ExtensionAction::Save),false);
    round_ui::edge_style(button(content_, "使用", 238,398,228,68,ExtensionAction::Confirm),true);
}

void ExtensionView::build() {
    lv_obj_clean(root_);
    content_ = controls_ = dialog_ = time_ = detail_ = message_ = ring_ = drawing_ = primary_ = input_ = nullptr;
    keyboard_ = results_ = nullptr;
    pull_hint_ = nullptr;
    pulling_ = false;
    values_.clear();
    built_confirm_ = false;
    city_revision_ = UINT32_MAX;
    content_ = ui::panel(root_, 0, 0, 466, 466);
    const bool main = state_.page == ExtensionPage::Main;
    if (main && kind_ == Extension::Weather) {
        bind_action(round_ui::back_button(content_), ExtensionAction::Back, 0);
        lv_obj_add_flag(button(content_, "城市", 300, 37, 66, 50, ExtensionAction::City), round_ui::header_control);
        message_ = ui::text(content_, "", 168, 26, 130, &toolbox_misans_26, round_ui::ink);
        lv_label_set_long_mode(message_, LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
        detail_ = ui::text(content_, "", 79, 90, 308, &toolbox_misans_20, round_ui::muted);
        drawing_ = ui::panel(content_, 51, 116, 166, 145);
        lv_obj_add_event_cb(drawing_, draw, LV_EVENT_DRAW_MAIN, this);
        time_ = ui::text(content_, "--°", 212, 134, 224, &toolbox_misans_98, round_ui::ink);
        values_.push_back(ui::text(content_, "", 32, 258, 402, &toolbox_misans_26, round_ui::ink));
        values_.push_back(ui::text(content_, "", 60, 296, 346, &toolbox_misans_20, round_ui::muted));
        for (auto* line : values_) lv_label_set_long_mode(line, LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
        for (int i = 0; i < 3; ++i) {
            auto *card = button(content_, "", 63 + 115*i, 332, 110, 49, ExtensionAction::Edit);
            auto* metric = lv_obj_get_child(card, 0);
            lv_obj_set_width(metric, 98);
            lv_label_set_long_mode(metric, LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
            values_.push_back(metric);
        }
        round_ui::edge_style(button(content_, "24 小时", 0,398,228,68,ExtensionAction::Edit,1),false);
        round_ui::edge_style(button(content_, "7 日预报", 238,398,228,68,ExtensionAction::Edit,2),true);
        pull_hint_ = ui::text(content_, "松开刷新", 158, 62, 150, &toolbox_misans_20, round_ui::blue);
        lv_obj_add_flag(pull_hint_, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    if (main && kind_ == Extension::Level) {
        drawing_ = ui::panel(content_, 0, 0, 466, 466);
        lv_obj_add_event_cb(drawing_, draw, LV_EVENT_DRAW_MAIN, this);
        message_ = ui::text(content_, "PINPOINT", 0, 108, 466, &toolbox_misans_23);
        time_ = ui::text(content_, "--.--°", 0, 203, 466, &toolbox_misans_semibold_65);
        detail_ = ui::text(content_, "", 0, 290, 466, &toolbox_misans_20);
    } else {
        const char *page_title = title(kind_);
        if (state_.page == ExtensionPage::Hourly) page_title = "24 小时";
        if (state_.page == ExtensionPage::Daily) page_title = "7 日预报";
        if (state_.page == ExtensionPage::City)
            page_title = "选择城市";
        if (state_.page == ExtensionPage::Details)
            page_title = "天气详情";
        if (state_.page == ExtensionPage::Custom)
            page_title = "自定义时间";
        if (state_.page == ExtensionPage::Calibration)
            page_title = "翻转校准";
        const std::string sub = state_.page == ExtensionPage::Presets ? "常用 " + state_.detail :
                                main && kind_ == Extension::Counter ? "自动保存" :
                                state_.page == ExtensionPage::Settings ? "测量与校准" :
                                state_.page == ExtensionPage::Daily || state_.page == ExtensionPage::Hourly ||
                                state_.page == ExtensionPage::Details ? state_.weather.city.name : "";
        auto* back = round_ui::heading(content_, page_title, [](lv_event_t*){}, sub.empty() ? nullptr : sub.c_str());
        bind_action(back, ExtensionAction::Back, 0);
        if (state_.page == ExtensionPage::Custom) message_ = lv_obj_get_child(content_, 0);
    }
    if (main) {
        if (kind_ == Extension::Counter) {
            time_ = ui::text(content_, "0", 0, 160, 466, &toolbox_misans_98);
            lv_obj_align(time_, LV_ALIGN_CENTER, 0, 0);
            lv_obj_add_flag(time_, LV_OBJ_FLAG_CLICKABLE);
            bind_action(time_, ExtensionAction::Primary, 0);
            auto* reset = round_ui::circle(content_, &toolbox_icon_timer_28, true);
            bind_action(reset, ExtensionAction::Reset, 0);
            return;
        }
        if (kind_ == Extension::Timers) {
            ring_ = lv_arc_create(content_);
            lv_obj_remove_style_all(ring_);
            lv_obj_set_size(ring_, 460, 460);
            lv_obj_set_pos(ring_, 3, 3);
            lv_arc_set_bg_angles(ring_, 0, 360);
            lv_arc_set_rotation(ring_, 270);
            lv_arc_set_range(ring_, 0, 1000);
            lv_obj_set_style_arc_color(ring_, lv_color_hex(round_ui::button), LV_PART_MAIN);
            lv_obj_set_style_arc_color(ring_, lv_color_hex(round_ui::amber), LV_PART_INDICATOR);
            lv_obj_set_style_arc_width(ring_, 5, LV_PART_MAIN);
            lv_obj_set_style_arc_width(ring_, 5, LV_PART_INDICATOR);
            lv_obj_remove_flag(ring_, LV_OBJ_FLAG_CLICKABLE);
            auto* timer_icon = ui::icon(content_, &toolbox_icon_timer_78, 0, 0, round_ui::amber);
            lv_image_set_scale(timer_icon, 184);
            lv_obj_align(timer_icon, LV_ALIGN_TOP_MID, 0, 95);
            time_ = ui::text(content_, "", 0, 166, 466, &toolbox_misans_98);
            auto* duration = ui::panel(content_,85,296,296,60,round_ui::card,30);
            detail_ = ui::text(duration, "", 0, 0, 290, &toolbox_misans_20);
            lv_obj_center(detail_);
        }
        controls_ = ui::panel(content_, 0, 0, 466, 466);
        lv_obj_set_style_bg_opa(controls_, LV_OPA_TRANSP, 0);
        if (kind_ == Extension::Level) {
            bind_action(round_ui::back_button(controls_), ExtensionAction::Back, 0);
            button(controls_, "设置", 176,357,114,52,ExtensionAction::Settings);
            auto* sound = round_ui::circle(controls_, &toolbox_icon_sound_28, true);
            bind_action(sound, ExtensionAction::Sound, 0);
            primary_ = lv_obj_get_child(sound, 1);
        } else {
            round_ui::edge_style(button(controls_, "重置", 0,398,228,68, ExtensionAction::Secondary),false);
            primary_ = button(controls_, "开始", 238,398,228,68, ExtensionAction::Primary);
            round_ui::edge_style(primary_,true);
        }
        lv_obj_add_flag(controls_, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    if (state_.page == ExtensionPage::Daily || state_.page == ExtensionPage::Hourly) {
        forecast_page();
    } else if (state_.page == ExtensionPage::Presets) {
        const int presets[] = {1,3,5,10,15,30};
        constexpr uint32_t colors[] = {0x83c2ff,0xcda2ff,0x52dfc9,0xffc16e,0xf5a9d0,0x77deea};
        const int widths[] = {192,218,182};
        for (int i=0; i<6; ++i) {
            const int width = widths[i/2];
            auto* b = button(content_, (std::to_string(presets[i])+" 分钟").c_str(),
                             i%2 ? 238 : 228-width,97+i/2*100,width,90,ExtensionAction::Preset,presets[i]);
            auto* text = lv_obj_get_child(b,0);
            lv_obj_set_style_text_font(text, &toolbox_misans_26, 0);
            lv_obj_set_style_text_color(text, lv_color_hex(colors[i]), 0);
        }
        round_ui::edge_style(button(content_,"常用时长",0,398,228,68,ExtensionAction::Preset,0),false);
        round_ui::edge_style(button(content_,"自定义",238,398,228,68,ExtensionAction::Custom),true);
    } else if (state_.page == ExtensionPage::Custom) {
        time_picker();
    } else if (state_.page == ExtensionPage::Settings) {
        auto* list = round_ui::list(content_);
        const char* names[] = {"提示音", "容差", "相对零点", "相对置零", "PIN", "翻转校准"};
        constexpr int actions[] = {0,1,2,4,5,3};
        const lv_image_dsc_t* icons[] = {&toolbox_icon_sound_28,&toolbox_icon_level_28,&toolbox_icon_timer_28,
            &toolbox_icon_level_28,&toolbox_icon_level_28,&toolbox_icon_settings_28};
        for(int i=0;i<6;++i) {
            auto* r = round_ui::row(list,i,names[i],nullptr,icons[i],i%2 ? round_ui::purple : round_ui::blue);
            bind_action(r,ExtensionAction::Edit,actions[i]);
            values_.push_back(round_ui::value(r,"",104));
        }
    } else if (state_.page == ExtensionPage::Calibration) {
        ui::text(content_, "屏幕朝上，保持静止", 0, 161, 466, &toolbox_misans_23);
        ui::text(content_, "180°", 0, 226, 466, &toolbox_misans_36, ui::accent);
        message_ = ui::text(content_, "采集第一次后原地旋转", 60, 294, 346, &toolbox_misans_20, round_ui::muted);
        button(content_, "采集", 143, 358, 180, 61, ExtensionAction::Calibrate, 0, true);
    } else if (state_.page == ExtensionPage::City) {
        input_ = lv_textarea_create(content_);
        lv_obj_set_pos(input_, 69, 101);
        lv_obj_set_size(input_, 328, 48);
        lv_obj_set_style_text_font(input_, &toolbox_misans_20, 0);
        lv_textarea_set_one_line(input_, true);
        lv_textarea_set_max_length(input_, 48);
        lv_textarea_set_placeholder_text(input_, "城市名称 / 拼音");
        keyboard_ = lv_keyboard_create(content_);
        auto *keyboard = keyboard_;
        lv_obj_set_align(keyboard, LV_ALIGN_TOP_LEFT);
        lv_obj_set_pos(keyboard, 71, 238);
        lv_obj_set_size(keyboard, 324, 149);
        lv_obj_set_style_text_font(keyboard, &toolbox_misans_18, 0);
        lv_keyboard_set_textarea(keyboard, input_);
        static const char *const keys[] = {"1", "2", "3", "4", "5", "6", "7",  "8",  "9",     "0",  "\n",
                                           "q", "w", "e", "r", "t", "y", "u",  "i",  "o",     "p",  "\n",
                                           "a", "s", "d", "f", "g", "h", "j",  "k",  "l",     "\n", "z",
                                           "x", "c", "v", "b", "n", "m", "\n", "BS", "Space", "OK", ""};
        static const auto widths = [] {
            std::array<lv_buttonmatrix_ctrl_t, 39> widths{};
            widths.fill(static_cast<lv_buttonmatrix_ctrl_t>(1));
            widths[37] = static_cast<lv_buttonmatrix_ctrl_t>(5);
            return widths;
        }();
        lv_keyboard_set_map(keyboard, LV_KEYBOARD_MODE_TEXT_LOWER, keys, widths.data());
        lv_obj_remove_event_cb(keyboard, lv_keyboard_def_event_cb);
        lv_obj_add_event_cb(
            keyboard,
            [](lv_event_t *e) {
                auto *self = static_cast<ExtensionView *>(lv_event_get_user_data(e));
                auto *keyboard = static_cast<lv_obj_t *>(lv_event_get_target(e));
                const auto selected = lv_buttonmatrix_get_selected_button(keyboard);
                if (selected == LV_BUTTONMATRIX_BUTTON_NONE)
                    return;
                const std::string key = lv_buttonmatrix_get_button_text(keyboard, selected);
                if (key == "BS")
                    lv_textarea_delete_char(self->input_);
                else if (key == "Space")
                    lv_textarea_add_text(self->input_, " ");
                else if (key != "OK")
                    lv_textarea_add_text(self->input_, key.c_str());
                if (self->pending_.action == ExtensionAction::None) {
                    self->pending_.action = key == "OK" ? ExtensionAction::Search : ExtensionAction::Input;
                    self->pending_.text = lv_textarea_get_text(self->input_);
                }
            },
            LV_EVENT_VALUE_CHANGED, this);
        lv_obj_set_style_bg_color(input_, lv_color_hex(round_ui::button), 0);
        lv_obj_set_style_text_color(input_, lv_color_hex(round_ui::ink), 0);
        lv_obj_set_style_border_width(input_, 0, 0);
        lv_obj_set_style_radius(input_, 24, 0);
        lv_obj_set_style_bg_opa(keyboard, 0, 0);
        lv_obj_set_style_bg_color(keyboard, lv_color_hex(round_ui::button), LV_PART_ITEMS);
        lv_obj_set_style_bg_opa(keyboard, 255, LV_PART_ITEMS);
        lv_obj_set_style_text_color(keyboard, lv_color_hex(round_ui::ink), LV_PART_ITEMS);
        lv_obj_set_style_radius(keyboard, 8, LV_PART_ITEMS);
        lv_obj_add_event_cb(
            input_,
            [](lv_event_t *e) {
                auto *self = static_cast<ExtensionView *>(lv_event_get_user_data(e));
                lv_obj_remove_flag(self->keyboard_, LV_OBJ_FLAG_HIDDEN);
                if (self->results_)
                    lv_obj_add_flag(self->results_, LV_OBJ_FLAG_HIDDEN);
            },
            LV_EVENT_FOCUSED, this);
        button(content_, "自动定位", 69, 187, 145, 42, ExtensionAction::Search, -1);
        button(content_, "搜索", 257, 187, 140, 42, ExtensionAction::Search, 0, true);
        message_ = ui::text(content_, "", 69, 152, 328, &toolbox_misans_20, ui::accent);
    } else if (state_.page == ExtensionPage::Details) {
        detail_ = round_ui::list(content_);
    }
}

void ExtensionView::forecast_page() {
    const auto data = state_.weather.forecast;
    const bool hourly = state_.page == ExtensionPage::Hourly;
    if (!data || (hourly ? data->hours.empty() : data->days.empty())) {
        ui::text(content_, "暂无预报", 80, 218, 306, &toolbox_misans_26);
        return;
    }
    if (!hourly) {
        double low = 1000, high = -1000;
        for (const auto &day : data->days) {
            if (day.low.empty() || day.high.empty()) continue;
            low = std::min(low, atof(day.low.c_str()));
            high = std::max(high, atof(day.high.c_str()));
        }
        auto* list = round_ui::list(content_);
        int row = 0, index = -1;
        for (const auto &day : data->days) {
            ++index;
            if (day.low.empty() || day.high.empty()) continue;
            auto* item = round_ui::row(list, row++, day.week.c_str(), day.day_condition.c_str());
            bind_action(item, ExtensionAction::Day, index);
            auto* range = round_ui::value(item, (day.low + "°  /  " + day.high + "°").c_str());
            lv_obj_align(range, LV_ALIGN_RIGHT_MID, -27, -10);
            const double scale = 104. / std::max(1., high - low);
            auto* track = ui::panel(item, 0, 0, 106, 6, 0x484848, 3);
            lv_obj_align(track, LV_ALIGN_RIGHT_MID, -27, 16);
            ui::panel(track, int((atof(day.low.c_str()) - low) * scale), 0,
                      std::max(2, int((atof(day.high.c_str()) - atof(day.low.c_str())) * scale)), 6, ui::accent, 3);
        }
        if (!row) ui::text(content_, "暂无预报", 80, 218, 306, &toolbox_misans_26);
        return;
    }
    const auto &hours = data->hours;
    double low = 1000, high = -1000, precip = 0, pop = -1;
    bool has_precip = false;
    for (const auto &h : hours) {
        const auto t = atof(h.temperature.c_str());
        low = std::min(low, t);
        high = std::max(high, t);
        if (!h.pop.empty()) pop = std::max(pop, atof(h.pop.c_str()));
        if (!h.precip.empty()) {
            has_precip = true;
            precip += atof(h.precip.c_str());
        }
    }
    auto* chart = ui::panel(content_, 38, 96, 390, 74, round_ui::card, 37);
    auto* list = round_ui::list(content_, 180, 72);
    hourly_points_.clear();
    for (size_t i = 0; i < hours.size(); ++i) {
        const auto& hour = hours[i];
        const int x = hours.size() == 1 ? 160 : 320 * i / (hours.size() - 1);
        const int y = 60 - int(46 * (atof(hour.temperature.c_str()) - low) / std::max(1., high - low));
        hourly_points_.push_back({static_cast<lv_value_precise_t>(x), static_cast<lv_value_precise_t>(y)});
        ui::panel(chart, 32+x, y-3, 6, 6, round_ui::blue, 3);
        auto name = hour.time.size() >= 16 ? hour.time.substr(11, 5) : hour.time;
        if (!hour.condition.empty()) name += " · " + hour.condition;
        const auto rain = !hour.pop.empty() ? "降水概率 " + hour.pop + "%" :
                          !hour.precip.empty() ? "降水 " + hour.precip + " mm" : "";
        auto* item = round_ui::row(list, i, name.c_str(), rain.empty() ? nullptr : rain.c_str(),
                                   &toolbox_icon_clock_28, round_ui::blue);
        lv_obj_remove_flag(item, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_width(lv_obj_get_child(item, 0), 180);
        auto* temp = round_ui::value(item, (hour.temperature+"°").c_str(), 75);
        lv_obj_set_style_text_font(temp, &toolbox_misans_26, 0);
        lv_obj_set_style_text_color(temp, lv_color_hex(round_ui::ink), 0);
        lv_obj_set_height(temp, toolbox_misans_26.line_height);
    }
    if (hours.size() > 1) {
        auto* line = lv_line_create(chart);
        lv_obj_set_pos(line, 35, 0);
        lv_line_set_points(line, hourly_points_.data(), hourly_points_.size());
        lv_obj_set_style_line_width(line, 3, 0);
        lv_obj_set_style_line_color(line, lv_color_hex(round_ui::blue), 0);
    }
    char rain[48];
    if (has_precip || pop >= 0) {
        std::string caption;
        if (pop >= 0) caption = "降水概率 " + std::to_string(int(pop)) + "%";
        if (has_precip) {
            snprintf(rain, sizeof(rain), "  降水 %.1f mm", precip);
            caption += rain;
        }
        ui::text(content_, caption.c_str(), 95, 397, 276, &toolbox_misans_16, round_ui::muted);
    }
}

void ExtensionView::confirmation() {
    if (dialog_) {
        lv_obj_delete(dialog_);
        dialog_ = nullptr;
    }
    if (!state_.confirm)
        return;
    dialog_ = ui::panel(root_, 0, 0, 466, 466);
    lv_obj_set_style_bg_opa(dialog_, 165, 0);
    lv_obj_add_flag(dialog_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_opa(dialog_, LV_OPA_COVER,0);
    ui::text(dialog_, "重置计数", 100,42,266,&toolbox_misans_26);
    auto* card = ui::panel(dialog_, 12,166,442,128,round_ui::card,64);
    lv_obj_center(ui::text(card, "确定重置计数？", 0,0,360,&toolbox_misans_26));
    round_ui::edge_style(button(dialog_,"取消",0,398,228,68,ExtensionAction::Cancel),false);
    round_ui::edge_style(button(dialog_,"确定重置",238,398,228,68,ExtensionAction::Confirm),true);
}

void ExtensionView::update(const ExtensionViewState &state, uint32_t now) {
    if (kind_ == Extension::Weather && built_ && state.page == built_page_ && state.day == state_.day &&
        state.weather.revision == state_.weather.revision && state.weather.forecast == state_.weather.forecast) {
        const auto &day = state.weather.day(state.day);
        const bool clear = day.code == 100 || day.code == 150;
        const unsigned interval = day.night && clear ? 100 : 33;
        if (drawing_ && day.valid && (day.night || !clear) && now - frame_at_ >= interval) {
            frame_at_ = now - (now - frame_at_) % interval;
            lv_obj_invalidate(drawing_);
        }
        return;
    }
    const bool settings_changed = state.sound != state_.sound || state.pin != state_.pin ||
                                  state.tolerance != state_.tolerance;
    const bool refresh_level = !built_ || state.page != state_.page || state.pin != state_.pin || state.valid != state_.valid;
    const bool level_changed = kind_ == Extension::Level && (refresh_level ||
        level_on_target(state) != level_on_target(state_));
    const int previous_arrow = level_arrow_step(state_.direction);
    const int next_arrow = level_arrow_step(state.direction);
    if (kind_ == Extension::Level && state.valid) {
        const double readings[] = {state.angle, state.x, state.y};
        for (unsigned i = 0; i < level_display_.size(); ++i) {
            // One extra centidegree of hysteresis beyond the rounding boundary.
            // The underlying measurement and on-target threshold stay unrounded.
            if (refresh_level || std::abs(readings[i] * 100 - level_display_[i]) >= 1.5)
                level_display_[i] = std::lround(readings[i] * 100);
        }
    }
    const auto& next_day = state.weather.day(state.day);
    const auto& old_day = state_.weather.day(state_.day);
    const bool weather_changed = !built_ || state.page != state_.page || state.day != state_.day ||
        next_day.valid != old_day.valid || next_day.code != old_day.code || next_day.night != old_day.night;
    const bool forecast_changed = state.weather.forecast != state_.weather.forecast;
    const bool weather_message_changed = state.weather.message != state_.weather.message;
    state_ = state;
    if (!built_ || built_page_ != state.page || (forecast_changed &&
        (state.page == ExtensionPage::Hourly || state.page == ExtensionPage::Daily))) {
        built_page_ = state.page;
        built_ = true;
        build();
    }
    if (built_confirm_ != state.confirm) {
        built_confirm_ = state.confirm;
        confirmation();
    }
    if (controls_ && !lv_obj_has_flag(controls_, LV_OBJ_FLAG_HIDDEN)) {
        const uint32_t age = now - revealed_at_;
        if (age >= 2300)
            lv_obj_add_flag(controls_, LV_OBJ_FLAG_HIDDEN);
        else
        {
            const auto opacity = age <= 2000 ? 255 : 255 * (2300 - age) / 300;
            if (lv_obj_get_style_opa(controls_, LV_PART_MAIN) != opacity)
                lv_obj_set_style_opa(controls_, opacity, 0);
        }
    }
    if (state.page == ExtensionPage::Main) {
        if (kind_ == Extension::Counter) {
            ui::set_text_fmt(time_, "%d", int(state.count));
            const auto *font = state.count < 100000      ? &toolbox_misans_98
                               : state.count < 100000000 ? &toolbox_misans_65
                                                         : &toolbox_misans_36;
            if (lv_obj_get_style_text_font(time_, LV_PART_MAIN) != font)
                lv_obj_set_style_text_font(time_, font, 0);
        } else if (kind_ == Extension::Timers) {
            label(time_, state.time);
            const auto* digits = state.time.size() > 5 ? &toolbox_misans_65 : &toolbox_misans_98;
            if (lv_obj_get_style_text_font(time_, LV_PART_MAIN) != digits) lv_obj_set_style_text_font(time_,digits,0);
            label(detail_, "设定时长  " + state.detail);
            const auto progress = std::clamp(static_cast<int>(state.progress * 1000), 0, 1000);
            if (lv_arc_get_value(ring_) != progress) lv_arc_set_value(ring_, progress);
            const char *action = state.timer == Countdown::State::Running  ? "暂停"
                                 : state.timer == Countdown::State::Paused ? "继续"
                                 : state.timer == Countdown::State::Done   ? "再来一次"
                                                                           : "开始";
            label(lv_obj_get_child(primary_, 0), action);
        } else if (kind_ == Extension::Level) {
            const auto tone = lv_color_hex(state.sound ? round_ui::teal : round_ui::muted);
            if (!lv_color_eq(lv_obj_get_style_image_recolor(primary_, LV_PART_MAIN), tone))
                lv_obj_set_style_image_recolor(primary_,tone,0);
            label(time_, state.valid ? number(level_display_[0] / 100.) + "°" : "--.--°");
            label(message_, state.frozen ? "HOLD" : state.pin ? "PIN " + number(state.target) + "°" : "PINPOINT");
            auto signed_angle = [](double value) {
                char text[24];
                snprintf(text, sizeof(text), "%+.2f", value);
                return std::string(text);
            };
            label(detail_,
                  state.valid ? "X " + signed_angle(level_display_[1] / 100.) + "°   Y " + signed_angle(level_display_[2] / 100.) + "°" : state.message);
        } else {
            const auto &day = state.weather.day(state.day);
            label(message_, state.weather.city.name.empty() ? "自动定位" : state.weather.city.name);
            label(detail_, day.date + " " + day.week + (state.weather.cached && day.valid ? " · 缓存" : ""));
            label(time_, state.day == 0
                             ? (day.temperature.empty() ? "--°" : day.temperature + "°")
                             : (day.low.empty() || day.high.empty() ? "--°" : day.low + "~" + day.high + "°"));
            const auto *font = state.day == 0 ? (day.temperature.size() > 2 ? &toolbox_misans_65 : &toolbox_misans_98)
                                              : &toolbox_misans_36;
            lv_obj_set_y(time_, 188 - font->line_height / 2);
            if (lv_obj_get_style_text_font(time_, LV_PART_MAIN) != font)
                lv_obj_set_style_text_font(time_, font, 0);
            label(values_[0], state.weather.busy ? state.weather.message : day.condition +
                (day.feels_like.empty() ? "" : " · 体感 " + day.feels_like + "°"));
            label(values_[1], day.valid ? "最高 " + day.high + "°   最低 " + day.low + "°" : state.weather.message);
            label(values_[2], day.humidity.empty() ? "湿度 --" : "湿度 " + day.humidity + "%");
            label(values_[3], day.power.empty() ? "风力 --" : "风 " + day.power);
            label(values_[4], state.day == 0 ? "AQI " + (day.aqi.empty() ? "--" : day.aqi) :
                  "UV " + (day.uv.empty() ? "--" : day.uv));
            if (previous_day_ != state.day) {
                previous_day_ = state.day;
                lv_anim_t a;
                lv_anim_init(&a);
                lv_anim_set_var(&a, content_);
                lv_anim_set_values(&a, 80, 255);
                lv_anim_set_duration(&a, 180);
                lv_anim_set_exec_cb(&a,
                                    [](void *o, int32_t v) { lv_obj_set_style_opa(static_cast<lv_obj_t *>(o), v, 0); });
                lv_anim_start(&a);
            }
        }
    } else if (state.page == ExtensionPage::Settings) {
        label(values_[0], state.sound ? "开启" : "关闭");
        label(values_[1], number(state.tolerance) + "°");
        label(values_[2], "清除");
        label(values_[3], "设置");
        label(values_[4], state.pin ? "退出" : "锁定");
        label(values_[5], "进入");
        if (settings_changed)
            lv_obj_send_event(lv_obj_get_parent(lv_obj_get_parent(values_[0])), LV_EVENT_REFRESH, nullptr);
    } else if (state.page == ExtensionPage::Calibration)
        label(message_, state.message);
    else if (state.page == ExtensionPage::City) {
        label(message_, state.weather.message);
        if (city_revision_ != state.weather.revision) {
            city_revision_ = state.weather.revision;
            if (results_) {
                lv_obj_delete(results_);
                results_ = nullptr;
            }
            if (state.weather.cities.empty()) {
                lv_obj_remove_flag(keyboard_, LV_OBJ_FLAG_HIDDEN);
            } else {
                lv_obj_add_flag(keyboard_, LV_OBJ_FLAG_HIDDEN);
                results_ = round_ui::list(content_, 238);
                lv_obj_set_height(results_, 160);
                auto *list = results_;
                for (size_t i = 0; i < state.weather.cities.size(); ++i) {
                    auto* city = round_ui::row(list, i, state.weather.cities[i].name.c_str(), nullptr,
                                               &toolbox_icon_weather_28, round_ui::blue, true);
                    bind_action(city, ExtensionAction::City, i);
                }
            }
        }
    } else if (state.page == ExtensionPage::Details &&
               (weather_changed || forecast_changed || weather_message_changed)) {
        const auto &day = state.weather.day(state.day);
        const int offset = lv_obj_get_scroll_y(detail_);
        lv_obj_clean(detail_);
        int count = 0;
        auto add = [&](const char* key, const std::string& value, const char* unit = "") {
            if (value.empty()) return;
            const auto text = value + unit;
            auto* row = round_ui::row(detail_, count++, key);
            lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);
            auto* out = round_ui::value(row, text.c_str(), 210);
            lv_point_t size{};
            lv_text_get_size(&size, text.c_str(), &toolbox_misans_20, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            if (size.x > 210) lv_label_set_long_mode(out, LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
        };
        add("天气", day.condition);
        add("夜间", day.night_condition);
        add("体感", day.feels_like, "°");
        add("湿度", day.humidity, "%");
        add("风向", day.direction);
        add("风力", day.power);
        add("风速", day.wind, " km/h");
        add("降水概率", day.probability, "%");
        add("降水", day.precipitation, " mm");
        add("能见度", day.visibility, " km");
        add("气压", day.pressure, " hPa");
        add("紫外线", day.uv);
        add("云量", day.cloud, "%");
        add("AQI", day.aqi);
        add("等级", day.category);
        add("污染物", day.pollutants);
        add("预警", day.warning);
        add("日出", day.sunrise);
        add("日落", day.sunset);
        add("更新", day.updated);
        if (!count) add("天气", state.weather.message.empty() ? "暂无预报" : state.weather.message);
        lv_obj_update_layout(detail_);
        lv_obj_scroll_to_y(detail_, offset, LV_ANIM_OFF);

    }
    if (drawing_ && (level_changed || (kind_ == Extension::Weather && weather_changed))) {
        frame_at_ = now;
        lv_obj_invalidate(drawing_);
    } else if (drawing_ && kind_ == Extension::Level && state.valid && !level_on_target(state) &&
               previous_arrow != next_arrow) {
        lv_area_t area;
        lv_obj_get_coords(drawing_, &area);
        invalidate_level_arrow(drawing_, area, previous_arrow);
        invalidate_level_arrow(drawing_, area, next_arrow);
    }
}

void ExtensionView::draw(lv_event_t *event) {
    auto *self = static_cast<ExtensionView *>(lv_event_get_user_data(event));
    auto *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(static_cast<lv_obj_t *>(lv_event_get_target(event)), &area);
    auto rect = [&](int x, int y, int w, int h, uint32_t color, int radius, int opacity = 255) {
        lv_draw_rect_dsc_t desc;
        lv_draw_rect_dsc_init(&desc);
        desc.bg_color = lv_color_hex(color);
        desc.bg_opa = opacity;
        desc.radius = radius;
        lv_area_t box = {area.x1 + x, area.y1 + y, area.x1 + x + w - 1, area.y1 + y + h - 1};
        lv_draw_rect(layer, &desc, &box);
    };
    auto line = [&](double x, double y, double xx, double yy, uint32_t color, int width) {
        lv_draw_line_dsc_t desc;
        lv_draw_line_dsc_init(&desc);
        desc.color = lv_color_hex(color);
        desc.width = width;
        desc.p1 = {static_cast<lv_value_precise_t>(area.x1 + x), static_cast<lv_value_precise_t>(area.y1 + y)};
        desc.p2 = {static_cast<lv_value_precise_t>(area.x1 + xx), static_cast<lv_value_precise_t>(area.y1 + yy)};
        lv_draw_line(layer, &desc);
    };
    const auto &state = self->state_;
    if (self->kind_ == Extension::Level) {
        const uint32_t bg =
            level_on_target(state) ? (state.pin ? 0x185fc8 : 0x168e49) : 0x050505;
        rect(0, 0, 466, 466, bg, 233);
        const auto& clip = layer->_clip_area;
        const lv_point_t center{area.x1 + 233, area.y1 + 233};
        const int dx = std::max(std::abs(clip.x1 - center.x), std::abs(clip.x2 - center.x));
        const int dy = std::max(std::abs(clip.y1 - center.y), std::abs(clip.y2 - center.y));
        // The directional marker moves inside the static ring.
        if (dx * dx + dy * dy >= 163 * 163) {
            for (int angle = 0; angle < 360; angle += 5) {
                const double a = angle * .017453293;
                const int r = angle % 30 ? 205 : 199;
                line(233 + r * cos(a), 233 + r * sin(a), 233 + 214 * cos(a), 233 + 214 * sin(a), 0xaab5ba, 2);
            }
            lv_draw_arc_dsc_t arc;
            lv_draw_arc_dsc_init(&arc);
            arc.color = lv_color_white();
            arc.width = 7;
            arc.radius = 171;
            arc.center = center;
            arc.start_angle = 205;
            arc.end_angle = 335;
            lv_draw_arc(layer, &arc);
            arc.start_angle = 25;
            arc.end_angle = 155;
            lv_draw_arc(layer, &arc);
        }
        if (state.valid && !level_on_target(state)) {
            const auto points = level_arrow(area, level_arrow_step(state.direction));
            lv_draw_triangle_dsc_t triangle;
            lv_draw_triangle_dsc_init(&triangle);
            triangle.color = lv_color_white();
            std::copy(points.begin(), points.end(), triangle.p);
            lv_draw_triangle(layer, &triangle);
        }
        return;
    }
    const double t = lv_tick_get() / 1000.;
    const auto &day = state.weather.day(state.day);
    if (!day.valid) {
        rect(0, 0, 466, 466, 0, 0);
        return;
    }
    const int code = day.code;
    const bool clear = code == 100 || code == 150, partly = code == 101 || code == 102 || code == 103 || code == 151 || code == 153;
    const bool snow = code >= 400 && code < 500, wet = code >= 300 && code < 400, fog = code >= 500 && code < 520;
    if (day.night)
        for (int i = 0; i < 14; ++i)
            rect((i * 137) % 166, (i * 83) % 100, 3, 3, 0xdce8ff, 2, 120 + 70 * sin(t + i));
    if (clear || partly) {
        int x = clear ? 83 : 60, y = clear ? 71 : 55;
        if (!day.night) for (int i = 0; i < 8; ++i) {
            double a = i * 3.14159265 / 4;
            line(x + 44*cos(a), y + 44*sin(a), x + 54*cos(a), y + 54*sin(a), round_ui::amber, 6);
        }
        rect(x-35, y-35, 70, 70, day.night ? 0xdce8ff : round_ui::amber, 35);
        if (day.night) rect(x-13, y-41, 55, 55, 0, 28);
    }
    if (!clear) {
        const int x = 18 + 7*sin(t*.65), y = wet || snow || fog ? 41 : 62;
        rect(x+28,y-23,76,76,0xc7e2ff,38);
        rect(x,y+5,56,56,0xc7e2ff,28);
        rect(x+75,y+1,60,60,0xc7e2ff,30);
        rect(x+26,y+15,80,46,0xc7e2ff,0);
        if (fog) for (int i = 0; i < 3; ++i)
            rect(30 + 9*sin(t+i), 109+i*12, 107, 5, 0xbcbcbc, 3);
    }
    if (wet || snow) for (int i = 0; i < 8; ++i) {
        const bool flake = snow || (code == 313 && i % 2 == 0) || code == 304;
        const int y = 103 + int(i*17 + t*(flake ? 25 : 64)) % 33;
        const int x = 34 + i*15 + (flake ? 3*sin(t+i) : 0);
        if (flake) rect(x, y, 5, 5, 0xe6f2ff, 3, 210);
        else line(x, y, x-3, y+8, round_ui::blue, code >= 307 ? 4 : 2);
    }
    if ((code == 302 || code == 303 || code == 304) && fmod(t, 9) < .15) {
        line(93, 75, 76, 99, 0xffc16e, 6);
        line(76, 99, 94, 99, 0xffc16e, 6);
        line(94, 99, 76, 127, 0xffc16e, 6);
    }
}
} // namespace toolbox
