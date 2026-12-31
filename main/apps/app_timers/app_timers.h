#pragma once
#include <apps/common/ui/tool_app.h>
#include <apps/common/countdown/countdown_alert.h>

namespace toolbox {
class AppTimers final : public ToolApp {
  public:
    AppTimers();
    void onOpen() override;
    void onRunning() override;
    void onClose() override;

  private:
    struct State : ToolPage {
        std::array<int, 3> values{};
    } state_;
    ExtensionViewState view_state() const;
    bool act(const ExtensionEvent& event, int64_t now) override;
    bool key_action(AppKey key, int64_t now) override;
    DeferredSettings settings_;
    int usual_ = 600;
    void on_back() override { state_.page = ExtensionPage::Presets; alert_.reset(); set_duration(usual_); }
    void load();
    void save();
    Countdown clock_;
    CountdownAlert alert_;
    void set_duration(int seconds);
};
} // namespace toolbox
