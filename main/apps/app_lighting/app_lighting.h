#pragma once
#include "panel.h"
#include "session.h"
#include <apps/common/key_manager/key_manager.h>
#include <mooncake.h>
#include <hal/touch_history.h>

namespace toolbox::lighting {
class Console : public mooncake::AppAbility {
  public:
    Console();
    void onOpen() override;
    void onRunning() override;
    void onClose() override;

  private:
    friend struct BoardProbe;
    friend struct MotionProbe;
    enum class Page {
        Home,
        Detail,
        Groups,
        Targets,
        Discover,
        ConfirmJoin,
        Address,
        Options,
        Edit,
        Delete,
        Effects
    };
    enum class Axis { Idle, Wait, Scroll, Dim, Slide, Back, Brake, Ignore };
    struct Candidate {
        Device device;
        bool checked = false, added = false;
        std::string note;
    };
    Page page = Page::Home;
    Library data;
    Session session;
    Load storage = Load::Ok;
    Target target;
    Mode mode = Mode::Cct;
    uint8_t draft[slots]{};
    Device temp;
    int tab = 0, field = 0, joining = -1, binding = -1;
    int capacity() const { return binding >= 0 ? 1 : slots - data.count(); }
    void open_discovery(int slot = -1);
    void reserve_slots();
    bool waiting = false;
    bool mesh_scan = false, batch = false, linking = false, dirty = false, refresh = false;
    uint32_t scan_at = 0, save_at = 0, frame_at = 0, fade_at = 0;
    uint8_t shade = 0;
    std::string notice;
    std::vector<Candidate> found;
    std::vector<Target> rows, quick;
    std::vector<std::string> fx;
    Panel panel;
    lv_obj_t *root = nullptr;
    lv_timer_t *preheat = nullptr;
    TouchHistory input;
    input::KeyManager keys;
    Scroll scroll;
    float home_at = 0;
    Axis axis = Axis::Idle;
    TouchSample down, previous;
    Hit capture;
    Target captured;
    int initial = 0;
    int fine_x = 0, fine_value = 0;
    bool fine = false, move_dirty = false;
    void update_motion(uint32_t now);
    void present_drag();
    float start_position = 0;
    void show(Page next);
    void back();
    void choose(Target t);
    void command(Target, Action, int = 0);
    void act(Hit);
    void touch(TouchSample sample);
    void present(int y = 0, int height = 466);
    void compose();
    void detail();
    void list();
    void layout_list();
    void discover();
    void scan();
    bool poll_scan(uint32_t);
    bool save();
    void add(const Device &);
    std::string status_text(Target) const;
    std::string name(Target, bool compact = false) const;
    void prepare_fx();
    void footer_button(std::string text, Action a, int value = 0, bool active = false, uint32_t color = 0);
    void slider(Action, std::string, int low, int high, int value, uint32_t color, int i, int n, int end);
    void tabs(const std::vector<std::string> &, int);
    static void event(lv_event_t *);
};
} // namespace toolbox::lighting
using AppLighting = toolbox::lighting::Console;
