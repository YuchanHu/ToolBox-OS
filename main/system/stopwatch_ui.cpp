#include "stopwatch_ui.h"
#include "round_ui.h"
namespace toolbox {
StopwatchPage::StopwatchPage(std::function<void()> back, std::function<void()> left, std::function<void()> toggle)
    : back_(std::move(back)), left_(std::move(left)), toggle_(std::move(toggle))
{
    root_ = ui::round_page(lv_screen_active());
    auto* back_button = round_ui::heading(root_, "秒表", [](lv_event_t*) {}, "记录 0");
    lv_obj_add_event_cb(back_button, [](lv_event_t* e) { static_cast<StopwatchPage*>(lv_event_get_user_data(e))->back_(); }, LV_EVENT_CLICKED, this);
    time_ = ui::text(root_, "", 0, 0, LV_SIZE_CONTENT, &toolbox_misans_98);
    lv_label_set_text_static(time_, time_text_);
    fraction_ = ui::text(root_, "", 0, 0, LV_SIZE_CONTENT, &toolbox_misans_lighting_45, round_ui::blue);
    lv_label_set_text_static(fraction_, fraction_text_);
    left_button_ = ui::button(root_, "计圈", 0, 398, 228, 68, [](lv_event_t*) {});
    round_ui::edge_style(left_button_, false);
    lv_obj_add_event_cb(left_button_, [](lv_event_t* e) { static_cast<StopwatchPage*>(lv_event_get_user_data(e))->left_(); }, LV_EVENT_CLICKED, this);
    action_ = ui::button(root_, "开始", 238,398,228,68, [](lv_event_t*) {});
    round_ui::edge_style(action_, true);
    lv_obj_add_event_cb(action_, [](lv_event_t* e) { static_cast<StopwatchPage*>(lv_event_get_user_data(e))->toggle_(); }, LV_EVENT_CLICKED, this);
    records_button_ = round_ui::circle(root_, &toolbox_icon_clock_28, true);
    auto open = [](lv_event_t* e) {
        static_cast<StopwatchPage*>(lv_event_get_user_data(e))->records_requested_ = true;
    };
    lv_obj_add_event_cb(records_button_, open, LV_EVENT_CLICKED, this);
    auto* count = lv_obj_get_child(root_,2);
    lv_obj_add_flag(count, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(count, open, LV_EVENT_CLICKED, this);
    for (int i=0; i<2; ++i) {
        auto* row = recent_[i] = ui::panel(root_, i ? 51 : 18,225+77*i,i ? 364 : 430,67,round_ui::card,34);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(row, open, LV_EVENT_CLICKED, this);
        recent_name_[i] = ui::text(row,"",0,0,115,&toolbox_misans_23,i ? round_ui::purple : round_ui::teal);
        lv_obj_align(recent_name_[i],LV_ALIGN_LEFT_MID,16,0);
        recent_time_[i] = ui::text(row,"",0,0,222,&toolbox_misans_26);
        lv_obj_set_style_text_align(recent_time_[i],LV_TEXT_ALIGN_RIGHT,0);
        lv_obj_align(recent_time_[i],LV_ALIGN_RIGHT_MID,-26,0);
    }
    ring_ = lv_arc_create(root_);
    lv_obj_remove_style_all(ring_);
    lv_obj_set_size(ring_,464,464);
    lv_obj_center(ring_);
    lv_obj_remove_flag(ring_,LV_OBJ_FLAG_CLICKABLE);
    lv_arc_set_bg_angles(ring_,0,360);
    lv_arc_set_rotation(ring_,270);
    lv_arc_set_range(ring_,0,600);
    lv_obj_set_style_arc_width(ring_,5,LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(ring_,lv_color_hex(round_ui::blue),LV_PART_INDICATOR);
    records_page_ = ui::panel(root_, 0, 0, 466, 466);
    lv_obj_add_flag(records_page_, LV_OBJ_FLAG_CLICKABLE);
    round_ui::heading(records_page_, "计圈记录", [](lv_event_t*) {}, "0 圈");
    lv_obj_add_event_cb(lv_obj_get_child(records_page_, 1), [](lv_event_t* e) {
        lv_obj_add_flag(static_cast<StopwatchPage*>(lv_event_get_user_data(e))->records_page_, LV_OBJ_FLAG_HIDDEN);
    }, LV_EVENT_CLICKED, this);
    records_list_ = round_ui::list(records_page_);
    lv_obj_add_flag(records_page_, LV_OBJ_FLAG_HIDDEN);
    // The display task can flush before the first onRunning() call.
    update(0, model::Stopwatch::State_t::Stopped, {});
}
StopwatchPage::~StopwatchPage() { lv_obj_delete(root_); }
void StopwatchPage::update(uint32_t elapsed, model::Stopwatch::State_t state, const std::vector<uint32_t>& laps)
{
    if (lv_obj_has_flag(records_page_, LV_OBJ_FLAG_HIDDEN)) {
        const int progress = (elapsed / 100) % 600;
        if (lv_arc_get_value(ring_) != progress) lv_arc_set_value(ring_,progress);
        if (displayed_second_ != elapsed / 1000 || lap_count_ != laps.size()) {
            displayed_second_ = elapsed / 1000;
            const bool hours = elapsed >= 3600000;
            if (hours)
                std::snprintf(time_text_, sizeof(time_text_), "%02u:%02u:%02u",
                    unsigned(elapsed/3600000),unsigned(elapsed/60000%60),unsigned(displayed_second_%60));
            else
                std::snprintf(time_text_, sizeof(time_text_), "%02u:%02u", unsigned(elapsed/60000),unsigned(displayed_second_%60));
            const auto* font = elapsed >= 360000000 ? &toolbox_misans_semibold_36 :
                               hours ? &toolbox_misans_65 : &toolbox_misans_98;
            lv_obj_set_style_text_font(time_,font,0);
            lv_point_t size{};
            lv_text_get_size(&size, time_text_, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            const int width = size.x;
            const int x = (466-width-74)/2;
            const int baseline = laps.empty() ? 266 : 193;
            lv_obj_set_pos(time_,x,baseline-font->line_height+font->base_line);
            lv_obj_set_pos(fraction_,x+width,baseline-toolbox_misans_lighting_45.line_height+toolbox_misans_lighting_45.base_line);
            lv_label_set_text_static(time_, time_text_);
        }
        if (displayed_fraction_ != (elapsed / 10) % 100) {
            displayed_fraction_ = (elapsed / 10) % 100;
            fraction_text_[1] = '0' + displayed_fraction_ / 10;
            fraction_text_[2] = '0' + displayed_fraction_ % 10;
            lv_label_set_text_static(fraction_, fraction_text_);
        }
    }
    if (!state_initialized_ || displayed_state_ != state) {
        state_initialized_ = true;
        displayed_state_ = state;
        lv_label_set_text(lv_obj_get_child(action_, 0), state == model::Stopwatch::State_t::Running ? "暂停" : state == model::Stopwatch::State_t::Paused ? "继续" : "开始");
        lv_label_set_text(lv_obj_get_child(left_button_, 0), state == model::Stopwatch::State_t::Paused ? "复位" : "计圈");
        lv_obj_set_state(left_button_, LV_STATE_DISABLED, state == model::Stopwatch::State_t::Stopped);
        lv_obj_set_style_opa(left_button_, state == model::Stopwatch::State_t::Stopped ? LV_OPA_50 : LV_OPA_COVER, 0);
    }
    if (lap_count_ != laps.size()) {
        lap_count_ = laps.size();
        ui::set_text_fmt(lv_obj_get_child(records_page_, 2), "%u 圈", unsigned(lap_count_));
        lv_label_set_text_fmt(lv_obj_get_child(root_,2), "记录 %u", static_cast<unsigned>(lap_count_));
        for (size_t i=0; i<2; ++i) {
            lv_obj_set_flag(recent_[i],LV_OBJ_FLAG_HIDDEN,i>=laps.size());
            if (i>=laps.size()) continue;
            const auto index = laps.size()-1-i;
            const auto ms = laps[index];
            ui::set_text_fmt(recent_name_[i],"第 %u 圈", unsigned(index+1));
            ui::set_text_fmt(recent_time_[i],"%02u:%02u.%02u",unsigned(ms/60000),unsigned(ms/1000%60),unsigned(ms/10%100));
        }
        lv_obj_set_state(records_button_, LV_STATE_DISABLED, laps.empty());
        if (laps.empty()) {
            lv_obj_add_flag(records_page_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clean(records_list_);
            rendered_laps_ = 0;
        }
    }
    if (records_requested_) {
        records_requested_ = false;
        if (!laps.empty()) lv_obj_remove_flag(records_page_, LV_OBJ_FLAG_HIDDEN);
    }
    if (lv_obj_has_flag(records_page_, LV_OBJ_FLAG_HIDDEN)) return;
    while (rendered_laps_ < laps.size()) {
        const size_t index = rendered_laps_++;
        char caption[32], value[24];
        std::snprintf(caption, sizeof(caption), "第%u圈", static_cast<unsigned>(index + 1));
        const auto time = laps[index];
        std::snprintf(value, sizeof(value), "%02u:%02u:%02u.%02u", static_cast<unsigned>(time / 3600000),
            static_cast<unsigned>(time / 60000 % 60), static_cast<unsigned>(time / 1000 % 60), static_cast<unsigned>(time / 10 % 100));
        const auto split = time - (index ? laps[index-1] : 0);
        char segment[32];
        std::snprintf(segment,sizeof(segment),"+%02u:%02u.%02u",unsigned(split/60000),unsigned(split/1000%60),unsigned(split/10%100));
        auto* row = round_ui::row(records_list_, 0, caption, segment);
        round_ui::value(row,value);
        lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_move_to_index(row, 0);
        if (rendered_laps_ == laps.size()) {
            for (unsigned i=0; i<rendered_laps_; ++i) {
                auto* item = lv_obj_get_child(records_list_,i);
                lv_obj_set_y(item,i*round_ui::pitch);
            }
            round_ui::layout_rows(records_list_);
        }
    }
}
}
