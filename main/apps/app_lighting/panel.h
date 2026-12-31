#pragma once
#include "fixtures.h"
#include <system/list_motion.h>
#include <lvgl.h>
#include <cmath>
#include <memory>
namespace toolbox::lighting {
enum class Action {
    None,
    Back,
    View,
    Reset,
    Power,
    Select,
    Manage,
    Row,
    Add,
    Group,
    Save,
    Tab,
    Quick,
    All,
    Choose,
    Reserve,
    Bind,
    Level,
    Kelvin,
    Hue,
    Sat,
    Red,
    Green,
    Blue,
    Tint,
    Effect,
    Stop,
    Resend,
    Delete,
    Pair,
    Confirm,
    Edit,
    Less,
    More,
    Field,
    Retry,
    Speed,
    Extra
};
struct Box {
    int x = 0, y = 0, w = 0, h = 0;
    bool inside(int px, int py) const;
};
struct Hit {
    Action action = Action::None;
    int index = 0;
    Box box{};
    int low = 0, high = 0, value = 0;
    bool slider() const { return high > low; }
};
struct Item {
    Hit hit;
    std::string text, sub, badge, right;
    uint32_t color = 0;
    int fill = -1;
    bool selected = false;
    // Row data is immutable between compose() calls. Only hit.box moves.
    mutable std::shared_ptr<lv_draw_buf_t> pixels;
};
struct Panel {
    std::string title, sub, notice;
    Action left = Action::Back, right = Action::None, center = Action::None;
    bool on = false, empty = false;
    std::vector<Item> rows, tabs, foot;
    int top = 97, total = 0, visible = 3;
    float offset = 0;
    int bottom() const { return foot.size() > 2 ? 382 : top == 97 ? 387 : 388; }
    Hit hit(int x, int y) const;
    bool prepare_next() const;
    void begin(lv_layer_t *layer, int dx, int dy);
    lv_area_t list_clip{};
    bool direct_list = false;
    void paint(lv_layer_t *, int dx, int dy) const;
};
// Runs only while a foreground operation is pending. A short operation
// finishes before the first timer tick and never shows a transition.
class WaitScreen {
  public:
    enum class Stage { Open, Scan, Close };
    explicit WaitScreen(Stage);
    ~WaitScreen();
    WaitScreen(const WaitScreen &) = delete;
    WaitScreen &operator=(const WaitScreen &) = delete;

  private:
    Stage stage;
    lv_timer_t *timer = nullptr;
    lv_obj_t *page = nullptr;
    static void update(lv_timer_t *);
    static void draw(lv_event_t *);
};
using Scroll = ListMotion;
Box pill(int y, int height);
Box footer(int count, int i);
} // namespace toolbox::lighting
