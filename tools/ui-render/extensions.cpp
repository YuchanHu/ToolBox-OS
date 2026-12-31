#include <apps/app_counter/app_counter.h>
#include <apps/app_timers/app_timers.h>
#include <apps/app_level/app_level.h>
#include <apps/app_weather/app_weather.h>
#include <cJSON.h>
#include <cmath>
#include <fstream>
#include <hal/hal.h>
#include <hal/utils/settings/settings.h>
#include <iostream>
#include <iterator>
#include <system/weather_decode.h>
#include <system/touch_input.h>
extern toolbox::TouchHistory input_history;
extern void require_glyphs(lv_obj_t*);

extern void advance(unsigned);
extern void screenshot(const char *);
extern void require(bool, const char *);
extern lv_obj_t *find_text(lv_obj_t *, const char *);
extern void require_menu_row(lv_obj_t*, const char*);
extern std::vector<uint32_t> framebuffer;
extern unsigned flushed_pixels;
extern bool full_render;

namespace audio {
void play_tone(int, float, float) {}
void play_tone_from_midi(int, float, float) { ++GetHAL().tone_count; }
void stop() {}
} // namespace audio
namespace toolbox {
WeatherService::WeatherService() {
    std::ifstream input(TOOLBOX_UI_SOURCE_DIR "/fixtures/weather-uapi.json");
    std::string body((std::istreambuf_iterator<char>(input)), {});
    auto *json = cJSON_Parse(body.c_str());
    require(decode_weather(result_, json), "Load weather for button tests");
    cJSON_Delete(json);
}
WeatherService::~WeatherService() {}
WeatherResult WeatherService::snapshot() {
    return result_;
}
void WeatherService::search(const std::string &) {}
void WeatherService::refresh(const WeatherCity &) {}
} // namespace toolbox
namespace {
void click(const char *text) {
    auto *caption = find_text(lv_screen_active(), text);
    require(caption != nullptr, text);
    lv_obj_send_event(lv_obj_get_parent(caption), LV_EVENT_CLICKED, nullptr);
}
void poll(mooncake::AppAbility &app, bool a, bool b, int duration = 80) {
    GetHAL().rawA = a;
    GetHAL().rawB = b;
    for (int t = 0; t < duration; t += 10) {
        advance(10);
        app.baseUpdate();
    }
}
void key(mooncake::AppAbility &app, bool a, int duration = 50) {
    poll(app, a, !a, duration);
    poll(app, false, false);
}
void open(mooncake::AppAbility &app) {
    GetHAL().rawA = GetHAL().rawB = false;
    app.baseCreate();
    app.open();
    app.baseUpdate();
    poll(app, false, false);
}
void close(mooncake::AppAbility &app) {
    app.close();
    app.baseUpdate();
}
} // namespace
void check_extensions() {
    using namespace toolbox;
    Countdown timer;
    timer.reset(1000000);
    timer.toggle(0);
    timer.tick(200000);
    timer.toggle(200000);
    require(timer.remaining == 800000 && timer.state == Countdown::State::Paused,
            "Monotonic pause must retain exact remaining time");
    timer.toggle(10000000);
    require(!timer.tick(10799999) && timer.tick(10800000) && !timer.tick(12000000), "Completion must happen once");
    timer.reset(timer.duration);
    require(timer.remaining == 1000000 && timer.state == Countdown::State::Ready, "Reset restores original duration");
    LevelReading level;
    double bias[3]{}, target[3]{0, 0, 1};
    level.sample(.1, .2, .974679434, bias, target, true);
    require(level.valid && std::abs(level.tilt - 12.920966) < .01, "Level total inclination must use both axes");
    const double pin[] = {level.x, level.y, level.z};
    level.sample(.1, .2, .974679434, bias, pin, true);
    require(level.error < .001, "PIN must compare full gravity direction");
    level.sample(0, 0, 0, bias, target, true);
    require(!level.valid, "Invalid gravity cannot become a level reading");

    {
        auto* cached = cJSON_Parse(R"({"query":"adcode:110000","saved":1794999600,"city":"北京",
            "report_time":"2026-11-17 19:00:00","temperature":7,
            "hours":[["2026-11-17 20:00:00","6","5","0"]]})");
        WeatherResult result;
        result.city.name = "东京";
        require(!decode_cached_weather(result, cached, "city:东京") && result.city.name == "东京" && !result.forecast,
                "A weather cache from another city must not replace the current city or its forecast");
        require(decode_cached_weather(result, cached, "adcode:110000") && result.city.name == "北京" &&
                result.forecast->hours.size() == 1 && result.forecast->hours.front().temperature == "6",
                "The compact offline forecast must restore the matching city's hourly samples");
        cJSON_Delete(cached);
    }

    for (auto kind : {Extension::Level, Extension::Timers, Extension::Counter, Extension::Weather}) {
        ExtensionViewState state;
        state.kind = kind;
        state.count = 128;
        state.time = "06:32";
        state.detail = "10 分钟";
        state.progress = .65;
        state.timer = Countdown::State::Running;
        state.valid = true;
        state.angle = 2.35;
        state.x = 1.41;
        state.y = -1.88;
        state.direction = -40;
        state.error = 2.35;
        const char *names[] = {"counter-main", "timers-run", "level-live", "weather-empty"};
        ExtensionView view(kind);
        view.update(state, lv_tick_get());
        advance(40);
        screenshot(names[static_cast<int>(kind)]);
        if (kind == Extension::Level || kind == Extension::Timers) {
            require(!view.controls_visible(), "Main controls must start hidden");
            view.reveal(lv_tick_get());
            view.update(state, lv_tick_get());
            advance(40);
            screenshot((std::string(names[static_cast<int>(kind)]) + "-controls").c_str());
            advance(2100);
            view.update(state, lv_tick_get());
            require(view.controls_visible(), "Controls must fade after two seconds");
            advance(250);
            view.update(state, lv_tick_get());
            require(!view.controls_visible(), "Faded controls must leave hit testing");
        }
        if (kind == Extension::Level) {
            lv_refr_now(nullptr);
            flushed_pixels = 0;
            state.direction = 138.5;
            view.update(state, lv_tick_get());
            lv_refr_now(nullptr);
            if (!full_render)
                require(flushed_pixels > 0 && flushed_pixels < 4000, "Moving the level arrow must refresh only its two positions");
            const auto partial_arrow = framebuffer;
            lv_obj_invalidate(lv_screen_active());
            lv_refr_now(nullptr);
            require(framebuffer == partial_arrow, "Level pointer motion must match a complete redraw with no old pixels");
            state.error = 0;
            state.angle = 0;
            view.update(state, lv_tick_get());
            advance(40);
            screenshot("level-zero");
            state.pin = true;
            state.target = 12;
            state.angle = 12;
            view.update(state, lv_tick_get());
            advance(40);
            screenshot("level-pin");
            state.page = ExtensionPage::Settings;
            view.update(state, lv_tick_get());
            screenshot("level-settings");
            advance(420);
            auto* level_row = lv_obj_get_parent(find_text(lv_screen_active(), "提示音"));
            auto* options = lv_obj_get_parent(level_row);
            lv_obj_invalidate(options);
            lv_refr_now(nullptr);
            const auto enabled = framebuffer;
            state.sound = false;
            view.update(state, lv_tick_get());
            lv_obj_invalidate(options);
            lv_refr_now(nullptr);
            require(enabled != framebuffer && find_text(level_row, "关闭"), "Changed values must invalidate the row cache");
        }
        if (kind == Extension::Counter) {
            state.confirm = true;
            view.update(state, lv_tick_get());
            screenshot("counter-confirm");
        }
        if (kind == Extension::Timers) {
            state.page = ExtensionPage::Presets;
            view.update(state, lv_tick_get());
            screenshot("timers-presets");
            state.page = ExtensionPage::Custom;
            state.values = {0, 10, 0};
            view.update(state, lv_tick_get());
            screenshot("timers-custom");
            auto move = [&](int16_t x, int16_t end) {
                input_history.push({true, x, 242, lv_tick_get()});
                advance(32);
                input_history.push({true, x, end, lv_tick_get()});
                advance(32);
                input_history.push({false, x, end, lv_tick_get()});
                advance(190);
                auto e = view.take_event();
                require(e.action == ExtensionAction::SetTime, "Time picker drag commits the selected value");
                return e.time;
            };
            require(move(97,306)[0] == 99, "Hours wrap from zero to 99");
            require(move(229,178)[1] == 11, "Minute wheel advances independently");
            auto values = move(360,306);
            require(values[0] == 99 && values[1] == 11 && values[2] == 59, "Three wheels retain independent values");
            click("使用");
            auto e = view.take_event();
            require(e.action == ExtensionAction::Confirm && e.time == values, "Use sends the complete selected time");
            state.page = ExtensionPage::Main;
            state.time = state.detail = "99:11:59";
            view.update(state, lv_tick_get());
            advance(100);
            require_glyphs(lv_obj_get_child(lv_screen_active(), -1));
            screenshot("timers-hours");
        }
        if (kind == Extension::Weather) {
            state.page = ExtensionPage::City;
            view.update(state, lv_tick_get());
            auto* root=lv_obj_get_child(lv_screen_active(),-1);
            auto* content=lv_obj_get_child(root,0);
            lv_obj_t* keyboard=nullptr;
            for(uint32_t i=0;i<lv_obj_get_child_count(content);++i){
                auto* child=lv_obj_get_child(content,i);
                if(lv_obj_check_type(child,&lv_keyboard_class))keyboard=child;
            }
            require(keyboard!=nullptr,"City search must have a visible keyboard");
            lv_obj_update_layout(keyboard);lv_area_t bounds;lv_obj_get_coords(keyboard,&bounds);
            const int dx = std::max(234-bounds.x1, bounds.x2-234);
            const int dy = std::max(233-bounds.y1, bounds.y2-233);
            require(dx*dx + dy*dy < 233*233,"The entire city keyboard must fit inside the round display");
            lv_buttonmatrix_set_selected_button(keyboard,10);
            lv_obj_send_event(keyboard,LV_EVENT_VALUE_CHANGED,nullptr);
            auto typed=view.take_event();
            require(typed.action==ExtensionAction::Input&&typed.text=="q","Keyboard must insert each character once");
            lv_buttonmatrix_set_selected_button(keyboard,38);
            lv_obj_send_event(keyboard,LV_EVENT_VALUE_CHANGED,nullptr);
            require(view.take_event().action==ExtensionAction::Search,"Keyboard OK starts city search");
            screenshot("weather-city");
            lv_textarea_set_text(lv_keyboard_get_textarea(keyboard), "beijing");
            ++state.weather.revision;
            state.weather.cities = {{"city", "北京", "北京"}};
            state.weather.message = "选择城市";
            view.update(state, lv_tick_get());
            require_menu_row(lv_screen_active(), "北京");
            screenshot("weather-city-results");
        }
    }
    {
        std::ifstream input(TOOLBOX_UI_SOURCE_DIR "/fixtures/weather-uapi.json");
        std::string body((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
        auto *json = cJSON_Parse(body.c_str());
        require(json != nullptr, "Real domestic API response fixture missing");
        ExtensionViewState state;
        state.kind = Extension::Weather;
        state.weather.city.name = "北京";
        require(decode_weather(state.weather, json), "Production parser must decode real domestic response");
        cJSON_Delete(json);
        require(state.weather.day(0).temperature == "7" && state.weather.day(1).high == "7" &&
                    state.weather.forecast->days.size() == 7 && state.weather.day(0).code == 101,
                "Missing probability cannot become fabricated data");
        ExtensionView view(Extension::Weather);
        view.update(state, lv_tick_get());
        advance(40);
        screenshot("weather-today");
        input_history.push({true, 260, 177, lv_tick_get()});
        advance(40);
        input_history.push({true, 260, 264, lv_tick_get()});
        advance(40);
        input_history.push({false, 260, 264, lv_tick_get()});
        advance(40);
        require(view.take_event().action == ExtensionAction::Refresh, "Pulling the weather from the middle refreshes it");
        state.page = ExtensionPage::Details;
        view.update(state, lv_tick_get());
        advance(40);
        screenshot("weather-details");
        state.page = ExtensionPage::Daily;
        view.update(state, lv_tick_get());
        advance(40);
        screenshot("weather-week");
        state.page = ExtensionPage::Hourly;
        view.update(state, lv_tick_get());
        require(find_text(lv_screen_active(), "暂无预报"), "Missing hours must show empty state");
        std::ifstream international(TOOLBOX_UI_SOURCE_DIR "/fixtures/weather-tokyo.json");
        std::string tokyo((std::istreambuf_iterator<char>(international)), {});
        auto *jp = cJSON_Parse(tokyo.c_str());
        auto domestic = state.weather;
        require(decode_weather(state.weather, jp), "Tokyo without adcode must decode");
        cJSON_Delete(jp);
        const auto &hours = state.weather.forecast->hours;
        require(state.weather.forecast->days.size() == 3 && hours.size() == 10 &&
                hours.front().time.substr(11, 5) == "14:00" && !hours.front().pop.empty() &&
                !hours.front().precip.empty(), "Tokyo local dates and hourly precip/pop");
        view.update(state, lv_tick_get());
        advance(40);
        screenshot("weather-hourly");
        auto* hourly = lv_obj_get_parent(lv_obj_get_parent(find_text(lv_screen_active(), "降水概率 8%")));
        require(lv_obj_get_child_count(hourly) == hours.size() && lv_obj_get_scroll_bottom(hourly) == 7 * 72,
                "All hourly samples must be reachable below the chart");
        advance(600);
        lv_obj_scroll_to_y(hourly, 7 * 72, LV_ANIM_OFF);
        lv_refr_now(nullptr);
        const auto cached_hours = framebuffer;
        lv_obj_send_event(hourly, LV_EVENT_REFRESH, nullptr);
        lv_obj_invalidate(hourly);
        lv_refr_now(nullptr);
        require(cached_hours == framebuffer, "Compact cached rows should retain temperatures and badges");
        state.weather = domestic;
        state.page = ExtensionPage::Main;
        state.day = 1;
        view.update(state, lv_tick_get());
        advance(200);
        screenshot("weather-tomorrow");
        state.day = 0;
        auto animation = std::make_shared<Forecast>(*state.weather.forecast);
        state.weather.forecast = animation;
        animation->days[0].code = 100;
        animation->days[0].condition = "晴";
        view.update(state, lv_tick_get());
        advance(200);
        screenshot("weather-sun");
        for (int code : {103, 104, 501, 309, 305, 307, 313, 400, 404, 302, 304}) {
            animation = std::make_shared<Forecast>(*animation);
            state.weather.forecast = animation;
            animation->days[0].code = code;
            view.update(state, lv_tick_get());
            advance(40);
            screenshot(("weather-animation-" + std::to_string(code)).c_str());
        }
        animation = std::make_shared<Forecast>(*animation);
        state.weather.forecast = animation;
        animation->days[0].night = true;
        animation->days[0].code = 100;
        view.update(state, lv_tick_get());
        advance(40);
        screenshot("weather-night");
    }
    level.sample(0, 0, 1, bias, target, true);
    for (int i = 0; i < 12; ++i)
        level.sample(0, 0, -1, bias, target, false);
    require(level.tilt > 179, "Gravity filter must follow an upside-down transition");
    // Actual Mooncake lifecycle + real button debouncer, without radio or sensor fixtures in production.
    Settings settings("extensions", true);
    settings.SetInt("count", 0);
    {
        AppCounter app;
        open(app);
        const int initial = GetHAL().vibration_count;
        key(app, false);
        require(find_text(lv_screen_active(), "1") && GetHAL().vibration_count == initial + 1,
                "B adds once and vibrates once");
        key(app, true, 650);
        require(find_text(lv_screen_active(), "确定重置计数？"), "Hold A opens confirmation");
        key(app, true);
        require(find_text(lv_screen_active(), "1"), "Physical key must not confirm reset");
        click("确定重置");
        poll(app, false, false);
        require(find_text(lv_screen_active(), "0"), "Screen confirm resets counter");
        key(app, true);
        require(GetHAL().vibration_count == initial + 3, "Zero boundary is not a valid decrement");
        key(app, false);
        close(app);
    }
    {
        AppCounter app;
        open(app);
        require(find_text(lv_screen_active(), "1"), "Count survives reopen");
        close(app);
    }
    {
        AppTimers app;
        open(app);
        click("1 分钟");
        poll(app, false, false);
        key(app, false);
        poll(app, false, false, 1500);
        key(app, false);
        require(find_text(lv_screen_active(), "00:59"), "B pauses elapsed timer");
        poll(app, false, false, 1200);
        require(find_text(lv_screen_active(), "00:59"), "Paused timer stays fixed");
        key(app, true);
        require(find_text(lv_screen_active(), "01:00"), "A restores original timer immediately");
        close(app);
    }
    {
        AppWeather app;
        open(app);
        const int feedback = GetHAL().vibration_count;
        key(app, true);
        require(GetHAL().vibration_count == feedback, "Today boundary has no extra key feedback");
        key(app, false);
        require(GetHAL().vibration_count == feedback + 1, "B moves to tomorrow once");
        for (int i = 2; i <= 6; ++i) key(app, false);
        key(app, false);
        require(GetHAL().vibration_count == feedback + 6, "Last forecast day cannot advance");
        key(app, true);
        require(GetHAL().vibration_count == feedback + 7, "A returns to previous day");
        close(app);
    }
    {
        AppCounter app;
        open(app);
        const int feedback = GetHAL().vibration_count;
        poll(app, true, true, 650);
        poll(app, false, false);
        require(app.currentState() == mooncake::AppAbility::StateSleeping && GetHAL().vibration_count == feedback,
                "Home chord outranks counter long reset without single-key feedback");
    }
    {
        AppTimers app;
        open(app);
        GetHAL().brightness = 0;
        poll(app, false, false);
        require(app.currentState() == mooncake::AppAbility::StateSleeping && !GetHAL().applicationButtonFeedback,
                "Screen off closes foreground business");
        GetHAL().brightness = 65;
    }
    {
        AppLevel app;
        open(app);
        poll(app, false, false, 120);
        key(app, true, 650);
        require(!find_text(lv_screen_active(), "确定重置计数？"), "Level hold must use relative zero action");
        close(app);
    }
    require(!GetHAL().applicationButtonFeedback, "Close must restore legacy hardware feedback");
    std::cout << "Passed four-app production UI rendering, hidden controls, monotonic timer, two-axis/PIN, counter "
                 "persistence and physical key workflows\n";
}
