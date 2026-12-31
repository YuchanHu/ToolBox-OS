#include "session.h"
#include <system/lighting/bridge.h>
#include <system/ble.h>

namespace toolbox::lighting {
const char *label(Delivery d) {
    switch (d) {
    case Delivery::Queued:
        return "排队中";
    case Delivery::Connecting:
        return "连接中";
    case Delivery::Sent:
        return "已发送";
    case Delivery::Read:
        return "已回读";
    case Delivery::Mismatch:
        return "回读不符";
    case Delivery::Failed:
        return "失败";
    case Delivery::Offline:
        return "离线";
    case Delivery::Http:
        return "HTTP 接受";
    case Delivery::Udp:
        return "UDP 发出";
    default:
        return "仅设定";
    }
}
namespace {
bool matches(const State &a, const State &b, uint8_t fields) {
    return (!(fields & PowerField) || a.power == b.power) &&
           (!(fields & LevelField) || a.brightness == b.brightness) &&
           (!(fields & KelvinField) || a.kelvin == b.kelvin) && (!(fields & TintField) || a.tint == b.tint) &&
           (!(fields & ColorField) || (a.hue == b.hue && a.saturation == b.saturation)) &&
           (!(fields & RgbField) || a.rgb == b.rgb) && (!(fields & FxField) || a.effect == b.effect);
}
void merge(Fixture &f, const Report &r) {
    auto &v = f.state;
    auto &c = f.device.caps;
    if (r.fields & PowerField)
        v.power = r.value.power;
    if (r.fields & LevelField) {
        v.brightness = r.value.brightness;
        if (v.brightness)
            f.restore = v.brightness;
        if (!(r.fields & PowerField))
            v.power = v.brightness > 0;
    }
    if ((r.fields & KelvinField) && r.value.kelvin >= c.min_kelvin && r.value.kelvin <= c.max_kelvin)
        v.kelvin = r.value.kelvin;
    if ((r.fields & TintField) && r.value.tint >= c.min_tint && r.value.tint <= c.max_tint)
        v.tint = r.value.tint;
    if (r.fields & KelvinField)
        v.mode = Mode::Cct;
    if (r.fields & RgbField)
        v.mode = Mode::Rgb;
    if (r.fields & ColorField) {
        v.mode = Mode::Hsi;
        v.hue = r.value.hue;
        v.saturation = r.value.saturation;
    }
    if (r.fields & RgbField)
        v.rgb = r.value.rgb;
}
} // namespace
void Session::queue(const Library &lib, int slot, Op op, uint8_t fields) {
    const auto &f = lib.lamps[slot];
    if (!f.id || f.pending() || (op == Op::Sync && (is_broadcast(f.device.brand) || network(f.device.brand))))
        return;
    Command c{slot, f.id, f.state, op, fields};
    for (auto it = jobs.rbegin(); it != jobs.rend(); ++it) {
        if (it->id != c.id)
            continue;
        if (op == Op::Sync)
            return;
        if (&*it == &jobs.front() && step != Step::Start && step != Step::Connect)
            break;
        if (op == Op::Adjust && it->op == op && it->fields == fields) {
            *it = c;
            return;
        }
        break;
    }
    auto &s = device[slot];
    if (jobs.size() >= 40) {
        s.delivery = Delivery::Failed;
        s.reason = "队列已满";
        return;
    }
    s.retry_at = 0;
    s.delivery = Delivery::Queued;
    s.reason.clear();
    jobs.push_back(c);
}
void Session::stop_connecting(const Library &lib) {
    // A discovery request supersedes outstanding connection attempts and backoff.
    for (auto &s : device)
        s.retry_at = 0;
    if (!jobs.empty() && step == Step::Connect) {
        auto slot = jobs.front().slot;
        forget(lib.lamps[slot].device);
        cancel(slot);
    }
    for (auto it = jobs.begin(); it != jobs.end();) {
        if (it->op == Op::Sync) {
            device[it->slot].delivery = Delivery::Saved;
            it = jobs.erase(it);
        } else
            ++it;
    }
}
void Session::cancel(int slot) {
    if (slot < 0 || (!jobs.empty() && jobs.front().slot == slot)) {
        if (step == Step::Network)
            bridge::cancel();
        step = Step::Start;
    }
    jobs.erase(
        std::remove_if(jobs.begin(), jobs.end(), [&](const Command &c) { return slot < 0 || c.slot == slot; }),
        jobs.end());
    if (slot < 0) {
        stop();
        bridge::cancel();
        ever_started = false;
        for (auto &s : device)
            s = {};
    } else
        device[slot] = {};
}
bool Session::update(Library &lib, uint32_t now) {
    bool redraw = false;
    if (step == Step::Write && jobs.size() > 1 && jobs.front().op == Op::Adjust &&
        std::any_of(jobs.begin() + 1, jobs.end(), [&](const Command &next) {
            return next.id == jobs.front().id && next.op == Op::Adjust && next.fields == jobs.front().fields;
        }))
        defer_readback();
    tick();
    for (int i = 0; i < slots; i++) {
        auto &s = device[i];
        if (s.actual.fields && now - s.actual.at > 15000) {
            s.actual = {};
            if (s.delivery == Delivery::Read)
                s.delivery = Delivery::Saved;
            redraw = true;
        }
        if (s.retry_at && int32_t(now - s.retry_at) >= 0) {
            s.retry_at = 0;
            if (ble_enabled())
                queue(lib, i, Op::Sync);
            redraw = true;
        }
    }
    for (int i = 0; i < slots; i++) {
        auto &s = device[i];
        auto &f = lib.lamps[i];
        if (!f.id || f.pending() || is_broadcast(f.device.brand) || network(f.device.brand) ||
            s.delivery == Delivery::Offline || s.delivery == Delivery::Failed ||
            std::any_of(jobs.begin(), jobs.end(), [i](const Command &c) { return c.slot == i; }))
            continue;
        RadioState r;
        if (!inspect(f.device, r) || !same_device(f.device, r.selected))
            continue;
        if (r.phase == Phase::Error || r.phase == Phase::Off) {
            s.actual = {};
            s.delivery = Delivery::Offline;
            s.reason = r.message;
            if (ble_enabled() && s.attempts < 3)
                s.retry_at = now + (1000u << s.attempts++);
            redraw = true;
        } else if (r.report.fields && (!s.actual.fields || int32_t(r.report.at - s.actual.at) > 0) &&
                   (!s.sent_at || int32_t(r.report.at - s.sent_at) >= 0) && now - r.report.at < 15000) {
            s.actual = r.report;
            merge(f, r.report);
            s.delivery = Delivery::Read;
            changed = redraw = true;
        }
    }
    if (jobs.empty())
        return redraw;
    const auto c = jobs.front();
    auto &f = lib.lamps[c.slot];
    auto &s = device[c.slot];
    auto finish = [&](Delivery result, const std::string &reason = "") {
        jobs.pop_front();
        step = Step::Start;
        s.delivery = result;
        s.reason = reason;
        if (result == Delivery::Failed || result == Delivery::Offline) {
            s.actual = {};
            jobs.erase(std::remove_if(jobs.begin(), jobs.end(), [&](auto &item) { return item.id == c.id; }),
                       jobs.end());
            if (result == Delivery::Offline && ble_enabled() && s.attempts < 3)
                s.retry_at = now + (1000u << s.attempts++);
        } else {
            s.attempts = 0;
            if (c.op != Op::Sync) {
                s.last_sent = c.snapshot;
                s.sent_at = now;
            }
            if (std::any_of(jobs.begin(), jobs.end(), [&](auto &item) { return item.id == c.id; }))
                s.delivery = Delivery::Queued;
        }
        return true;
    };
    if (f.id != c.id) {
        cancel(c.slot);
        return true;
    }
    auto &d = f.device;
    if (step == Step::Start) {

        if (s.delivery != Delivery::Connecting) {
            since = now;
            s.delivery = Delivery::Connecting;
        }
        if (now - since > 10000)
            return finish(Delivery::Failed, "资源忙");
        if (network(d.brand)) {
            token = bridge::submit(d, c.snapshot);
            if (token)
                step = Step::Network;
            return redraw;
        }
        // An explicit retry can restart BLE after a failed start or a settings change.
        if (!ever_started || c.op == Op::Retry) {
            ever_started = true;
            if (!ble_enabled() && set_ble_enabled(true) != ESP_OK)
                return finish(Delivery::Offline, "蓝牙不可用");
        }
        if (!ble_enabled())
            return finish(Delivery::Offline, "蓝牙已关闭");
        if (!activate(d, c.op == Op::Sync))
            return redraw;
        step = Step::Connect;
        since = now;
        return true;
    }
    if (step == Step::Network) {
        auto result = bridge::poll(token);
        if (result == bridge::Result::Busy)
            return redraw;
        if (result == bridge::Result::Accepted)
            return finish(Delivery::Http);
        if (result == bridge::Result::Datagram)
            return finish(Delivery::Udp);
        return finish(Delivery::Failed, result == bridge::Result::Offline ? "网络未连接" : "网桥请求失败");
    }
    auto r = status();
    if (r.phase == Phase::Error || r.phase == Phase::Off || now - since > 30000)
        return finish(Delivery::Offline, r.message.empty() ? "连接超时" : r.message);
    if (r.phase != Phase::Ready)
        return redraw;
    if (!r.selected_valid || !same_device(d, r.selected))
        return finish(Delivery::Failed, "灯具身份不符");
    if (step == Step::Connect && c.op != Op::Sync) {
        if (d.brand == Brand::Yongnuo) {
            if (!d.channel && !r.selected.channel)
                return finish(Delivery::Failed, "请设置 CH");
            if (d.channel)
                set_channel(d.channel);
        }
        if (d.brand == Brand::Zhiyun && r.selected.target == 0xffff)
            return finish(Delivery::Failed, "未获取地址");
        s.actual = {};
        if (c.op == Op::Pair)
            pair_inkee();
        else
            send(c.snapshot, c.op == Op::Retry);
        step = Step::Write;
        since = now;
        return true;
    }
    if (c.op == Op::Sync) {
        if (d.brand == Brand::Yongnuo && d.channel)
            r.selected.channel = d.channel;
        d = r.selected;
        changed = true;
    }
    if (r.report.fields && now - r.report.at < 15000 &&
        (c.op == Op::Sync || int32_t(r.report.at - since) >= 0)) {
        s.actual = r.report;
        if (c.op == Op::Sync) {
            if (std::none_of(jobs.begin() + 1, jobs.end(), [&](auto &item) { return item.id == c.id; }))
                merge(f, r.report);
            return finish(Delivery::Read);
        }
        if (c.fields && (r.report.fields & c.fields) == c.fields) {
            if (std::none_of(jobs.begin() + 1, jobs.end(),
                             [&](const Command &other) { return other.id == c.id; })) {
                merge(f, r.report);
                changed = true;
            }
            return finish(matches(c.snapshot, r.report.value, c.fields) ? Delivery::Read : Delivery::Mismatch);
        }
    }
    return finish(c.op == Op::Sync ? Delivery::Saved : Delivery::Sent);
}
} // namespace toolbox::lighting
