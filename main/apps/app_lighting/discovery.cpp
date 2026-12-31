#include "app_lighting.h"
#include <system/ble.h>
#include <hal/hal.h>
#include <hal/utils/settings/settings.h>

namespace toolbox::lighting {
void Console::open_discovery(int slot) {
    binding = slot;
    tab = 0;
    session.stop_connecting(data);
    // Let a write already handed to the radio finish before starting a scanner.
    waiting = !session.idle();
    if (!waiting)
        scan();
    else
        found.clear();
    show(Page::Discover);
}
void Console::reserve_slots() {
    if (binding >= 0 || batch || !capacity())
        return;
    bool selected = false;
    int first = -1;
    auto reserve = [&](const Device *d) {
        int index = data.reserve(d);
        if (first < 0)
            first = index;
    };
    for (auto &c : found)
        if (c.checked && !c.added) {
            selected = true;
            reserve(&c.device);
        }
    if (!selected)
        reserve(nullptr);
    if (first < 0) {
        notice = "重复或已满";
        refresh = true;
        return;
    }
    if (!waiting)
        stop_discovery();
    waiting = false;
    dirty = true;
    save();
    show(Page::Home);
    scroll.position = std::min(scroll.limit, float(std::max(0, int(rows.size()) - 3)) * scroll.pitch);
    present();
}
void Console::scan() {
    if (batch)
        return;
    WaitScreen wait(WaitScreen::Stage::Scan);
    stop_discovery();
    found.clear();
    notice.clear();
    scroll = {};
    joining = -1;
    mesh_scan = false;
    scan_at = GetHAL().millis();
    if (!tab) {
        Candidate pending;
        size_t length = sizeof(Device);
        Settings settings("lighting");
        if (settings.GetBlob("joining_v2", &pending.device, &length) == ESP_OK && length == sizeof(Device) &&
            is_mesh(pending.device.brand) && pending.device.mesh_address &&
            pending.device.uuid != std::array<uint8_t, 16>{} &&
            memchr(pending.device.name, 0, sizeof(pending.device.name)) &&
            memchr(pending.device.product, 0, sizeof(pending.device.product))) {
            bool exists = false;
            if (binding >= 0 && !data.lamps[binding].accepts(pending.device))
                exists = true;
            for (auto &f : data.lamps)
                if (&f != (binding >= 0 ? &data.lamps[binding] : nullptr) && f.id &&
                    (!f.pending() || f.source) && f.accepts(pending.device))
                    exists = true;
            if (!exists) {
                pending.note = "继续配网";
                found.push_back(pending);
            }
        }
        start(Brand::Yongnuo);
        return;
    }
    auto add_option = [&](Brand b) {
        Candidate c;
        c.device.brand = b;
        snprintf(c.device.name, sizeof(c.device.name), "%s", brand_name(b));
        c.note = tab == 1 ? "频道与分组" : b == Brand::Http ? "单灯地址 · HTTP" : "单播 · DMX";
        found.push_back(c);
    };
    if (tab == 1) {
        add_option(Brand::Inkee);
        add_option(Brand::Lyd);
        add_option(Brand::Weeylite);
    } else {
        add_option(Brand::Http);
        add_option(Brand::ArtNet);
    }
}
void Console::discover() {
    panel.title = binding >= 0 ? "绑定灯位" : "添加灯具";
    panel.sub = batch ? "逐灯连接中" : "剩余 " + std::to_string(capacity()) + " 个灯位";
    if (binding >= 0 && !batch)
        panel.sub = std::string(1, char('A' + binding)) + " · 待配对";
    if (waiting)
        panel.sub = "发送中";
    panel.right = batch || waiting ? Action::None : Action::Reset;
    tabs({"附近", "广播", "网桥"}, tab);
    list();
    if (!tab) {
        int count = std::count_if(found.begin(), found.end(), [](auto &c) { return c.checked; });
        if (batch)
            footer_button("取消连接", Action::Back);
        else if (binding >= 0) {
            footer_button("删除灯位", Action::Delete);
            footer_button("绑定", Action::Add, 0, count);
        } else if (found.empty())
            footer_button("预留灯位", Action::Reserve, 0, true);
        else {
            footer_button(count ? "取消" : "全选", Action::All);
            footer_button(count ? "先存" : "预留", Action::Reserve);
            footer_button(count ? "添加 " + std::to_string(count) : "添加", Action::Add, 0, count);
        }
        if (found.empty()) {
            Item r;
            r.hit.box = pill(208, 115);
            r.text = mesh_scan ? "搜索 Mesh 灯具" : "搜索附近灯具";
            if (joining == -2)
                r.text = "未发现灯具";
            r.sub = binding >= 0 ? "请让灯具进入配对状态" : "可先预留灯位，稍后配对";
            panel.rows.push_back(r);
        }
    }
}
bool Console::poll_scan(uint32_t now) {
    auto r = status();
    if (!batch) {
        if (joining == -2)
            return false;
        bool changed = false;
        for (auto &d : r.devices) {
            if (binding >= 0 && !data.lamps[binding].accepts(d))
                continue;
            if (std::any_of(found.begin(), found.end(), [&](auto &c) { return same_device(d, c.device); }))
                continue;
            Candidate c;
            c.device = d;
            for (int i = 0; i < slots; ++i) {
                auto &f = data.lamps[i];
                if (i != binding && f.id && (!f.pending() || f.source) && f.accepts(d)) {
                    c.added = true;
                    c.note = f.pending() ? "已有待配对灯位" : "已添加";
                }
            }
            if (found.size() < 32) {
                found.push_back(c);
                changed = true;
            }
        }
        if (!ble_enabled() || r.phase == Phase::Error) {
            notice = r.message.empty() ? "蓝牙已关闭" : r.message;
            joining = -2;
            return true;
        }
        if (!mesh_scan && now - scan_at >= 6000) {
            mesh_scan = true;
            start(Brand::Godox);
            return true;
        }
        if (now - scan_at > 20000 && joining != -2) {
            stop_discovery(true);
            notice = found.empty() ? "未发现灯具" : "扫描结束";
            joining = -2;
            return true;
        }
        return changed;
    }
    if (joining < 0) {
        for (int i = 0; i < int(found.size()); i++)
            if (found[i].checked && !found[i].added) {
                joining = i;
                break;
            }
        if (joining < 0 || capacity() <= 0) {
            stop_discovery();
            batch = false;
            joining = -2;
            if (std::none_of(found.begin(), found.end(), [](auto &c) { return !c.note.empty() && !c.added; })) {
                home_at = 0;
                show(Page::Home);
            } else
                notice = "点选失败项";
            return true;
        }
        scan_at = now;
        linking = false;
        notice.clear();
        found[joining].note = "等待连接";
    }
    auto &c = found[joining];
    auto &d = c.device;
    auto done = [&](const std::string &note, bool ok = false) {
        c.note = note;
        c.checked = false;
        c.added = ok;
        joining = -1;
        return true;
    };
    if (!ble_enabled())
        return done("蓝牙已关闭");
    if (now - scan_at > 100000)
        return done("连接超时");
    if (!linking) {
        linking = activate(d);
        if (linking)
            c.note = is_mesh(d.brand) ? "正在入网" : "正在连接";
        return linking;
    }
    if (is_mesh(d.brand) && !d.mesh_address && r.selected.mesh_address && same_device(d, r.selected)) {
        d.mesh_address = r.selected.mesh_address;
        Settings settings("lighting", true);
        if (settings.SetBlob("joining_v2", &d, sizeof(d)) != ESP_OK || settings.Commit() != ESP_OK)
            notice = "续配保存失败";
    }
    if (r.phase == Phase::Error || r.phase == Phase::Off) {
        return done(r.message.empty() ? "连接中断" : r.message);
    }
    if (r.phase != Phase::Ready) {
        if (c.note == r.message)
            return false;
        c.note = r.message;
        return true;
    }
    if (!r.selected_valid || !same_device(d, r.selected))
        return done("设备身份不符");
    int i = data.add(r.selected, binding);
    if (i < 0)
        return done("重复或已满");
    binding = -1;
    dirty = true;
    if (!save())
        return done("已添加未保存", true);
    if (is_mesh(d.brand)) {
        Settings settings("lighting", true);
        Device pending;
        size_t n = sizeof(pending);
        if (settings.GetBlob("joining_v2", &pending, &n) == ESP_OK && n == sizeof(pending) &&
            same_device(d, pending)) {
            settings.TryEraseKey("joining_v2");
            settings.Commit();
        }
    }
    // Cached reports are picked up by Session::update on return to the console.
    return done("已添加", true);
}
} // namespace toolbox::lighting
