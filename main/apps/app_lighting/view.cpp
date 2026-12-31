#include "app_lighting.h"
#include <system/round_ui.h>
#include "display_name.h"
#include <system/fonts.h>
#include <cstdio>

namespace toolbox::lighting {
namespace {
using A = Action;
constexpr uint32_t colors[] = {0x85c3ff, 0xc9a3ff, 0x55dec0, 0xffbd74, 0xff8b94, 0xbcdf72, 0x85dfef, 0xf2a6d9};
constexpr uint32_t teams[] = {0xf5f6fc, 0xf1a6c8, 0x85c3ff, 0xffbd74};
uint32_t color(Target t) {
    return t.kind == Kind::Single ? colors[t.index] : teams[t.index];
}
std::string badge(Target t) {
    if (t.kind == Kind::Single)
        return std::string(1, char('A' + t.index));
    return t.kind == Kind::Group ? std::to_string(t.index) : "全";
}
std::string percent(int v, bool decimal) {
    return std::to_string(v / 10) + (decimal && v % 10 ? "." + std::to_string(v % 10) : "") + "%";
}
Item item(A action, std::string text, int index = 0) {
    Item r;
    r.hit.action = action;
    r.hit.index = index;
    r.text = std::move(text);
    return r;
}
} // namespace
std::string Console::name(Target t, bool compact) const {
    if (t.kind == Kind::All)
        return "全部灯具";
    if (t.kind == Kind::Group)
        return "组 " + badge(t);
    auto &d = data.lamps[t.index].device;
    auto s = display_name(d, toolbox_misans_lighting_20);
    if (!compact)
        return s;
    auto pos = s.find_last_of(' ');
    if (pos != std::string::npos && pos + 1 < s.size())
        s = s.substr(pos + 1);
    return badge(t) + " · " + s;
}
std::string Console::status_text(Target t) const {
    int read = 0, failed = 0, busy = 0, n = 0, sent = 0;
    for (int i = 0; i < slots; i++)
        if (data.contains(t, i)) {
            auto &s = session.device[i];
            auto d = s.delivery;
            if (t.kind == Kind::Single) {
                if (d == Delivery::Read) {
                    auto mask = s.actual.fields;
                    if (mask == LevelField)
                        return "亮度回读";
                    if (mask == KelvinField)
                        return "色温回读";
                    if (mode == Mode::Hsi && !(mask & ColorField))
                        return "颜色未确认";
                    if (mode == Mode::Rgb && !(mask & RgbField))
                        return "RGB 未确认";
                    if (mode == Mode::Fx && !(mask & FxField))
                        return "灯效未确认";
                }
                if (d == Delivery::Saved && is_broadcast(data.lamps[i].device.brand))
                    return "仅设定";
                return label(d);
            }
            ++n;
            read += d == Delivery::Read;
            failed += d == Delivery::Offline || d == Delivery::Failed || d == Delivery::Mismatch;
            busy += d == Delivery::Connecting || d == Delivery::Queued;
            sent += d == Delivery::Sent || d == Delivery::Http || d == Delivery::Udp;
        }
    if (failed)
        return std::to_string(failed) + " 盏异常";
    if (busy)
        return std::to_string(busy) + " 盏处理中";
    if (read)
        return std::to_string(read) + "/" + std::to_string(n) + " 回读";
    if (sent)
        return std::to_string(sent) + " 盏已发送";
    return std::to_string(n) + " 盏 · 设定";
}
void Console::footer_button(std::string text, Action a, int i, bool active, uint32_t c) {
    auto r = item(a, text, i);
    r.selected = active;
    r.color = c;
    panel.foot.push_back(std::move(r));
}
void Console::tabs(const std::vector<std::string> &labels, int selected) {
    auto b = pill(97, 48);
    for (int i = 0; i < int(labels.size()); i++) {
        auto r = item(A::Tab, labels[i], i);
        int w = (b.w - 8) / int(labels.size());
        r.hit.box = {b.x + 4 + i * w, 101, w, 40};
        r.selected = i == selected;
        panel.tabs.push_back(std::move(r));
    }
    panel.top = 155;
}
void Console::slider(Action a, std::string text, int low, int high, int value, uint32_t c, int i, int count,
                     int end) {
    float pitch = float(end - panel.top + 10) / count;
    int y = std::lround(panel.top + i * pitch);
    int h = int(std::lround(panel.top + (i + 1) * pitch)) - 10 - y;
    auto r = item(a, text);
    value = std::clamp(value, low, high);
    r.hit = {a, 0, pill(y, h), low, high, value};
    r.color = c;
    r.fill = (value - low) * 1000 / std::max(1, high - low);
    r.right = std::to_string(value);
    if (a == A::Level)
        r.right = percent(value, true);
    if (a == A::Kelvin)
        r.right += " K";
    if (a == A::Hue)
        r.right += "°";
    if (a == A::Sat)
        r.right += "%";
    panel.rows.push_back(std::move(r));
}
void Console::prepare_fx() {
    fx.clear();
    for (int i = 0; i < slots; i++)
        if (data.contains(target, i))
            for (auto &e : effects(data.lamps[i].device))
                if (std::find(fx.begin(), fx.end(), e.name) == fx.end())
                    fx.push_back(e.name);
}
void Console::detail() {
    auto s = summarize(data, target);
    panel.title = name(target, true);
    panel.center = A::Select;
    panel.right = A::Power;
    panel.on = s.value.power;
    panel.sub = status_text(target);
    auto v = s.value;
    std::vector<std::string> labels{s.cct() ? "色温" : "亮度"};
    std::vector<Mode> modes{Mode::Cct};
    if (s.colors) {
        labels.push_back("彩色");
        modes.push_back(Mode::Hsi);
    }
    if (s.rgb) {
        labels.push_back("RGB");
        modes.push_back(Mode::Rgb);
    }
    if (!fx.empty()) {
        labels.push_back("灯效");
        modes.push_back(Mode::Fx);
    }
    if (std::find(modes.begin(), modes.end(), mode) == modes.end())
        mode = Mode::Cct;
    tabs(labels, std::find(modes.begin(), modes.end(), mode) - modes.begin());
    for (size_t i = 0; i < modes.size(); i++)
        panel.tabs[i].hit.index = int(modes[i]);
    int responders = mode == Mode::Hsi   ? s.colors
                     : mode == Mode::Rgb ? s.rgb
                     : mode == Mode::Cct ? s.adjustable
                                         : s.fx;
    if (responders && responders < s.count && panel.sub.find("异常") == std::string::npos)
        panel.sub = std::to_string(responders) + "/" + std::to_string(s.count) + " 可调";
    if (mode == Mode::Fx)
        footer_button("停止灯效", A::Stop);
    else if (mode != Mode::Rgb) {
        quick = data.targets(true);
        quick.erase(std::remove_if(quick.begin(), quick.end(), [&](Target t) { return t.kind != target.kind; }),
                    quick.end());
        if (quick.size() > 3) {
            if (std::find(quick.begin(), quick.begin() + 3, target) == quick.begin() + 3)
                quick[2] = target;
            quick.resize(3);
        }
        for (int i = 0; i < int(quick.size()); i++)
            footer_button(badge(quick[i]), A::Quick, i, quick[i] == target, color(quick[i]));
        footer_button("...", A::Manage);
    }
    int end = mode == Mode::Rgb ? 425 : panel.foot.size() > 2 ? 382 : 388;
    int n = mode == Mode::Cct ? (s.cct() ? 2 : 1) : mode == Mode::Rgb ? 4 : 3;
    if (n == 1)
        panel.top = 174;
    slider(A::Level, "亮度", 0, 1000, v.brightness, 0x98b9ee, 0, n, n == 1 ? 310 : end);
    if (n == 1) {
        auto hint = item(A::None, "仅调节亮度");
        hint.hit.box = pill(320, 44);
        panel.rows.push_back(hint);
    }
    if (mode == Mode::Cct && s.cct())
        slider(A::Kelvin, "色温", s.minimum, s.maximum, v.kelvin, 0x639eff, 1, n, end);
    if (mode == Mode::Hsi) {
        slider(A::Hue, "色相", 0, 359, v.hue, 0xff607a, 1, n, end);
        slider(A::Sat, "饱和度", 0, 100, v.saturation, lv_color_to_u32(lv_color_hsv_to_rgb(v.hue, 78, 94)), 2,
               n, end);
    }
    if (mode == Mode::Rgb) {
        slider(A::Red, "红色", 0, 255, v.rgb[0], 0xd43f4a, 1, n, end);
        slider(A::Green, "绿色", 0, 255, v.rgb[1], 0x279e72, 2, n, end);
        slider(A::Blue, "蓝色", 0, 255, v.rgb[2], 0x327ad3, 3, n, end);
    }
    if (mode == Mode::Fx) {
        for (int i = 0; i < std::min(4, int(fx.size())); i++) {
            auto b = pill(i < 2 ? 236 : 317, 71);
            b.w = (b.w - 10) / 2;
            if (i % 2)
                b.x += b.w + 10;
            auto r = item(i == 3 && fx.size() > 4 ? A::Extra : A::Effect,
                          i == 3 && fx.size() > 4 ? "更多" : fx[i], i);
            r.hit.box = b;
            r.color = colors[i];
            panel.rows.push_back(std::move(r));
        }
    }
}
void Console::list() {
    auto &p = panel;
    bool scan = page == Page::Discover;
    p.top = scan ? 155 : 97;
    p.visible = scan ? 2 : 3;
    int n = scan ? int(found.size()) : page == Page::Effects ? int(fx.size()) : int(rows.size());
    p.total = n;
    const bool three_buttons = scan && !tab && !batch && binding < 0 && !found.empty();
    scroll.pitch = scan ? ((three_buttons ? 392.f : 398.f) - p.top) / p.visible : round_ui::pitch;
    scroll.limit = std::max(0, n - p.visible) * scroll.pitch;
    if (axis != Axis::Scroll && !scroll.moving)
        scroll.position = std::clamp(scroll.position, 0.f, scroll.limit);
    p.rows.reserve(n);
    for (int i = 0; i < n; ++i) {
        Item r;
        if (scan) {
            auto &c = found[i];
            auto &d = c.device;
            r = item(A::Choose, display_name(d, toolbox_misans_lighting_20), i);
            r.badge = c.added ? "+" : std::to_string(i + 1);
            r.color = 0xffbc64;
            r.selected = c.checked;
            r.sub = c.note.empty() ? std::string(brand_name(d.brand)) + (is_mesh(d.brand) ? " · Mesh"
                                                                         : tab            ? ""
                                                                                          : " · BLE")
                                   : c.note;
            r.right = " ";
        } else if (page == Page::Effects)
            r = item(A::Effect, fx[i], i);
        else {
            auto t = rows[i];
            r = item(A::Row, name(t), i);
            r.badge = badge(t);
            r.color = color(t);
            if (t.kind == Kind::Single && data.lamps[t.index].pending()) {
                r.hit = {A::Bind, t.index};
                r.sub = "待配对 · 点按绑定";
                p.rows.push_back(std::move(r));
                continue;
            }
            auto s = summarize(data, t);
            auto pct = percent(s.value.brightness, s.decimal);
            std::string k = s.cct() ? std::to_string(s.value.kelvin) + " K" : "";
            if (page == Page::Groups) {
                int team = draft[t.index];
                r.hit = {A::Group, t.index};
                r.right = team ? "组 " + std::to_string(team) : "单独";
                r.selected = team;
                r.sub = pct + "  " + k;
            } else {
                r.selected = page == Page::Targets && target == t;
                r.sub = (k.empty() ? "" : k + " · ") + status_text(t);
                r.right = page == Page::Targets ? "" : s.value.power ? pct : "已关";
                if (page == Page::Home)
                    r.fill = s.value.brightness;
            }
        }
        p.rows.push_back(std::move(r));
    }
    layout_list();
}
void Console::layout_list() {
    // The viewport moves but row data stays stable for the entire gesture.
    auto &p = panel;
    p.offset = scroll.position / std::max(1.f, scroll.limit);
    const float first = p.top + std::max(0, p.visible - p.total) * scroll.pitch * .5f - scroll.position;
    for (int i = 0; i < p.total; ++i) {
        int y = std::lround(first + i * scroll.pitch);
        int h = int(std::lround(first + (i + 1) * scroll.pitch)) - 10 - y;
        p.rows[i].hit.box = (y + h <= p.top || y >= p.bottom()) ? Box{} : pill(y, h);
        if (p.total > 10 && (y < p.top - 3 * scroll.pitch || y >= p.bottom() + 3 * scroll.pitch))
            p.rows[i].pixels.reset();
    }
}
void Console::compose() {
    auto &p = panel;
    p.title.clear();
    p.sub.clear();
    p.rows.clear();
    p.tabs.clear();
    p.foot.clear();
    p.left = A::Back;
    p.center = p.right = A::None;
    p.empty = p.on = false;
    p.top = 97;
    p.total = 0;
    p.notice = notice;
    if (storage != Load::Ok)
        p.notice = storage == Load::Invalid ? "配置异常" : "保存失败";
    switch (page) {
    case Page::Home:
        p.center = summarize(data, {}).count ? A::View : A::None;
        p.title = "灯光台";
        p.sub = std::to_string(data.count()) + " 盏 · " + (data.grouped ? "分组" : "单灯");
        if (!data.count()) {
            p.empty = true;
            if (storage != Load::Invalid)
                footer_button("+ 添加灯具", A::Add, 0, true);
        } else {
            if (summarize(data, {}).count)
                p.right = A::Power;
            p.on = summarize(data, {}).value.power;
            footer_button("+ 添加", A::Add);
            if (summarize(data, {}).count)
                footer_button("编组", A::Group, 0, true);
            list();
        }
        break;
    case Page::Groups:
        p.title = "灯具编组";
        p.sub = "点按切换组别";
        p.right = A::Reset;
        footer_button("完成编组", A::Save, 0, true);
        list();
        break;
    case Page::Targets:
        p.title = "切换目标";
        p.sub = "选择灯具";
        list();
        break;
    case Page::Effects:
        p.title = "选择灯效";
        list();
        break;
    case Page::Detail:
        detail();
        break;
    case Page::Discover:
        discover();
        break;
    case Page::ConfirmJoin:
    case Page::Delete: {
        bool join = page == Page::ConfirmJoin;
        p.title = join ? "确认入网" : "删除灯位";
        auto r = item(A::None, join ? "仅添加未绑定灯具" : "仅删除本机记录");
        r.sub = join ? "已有灯网请取消" : "保留灯网配置";
        r.hit.box = pill(168, 130);
        p.rows.push_back(r);
        footer_button("取消", A::Back);
        footer_button("确认", A::Confirm, 0, true);
        break;
    }
    case Page::Options: {
        p.title = "灯具详情";
        auto s = summarize(data, target);
        p.sub = status_text(target);
        auto &f = data.lamps[target.index];
        auto b = f.device.brand;
        bool single = target.kind == Kind::Single;
        if (single && !session.device[target.index].reason.empty())
            p.sub = session.device[target.index].reason;
        auto r = item(A::Select, name(target));
        r.sub = "切换目标";
        r.hit.box = pill(97, 76);
        p.rows.push_back(r);
        if (single && f.state.mode == Mode::Fx && (f.device.caps.effect_speed || b == Brand::Yongnuo)) {
            p.top = 183;
            slider(A::Speed, "FX %", 0, 100, f.state.speed, 0x4985b9, 0, 1, 246);
            p.top = 97;
        } else if (s.tint && s.low < s.high) {
            p.top = 183;
            slider(A::Tint, "G/M", s.low, s.high, s.value.tint, 0x489f8a, 0, 1, 246);
            p.top = 97;
        } else if (single) {
            r = item(A::Retry, "仅重试失败灯具");
            r.hit.box = pill(183, 63);
            p.rows.push_back(r);
        } else {
            r = item(A::None, status_text(target));
            r.hit.box = pill(183, 63);
            p.rows.push_back(r);
        }
        r = item(single ? A::Resend : A::Retry, single ? "重发设定" : "重试异常成员");
        r.hit.box = pill(256, 61);
        p.rows.push_back(r);
        if (single && (network(b) || is_broadcast(b) || b == Brand::Yongnuo || b == Brand::Nanlite ||
                       b == Brand::NanliteMesh)) {
            r = item(b == Brand::Inkee ? A::Pair : A::Edit,
                     b == Brand::Inkee ? "发送配对广播" : "设置 CH / 地址");
            r.hit.box = pill(327, 61);
            p.rows.push_back(r);
        }
        if (single)
            footer_button("删除灯位", A::Delete);
        break;
    }
    case Page::Address:
    case Page::Edit: {
        p.title = "地址设置";
        p.sub = brand_name(temp.brand);
        bool net = network(temp.brand);
        int n = net ? (temp.brand == Brand::ArtNet ? 6 : 5) : is_broadcast(temp.brand) ? 2 : 1;
        auto edit = [&](int index, std::string label, int low, int high, int value) {
            slider(A::Field, label, low, high, value, index == field ? 0x4985b9 : 0x394552, index, n, 382);
            p.rows.back().hit.index = index;
        };
        if (net) {
            for (int i = 0; i < 4; i++)
                edit(i, "IP " + std::to_string(i + 1), 0, 255, temp.address[i]);
            edit(4, "CH", 1, temp.brand == Brand::ArtNet ? 512 : 32767, temp.channel);
            if (n == 6)
                edit(5, "域", 0, 32767, temp.universe);
        } else if (temp.brand == Brand::Inkee) {
            auto r = item(A::None, "影器 · 组 " + std::to_string(temp.group));
            r.hit.box = pill(154, 127);
            r.sub = "添加后在详情中配对";
            p.rows.push_back(r);
        } else {
            edit(0, "CH", 1,
                 temp.brand == Brand::Weeylite      ? 19
                 : temp.brand == Brand::Lyd         ? 100
                 : temp.brand == Brand::Yongnuo     ? 255
                 : temp.brand == Brand::NanliteMesh ? 512
                                                    : 32767,
                 temp.channel);
            if (n == 2)
                edit(1, "组", 0, 5, temp.group);
        }
        if (temp.brand != Brand::Inkee) {
            footer_button("-", A::Less);
            footer_button("+", A::More);
        }
        footer_button("确定", A::Confirm, 0, true);
        break;
    }
    }
}
} // namespace toolbox::lighting
