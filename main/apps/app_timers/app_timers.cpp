#include "app_timers.h"
#include <esp_timer.h>
#include <system/app_icons.h>
#include <hal/utils/settings/settings.h>

namespace toolbox {
namespace {
using A = ExtensionAction;
using P = ExtensionPage;
}

AppTimers::AppTimers() : ToolApp("倒计时", toolbox_app_timers) {}

void AppTimers::load() {
    Settings settings("extensions");
    usual_ = std::clamp<int>(settings.GetInt("duration", 600), 1, 359999);
    set_duration(usual_);
}

void AppTimers::save() {
    Settings settings("extensions", true);
    settings.SetInt("duration", usual_);
}

void AppTimers::set_duration(int seconds) {
    clock_.reset(static_cast<int64_t>(seconds) * 1000000);
}

ExtensionViewState AppTimers::view_state() const {
    ExtensionViewState view;
    view.page = state_.page;
    view.confirm = state_.confirm;
    view.values = state_.values;
    view.time = countdown_text(clock_);
    view.timer = clock_.state;
    view.progress = static_cast<double>(clock_.remaining) / clock_.duration;
    Countdown configured;
    configured.reset(state_.page == P::Presets ? int64_t(usual_) * 1000000 : clock_.duration);
    view.detail = countdown_text(configured);
    return view;
}

void AppTimers::onOpen() {
    state_ = {};
    state_.page = P::Presets;
    load();
    open_view(Extension::Timers, view_state());
}

bool AppTimers::key_action(AppKey key, int64_t now) {
    if (state_.page == P::Presets) {
        if (key == AppKey::A) return act({A::Custom}, now);
        if (key != AppKey::B) return false;
        act({A::Preset}, now);
    }
    if (state_.page == P::Custom) {
        if (key == AppKey::A) { on_back(); return true; }
        if (key != AppKey::B) return false;
        ExtensionEvent accept{A::Confirm};
        accept.time = state_.values;
        return act(accept, now);
    }
    if (key == AppKey::A)
        return act({ExtensionAction::Secondary}, now);
    if (key == AppKey::B)
        return act({ExtensionAction::Primary}, now);
    return false;
}

bool AppTimers::act(const ExtensionEvent& event, int64_t now) {
    if (event.action == A::Primary) {
        alert_.reset();
        clock_.toggle(now);
        return true;
    }
    if (event.action == A::Secondary) {
        clock_.reset(clock_.duration);
        alert_.reset();
        return true;
    }
    if (event.action == A::Confirm && state_.confirm) {
        state_.confirm = false;
        clock_.reset(clock_.duration);
        return true;
    }
    if (event.action == A::Preset) {
        set_duration(event.value ? event.value * 60 : usual_);
        state_.page = P::Main;
        return true;
    }
    if (event.action == A::Custom) {
        state_.page = P::Custom;
        const int s = usual_;
        state_.values = {s / 3600, s / 60 % 60, s % 60};
        return true;
    }
    if (event.action == A::SetTime || event.action == A::Save || event.action == A::Confirm) {
        state_.values = event.time;
        if (event.action == A::SetTime) return true;
        const int seconds = event.time[0]*3600 + event.time[1]*60 + event.time[2];
        if (seconds <= 0 || seconds > 359999) return false;
        if (event.action == A::Save) {
            usual_ = seconds;
            settings_.changed();
        } else {
            set_duration(seconds);
            state_.page = P::Main;
        }
        return true;
    }
    return false;
}

void AppTimers::onRunning() {
    const int64_t now = esp_timer_get_time();
    if (!handle_input(state_, now)) return;
    if (clock_.tick(now)) {
        state_.confirm = false;
        alert_.start(now);
    }
    alert_.update(now);
    settings_.update(now, [this] { save(); });
    if (!view_due(now)) return;
    update_view(view_state());
}

void AppTimers::onClose() {
    alert_.reset();
    clock_.reset(clock_.duration);
    settings_.flush([this] { save(); });
    close_view();
    state_ = {};
}
} // namespace toolbox
