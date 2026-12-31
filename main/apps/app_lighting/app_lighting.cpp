#include "app_lighting.h"
#include "display_name.h"
#include <system/app_icons.h>
#include <system/ble.h>
#include <system/ui.h>
#include <system/touch_input.h>
#include <system/shell.h>
#include <hal/hal.h>
#include <cstdio>

namespace toolbox::lighting {
namespace {
using A = Action;
int temperature_step(Brand b) {
    switch (b) {
    case Brand::Weeylite:
    case Brand::Lyd:
    case Brand::Godox:
    case Brand::Jinbei:
    case Brand::Zhiyun:
    case Brand::Gvm:
        return 100;
    default:
        return 50;
    }
}
} // namespace
Console::Console() {
    setAppInfo().name = "灯光控制";
    setAppInfo().icon = (void *)&toolbox_app_lighting;
}
void Console::onOpen() {
    {
        WaitScreen wait(WaitScreen::Stage::Open);
        data = Library{};
        storage = load(data);
        session.cancel();
    }
    axis = Axis::Idle;
    input = {};
    home_at = 0;
    scroll = {};
    shade = 0;
    page = Page::Home;
    dirty = false;
    batch = false;
    binding = -1;
    waiting = false;
    frame_at = GetHAL().millis();
    {
        LvglLockGuard lock;
        root = ui::round_page(lv_screen_active());
        lv_obj_add_flag(root, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(root, LV_OBJ_FLAG_PRESS_LOCK);
        lv_obj_remove_flag(root, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_event_cb(root, event, LV_EVENT_ALL, this);
        shell_set_top_tap_target(root);
    }
    show(Page::Home);
}
bool Console::save() {
    if (!dirty)
        return true;
    if (storage == Load::Invalid || !persist(data)) {
        storage = Load::ReadOnly;
        notice = "保存失败";
        save_at = 0;
        return false;
    }
    dirty = false;
    save_at = 0;
    storage = Load::Ok;
    return true;
}
void Console::onClose() {
    WaitScreen wait(WaitScreen::Stage::Close);
    session.cancel();
    save();
    LvglLockGuard lock;
    if (root) {
        shell_set_top_tap_target(nullptr);
        lv_obj_delete(root);
    }
    root = nullptr;
    found.clear();
    panel = {};
}
void Console::event(lv_event_t *e) {
    auto &app = *static_cast<Console *>(lv_event_get_user_data(e));
    auto code = lv_event_get_code(e);
    lv_area_t area;
    lv_obj_get_coords(app.root, &area);
    if (code == LV_EVENT_DELETE && app.preheat) {
        lv_timer_delete(app.preheat);
        app.preheat = nullptr;
    } else if (code == LV_EVENT_DRAW_MAIN_BEGIN) {
        app.panel.begin(lv_event_get_layer(e), area.x1, area.y1);
    } else if (code == LV_EVENT_DRAW_MAIN) {
        auto *layer = lv_event_get_layer(e);
        app.panel.paint(layer, area.x1, area.y1);
        if (app.shade) {
            lv_draw_rect_dsc_t d;
            lv_draw_rect_dsc_init(&d);
            d.bg_color = lv_color_black();
            d.bg_opa = app.shade;
            lv_draw_rect(layer, &d, &area);
        }
    } else if (code == LV_EVENT_CLICKED) {
        // The system owns the pull-down strip. Only stationary taps are forwarded.
        if (const auto *tap = shell_current_top_tap()) {
            const auto x = int16_t(tap->x - area.x1), y = int16_t(tap->y - area.y1);
            app.input.push({true, x, y, tap->down});
            app.input.push({false, x, y, tap->up});
        }
    } else if (code == LV_EVENT_PRESS_LOST) {
        app.input.cancel(lv_tick_get());
    } else if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING || code == LV_EVENT_RELEASED) {
        auto *indev = lv_indev_active();
        if (!indev)
            return;
        lv_point_t p;
        lv_indev_get_point(indev, &p);
        app.input.push(
            {code != LV_EVENT_RELEASED, int16_t(p.x - area.x1), int16_t(p.y - area.y1), touch_sample_tick()});
    }
}
void Console::present(int y, int height) {
    LvglLockGuard lock;
    bool scroll_only = panel.total > 0 && y == panel.top && height == 388 - y;
    if (scroll_only) height = panel.bottom() - y;
    if (scroll_only) {
        layout_list();
    } else {
        compose();
        if (panel.total > panel.visible && panel.total <= 10) {
            if (!preheat) preheat = lv_timer_create([](lv_timer_t* t) {
                auto& app = *static_cast<Console*>(lv_timer_get_user_data(t));
                if (!app.panel.prepare_next()) lv_timer_pause(t);
            }, 36, this);
            if (preheat) lv_timer_resume(preheat);
        }
    }
    lv_area_t area;
    lv_obj_get_coords(root, &area);
    area.y1 += y;
    area.y2 = area.y1 + height - 1;
    lv_obj_invalidate_area(root, &area);
    if (!scroll_only)
        refresh = false;
}
void Console::show(Page next) {
    if (page == Page::Home)
        home_at = scroll.position;
    if (next != page) {
        fade_at = GetHAL().millis();
        LvglLockGuard lock;
        shade = 198;
    }
    move_dirty = false;
    page = next;
    axis = Axis::Idle;
    scroll = {};
    if (page == Page::Home)
        scroll.position = std::max(home_at, 0.f);
    notice.clear();
    if (page == Page::Groups)
        for (int i = 0; i < slots; i++)
            draft[i] = data.lamps[i].team;
    if (page == Page::Targets || page == Page::Home || page == Page::Groups) {
        rows = data.targets(page != Page::Home);
        if (page == Page::Groups)
            rows.erase(
                std::remove_if(rows.begin(), rows.end(), [](Target t) { return t.kind != Kind::Single; }),
                rows.end());
    }
    if (page == Page::Detail)
        prepare_fx();
    present();
}
void Console::back() {
    switch (page) {
    case Page::Home:
        close();
        return;
    case Page::Options:
    case Page::Targets:
    case Page::Effects:
        show(Page::Detail);
        return;
    case Page::Delete:
        if (binding >= 0) {
            show(Page::Discover);
            return;
        }
        show(Page::Options);
        return;
    case Page::Edit:
        show(Page::Options);
        return;
    case Page::Address:
    case Page::ConfirmJoin:
        show(Page::Discover);
        return;
    case Page::Discover:
        batch = false;
        if (linking && joining >= 0)
            forget(found[joining].device);
        joining = -1;
        if (!waiting)
            stop_discovery();
        waiting = false;
        binding = -1;
        found.clear();
        break;
    default:
        break;
    }
    show(Page::Home);
}
void Console::choose(Target t) {
    target = t;
    auto summary = summarize(data, t);
    mode = summary.value.mode;
    if ((mode == Mode::Hsi && !summary.colors) || (mode == Mode::Rgb && !summary.rgb) ||
        (mode == Mode::Fx && !summary.fx))
        mode = Mode::Cct;
    for (int i = 0; i < slots; i++)
        if (data.contains(t, i))
            session.queue(data, i, Op::Sync);
    show(Page::Detail);
}
void Console::command(Target t, Action a, int value) {
    auto summary = summarize(data, t);
    for (int i = 0; i < slots; i++)
        if (data.contains(t, i)) {
            auto &f = data.lamps[i];
            auto &d = f.device;
            auto &c = d.caps;
            auto &v = f.state;
            Op op = Op::Adjust;
            uint8_t fields = 0;
            switch (a) {
            case A::Level:
                set_level(f, value);
                fields = LevelField;
                break;
            case A::Power:
                set_power(f, !summary.value.power);
                op = Op::Switch;
                fields = PowerField;
                break;
            case A::Kelvin: {
                if (!c.cct || c.min_kelvin >= c.max_kelvin || !summary.cct())
                    continue;
                int step = temperature_step(d.brand);
                v.kelvin = std::clamp((value + step / 2) / step * step, summary.minimum, summary.maximum);
                v.mode = Mode::Cct;
                fields = KelvinField;
                break;
            }
            case A::Speed:
                if (v.mode != Mode::Fx || !(c.effect_speed || d.brand == Brand::Yongnuo))
                    continue;
                v.speed = value;
                break;
            case A::Tint:
                if (c.min_tint >= c.max_tint)
                    continue;
                v.tint = value;
                v.mode = Mode::Cct;
                fields = TintField;
                break;
            case A::Hue:
            case A::Sat:
                if (!c.hsi)
                    continue;
                if (a == A::Hue)
                    v.hue = value;
                else
                    v.saturation = value;
                v.mode = Mode::Hsi;
                fields = ColorField;
                break;
            case A::Red:
            case A::Green:
            case A::Blue:
                if (!rgb_capable(d))
                    continue;
                v.rgb[int(a) - int(A::Red)] = value;
                v.mode = Mode::Rgb;
                fields = RgbField;
                break;
            case A::Effect: {
                auto e = effects(d);
                auto it = std::find_if(e.begin(), e.end(), [&](Effect x) { return x.name == fx[value]; });
                if (it == e.end())
                    continue;
                v.mode = Mode::Fx;
                v.effect = it->code;
                op = Op::Mode;
                fields = FxField;
                break;
            }
            case A::Stop:
                if (v.mode != Mode::Fx)
                    continue;
                v.effect = 0;
                v.mode = Mode::Cct;
                op = Op::Mode;
                break;
            case A::Pair:
                op = Op::Pair;
                break;
            case A::Resend:
                op = Op::Retry;
                break;
            case A::Retry:
                if (session.device[i].delivery != Delivery::Failed &&
                    session.device[i].delivery != Delivery::Offline &&
                    session.device[i].delivery != Delivery::Mismatch)
                    continue;
                op = Op::Retry;
                break;
            default:
                continue;
            }
            if (a != A::Power && a != A::Level && op != Op::Retry && op != Op::Pair)
                set_power(f, true);
            session.queue(data, i, op, fields);
            dirty = true;
            save_at = GetHAL().millis() + 1500;
        }
    refresh = true;
}
void Console::add(const Device &d) {
    int index = data.add(d, binding);
    if (index < 0) {
        notice = "重复或已满";
        refresh = true;
        return;
    }
    binding = -1;
    if (d.brand == Brand::Inkee)
        ++data.next_group;
    dirty = true;
    save();
    home_at = 0;
    show(Page::Home);
}
void Console::act(Hit h) {
    int n = h.index;
    switch (h.action) {
    case A::Back:
        back();
        return;
    case A::View:
        if (data.targets(true).size() == size_t(summarize(data, {}).count + 1)) {
            show(Page::Groups);
            return;
        }
        data.grouped = !data.grouped;
        dirty = true;
        save_at = GetHAL().millis() + 500;
        scroll.position = 0;
        show(Page::Home);
        return;
    case A::Reset:
        if (page == Page::Groups)
            std::fill_n(draft, slots, 0);
        else
            scan();
        break;
    case A::Power:
        command(page == Page::Home ? Target{} : target, A::Power);
        break;
    case A::Reserve:
        reserve_slots();
        return;
    case A::Bind:
        open_discovery(n);
        return;
    case A::Row:
        choose(rows[n]);
        return;
    case A::Select:
        show(Page::Targets);
        return;
    case A::Quick:
        choose(quick[n]);
        return;
    case A::Manage:
        show(Page::Options);
        return;
    case A::Group:
        if (page == Page::Home) {
            show(Page::Groups);
            return;
        }
        draft[n] = (draft[n] + 1) % 4;
        break;
    case A::Save: {
        uint8_t old[slots];
        bool grouped = data.grouped;
        for (int i = 0; i < slots; i++) {
            old[i] = data.lamps[i].team;
            data.lamps[i].team = draft[i];
        }
        data.grouped = std::any_of(draft, draft + slots, [](int g) { return g != 0; });
        dirty = true;
        if (save()) {
            home_at = 0;
            show(Page::Home);
            return;
        }
        for (int i = 0; i < slots; i++)
            data.lamps[i].team = old[i];
        data.grouped = grouped;
        break;
    }
    case A::Add:
        if (page == Page::Home) {
            if (data.count() >= slots) {
                notice = "灯位已满";
                break;
            }
            if (storage == Load::Invalid) {
                notice = "数据异常";
                break;
            }
            open_discovery();
            return;
        }
        if (batch)
            return;
        if (std::none_of(found.begin(), found.end(), [](auto &c) { return c.checked; }))
            return;
        if (std::any_of(found.begin(), found.end(),
                        [](auto &c) { return c.checked && is_mesh(c.device.brand); })) {
            show(Page::ConfirmJoin);
            return;
        }
        batch = true;
        joining = -1;
        break;
    case A::Tab:
        if (page == Page::Discover) {
            if (batch || waiting)
                return;
            if (binding >= 0 && data.lamps[binding].source && n != 0) {
                notice = "请匹配原灯具";
                break;
            }
            tab = n;
            scan();
            show(Page::Discover);
            return;
        }
        mode = Mode(n);
        show(Page::Detail);
        return;
    case A::All:
    case A::Choose: {
        if (batch)
            return;
        if (tab) {
            temp = {};
            temp.brand = found[n].device.brand;
            temp.channel = 1;
            temp.caps.cct = false;
            if (temp.brand == Brand::Inkee) {
                if (data.next_group == 255) {
                    notice = "组号已满";
                    break;
                }
                temp.controller = data.controller;
                temp.group = data.next_group;
                temp.caps = {};
            } else if (temp.brand == Brand::Lyd)
                temp.caps = {2500, 9900, 0, 0, true, true, true};
            else if (temp.brand == Brand::Weeylite)
                temp.caps = {2500, 8500, 0, 0, true, true, true};
            else
                temp.address = {192, 168, 1, 100, 0, 0};
            field = 0;
            show(Page::Address);
            return;
        }
        int selected = std::count_if(found.begin(), found.end(), [](auto &c) { return c.checked; });
        if (h.action == A::All) {
            bool clear = selected > 0;
            for (auto &c : found)
                if (!c.added)
                    c.checked = !clear && selected++ < capacity();
        } else if (!found[n].added) {
            if (!found[n].checked && selected >= capacity()) {
                notice = "灯位已满";
                break;
            }
            found[n].checked = !found[n].checked;
        }
        break;
    }
    case A::Edit:
        temp = data.lamps[target.index].device;
        field = 0;
        show(Page::Edit);
        return;
    case A::Field:
        field = n;
        break;
    case A::Less:
    case A::More: {
        for (auto &r : panel.rows)
            if (r.hit.slider() && r.hit.index == field) {
                auto hit = r.hit;
                int v = std::clamp(hit.value + (h.action == A::Less ? -1 : 1), hit.low, hit.high);
                if (field < 4 && network(temp.brand))
                    temp.address[field] = v;
                else if (field == 5)
                    temp.universe = v;
                else if (field == 1)
                    temp.group = v;
                else
                    temp.channel = v;
            }
        break;
    }
    case A::Confirm:
        if (page == Page::ConfirmJoin) {
            batch = true;
            joining = -1;
            show(Page::Discover);
            return;
        }
        if (page == Page::Delete) {
            int i = target.index;
            session.cancel(i);
            if (binding >= 0)
                stop_discovery();
            else
                forget(data.lamps[i].device);
            auto backup = data.lamps[i];
            data.lamps[i] = {};
            dirty = true;
            if (!save()) {
                data.lamps[i] = backup;
                break;
            }
            binding = -1;
            home_at = 0;
            show(Page::Home);
            return;
        }
        if (page == Page::Address || page == Page::Edit) {
            if (network(temp.brand)) {
                if (!temp.address[0] || temp.address[0] >= 224 || temp.address[0] == 127 ||
                    temp.address[3] == 255) {
                    notice = "地址无效";
                    break;
                }
                snprintf(temp.name, sizeof(temp.name), "%s %u.%u.%u.%u", brand_name(temp.brand),
                         temp.address[0], temp.address[1], temp.address[2], temp.address[3]);
            } else if (page == Page::Address)
                snprintf(temp.name, sizeof(temp.name), "%s %u", brand_name(temp.brand),
                         temp.brand == Brand::Inkee ? temp.group : temp.channel);
            if (page == Page::Address) {
                add(temp);
                return;
            }
            for (int i = 0; i < slots; i++)
                if (i != target.index && data.lamps[i].id && same_device(data.lamps[i].device, temp)) {
                    notice = "地址重复";
                    refresh = true;
                    return;
                }
            session.cancel(target.index);
            forget(data.lamps[target.index].device);
            auto backup = data.lamps[target.index].device;
            data.lamps[target.index].device = temp;
            dirty = true;
            if (save()) {
                show(Page::Options);
                return;
            }
            data.lamps[target.index].device = backup;
        }
        break;
    case A::Delete:
        if (binding >= 0)
            target = {Kind::Single, binding};
        show(Page::Delete);
        return;
    case A::Effect:
        command(target, A::Effect, n);
        if (page == Page::Effects) {
            show(Page::Detail);
            return;
        }
        break;
    case A::Extra:
        show(Page::Effects);
        return;
    case A::Stop:
        command(target, A::Stop);
        mode = Mode::Cct;
        show(Page::Detail);
        return;
    case A::Retry:
    case A::Resend:
    case A::Pair:
        command(target, h.action);
        break;
    default:
        return;
    }
    refresh = true;
}
void Console::touch(TouchSample s) {
    if (s.event == TouchEvent::Cancel) {
        if (axis == Axis::Scroll || axis == Axis::Brake) {
            scroll.velocity = 0;
            scroll.release();
        }
        axis = Axis::Idle;
        refresh = true;
        return;
    }
    if (s.event == TouchEvent::Down) {
        down = previous = s;
        fine = false;
        capture = panel.hit(s.x, s.y);
        if (capture.slider())
            initial = capture.value;
        start_position = scroll.position;
        if (scroll.moving) {
            // A second flick can reverse the first one immediately. A stationary
            // brake must never select a fixture or adjust its brightness.
            scroll.moving = false;
            scroll.velocity = 0;
            axis = Axis::Brake;
            return;
        }
        scroll.velocity = 0;
        axis = Axis::Wait;
        if (capture.action == A::Row && page == Page::Home) {
            captured = rows[capture.index];
            initial = summarize(data, captured).value.brightness;
        }
        // A detail slider owns its full capsule. Give immediate feedback at
        // touchdown, independently of the radio and of the list gesture lock.
        if (!capture.slider() || capture.action == A::Field)
            return;
        axis = Axis::Slide;
    }
    if (axis == Axis::Idle)
        return;
    int dx = s.x - down.x, dy = s.y - down.y;
    bool up = s.event == TouchEvent::Up;
    if (axis == Axis::Brake && std::abs(dy) > 6 && std::abs(dy) > std::abs(dx) &&
        down.y >= panel.top && down.y < panel.bottom())
        axis = Axis::Scroll;
    if (axis == Axis::Wait && dx * dx + dy * dy > 36) {
        bool horizontal = std::abs(dx) > 1.3f * std::abs(dy);
        if (capture.slider() && horizontal)
            axis = Axis::Slide;
        else if (down.x < 28 && dx > 0 && horizontal)
            axis = Axis::Back;
        else if (page == Page::Home && capture.action == A::Row && horizontal)
            axis = Axis::Dim;
        else if (panel.total && down.y >= panel.top && down.y < panel.bottom())
            axis = Axis::Scroll;
        else
            axis = Axis::Ignore;
    }
    if (axis == Axis::Scroll) {
        if (previous.y != s.y) {
            float speed = (previous.y - s.y) * 1000.f / std::max<uint32_t>(6, s.tick - previous.tick);
            scroll.drag(start_position - dy, .36f * scroll.velocity + .64f * speed);
            move_dirty = true;
        } else if (s.tick - previous.tick > 50)
            scroll.velocity = 0;
        if (up) {
            scroll.release();
            frame_at = GetHAL().millis();
        }
    } else if (axis == Axis::Dim || axis == Axis::Slide || (up && axis == Axis::Wait && capture.slider())) {
        bool row = axis == Axis::Dim;
        int v = std::clamp(initial + int(std::lround(dx * 10.f / 2.7f)), 0, 1000);
        if (!row) {
            float fraction = std::clamp(float(s.x - capture.box.x - 12) / (capture.box.w - 24), 0.f, 1.f);
            v = capture.low + std::lround((capture.high - capture.low) * fraction);
            if (capture.action == A::Level && !fine && std::abs(dy) > 55) {
                fine = true;
                fine_x = s.x;
                fine_value = capture.value;
            }
            if (fine)
                v = std::clamp(fine_value + s.x - fine_x, 0, 1000);
        }
        if (page == Page::Edit || page == Page::Address) {
            field = capture.index;
            if (axis == Axis::Wait)
                v = initial;
            if (field < 4 && network(temp.brand))
                temp.address[field] = v;
            else if (field == 5)
                temp.universe = v;
            else if (field == 1)
                temp.group = v;
            else
                temp.channel = v;
            move_dirty = true;
        } else if (previous.x != s.x || s.event == TouchEvent::Down || axis == Axis::Wait) {
            int old = row ? summarize(data, captured).value.brightness : capture.value;
            if (v != old || (up && axis == Axis::Wait)) {
                command(row ? captured : target, row ? A::Level : capture.action, v);
                capture.value = v;
                move_dirty = true;
            }
        }
        if (up)
            refresh = true;
    } else if (up && axis == Axis::Back && dx > 60 && page != Page::Home)
        back();
    else if (up && axis == Axis::Wait) {
        auto hit = panel.hit(s.x, s.y);
        if (capture.action == A::Select && s.tick - down.tick >= 500)
            act({A::Manage});
        else if (hit.action == capture.action && hit.index == capture.index)
            act(capture);
    } else if (up && (axis == Axis::Ignore || axis == Axis::Brake) && panel.total)
        scroll.release();
    if (previous.y != s.y || previous.x != s.x)
        previous = s;
    if (up)
        axis = Axis::Idle;
}
void Console::present_drag() {
    auto b = capture.box;
    if (capture.action == A::Row || capture.action == A::Field) {
        present(b.y, b.h);
        return;
    }
    LvglLockGuard lock;
    int left = b.x + b.w;
    auto mark = [&]() {
        for (const auto &r : panel.rows)
            if (r.hit.action == capture.action)
                return b.x + b.w * r.fill / 1000;
        return b.x;
    };
    left = mark();
    compose();
    // The value is right-aligned. Include its old text and both marker positions.
    left = std::max(b.x, std::min({left - 22, mark() - 22, b.x + b.w - 176}));
    lv_area_t area;
    lv_obj_get_coords(root, &area);
    area.x2 = area.x1 + b.x + b.w - 1;
    area.x1 += left;
    area.y1 += b.y;
    area.y2 = area.y1 + b.h - 1;
    lv_obj_invalidate_area(root, &area);
}
void Console::update_motion(uint32_t now) {
    bool scrolling = scroll.moving || axis == Axis::Scroll;
    if (scroll.moving) {
        float old = scroll.position;
        if (int32_t(now - frame_at) > 0)
            scroll.step(now - frame_at);
        if (std::lround(old) != std::lround(scroll.position) || !scroll.moving)
            move_dirty = true;
    }
    frame_at = now;
    if (!move_dirty)
        return;
    move_dirty = false;
    if (scrolling)
        present(panel.top, 388 - panel.top);
    else
        present_drag();
}
void Console::onRunning() {
    auto key = keys.update();
    uint32_t now = GetHAL().millis();
    if (key == input::KeyEvent::GoHome) {
        close();
        return;
    }
    TouchSample samples[12];
    int count = 0;
    {
        LvglLockGuard lock;
        while (count < 12 && input.pop(samples[count]))
            ++count;
    }
    if (key == input::KeyEvent::GoPrevious && page != Page::Home) {
        back();
        return;
    }
    if (key == input::KeyEvent::GoNext && page == Page::Detail && target.allows_key() && axis == Axis::Idle)
        command(target, A::Power);
    if (touch_input_blocked())
        axis = Axis::Idle;
    else
        for (int i = 0; i < count; i++)
            touch(samples[i]);
    now = GetHAL().millis();
    if (shade) {
        float t = 1.f - std::min(1.f, (now - fade_at) / 190.f);
        LvglLockGuard lock;
        uint8_t opacity = uint8_t(198 * t * t);
        if (opacity != shade) {
            shade = opacity;
            lv_obj_invalidate(root);
        }
    }
    update_motion(now);
    if (page == Page::Discover && waiting) {
        session.update(data, now);
        if (session.idle()) {
            waiting = false;
            scan();
            refresh = true;
        }
    } else if (page == Page::Discover || page == Page::ConfirmJoin || page == Page::Address) {
        tick();
        if (page == Page::Discover && !tab && axis == Axis::Idle && !scroll.moving)
            refresh |= poll_scan(now);
    } else {
        bool update = session.update(data, now);
        if (update)
            refresh = true;
        if (session.changed) {
            session.changed = false;
            dirty = true;
            save_at = now + 1500;
        }
    }
    if (axis == Axis::Idle && !scroll.moving) {
        if (dirty && save_at && int32_t(now - save_at) >= 0 && !save())
            refresh = true;
        if (refresh)
            present();
    }
}
} // namespace toolbox::lighting
