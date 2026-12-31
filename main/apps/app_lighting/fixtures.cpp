#include "fixtures.h"
#include <hal/utils/settings/settings.h>
#include <esp_random.h>
#include <memory>
#include <cstddef>

namespace toolbox::lighting {
namespace {
// eda806a ESP32-S3 little-endian ABI. Decode bytes, never reinterpret invalid bool or enum values.
struct Legacy {
    uint32_t version;
    uint16_t controller;
    uint8_t next_group, count;
    uint8_t saved[slots][112];
};
static_assert(sizeof(Legacy) == 904 && offsetof(Device, uuid) == 96 && offsetof(State, rgb) == 15);
static_assert(offsetof(Device, caps) == 64 && offsetof(Device, channel) == 78 &&
              offsetof(Device, target) == 86 && sizeof(Capability) == 14 && offsetof(State, mode) == 12 &&
              uint8_t(Brand::Zhiyun) == 10);
static_assert(sizeof(Fixture) == 144 && sizeof(Library) == 1164, "Keep the V2 slot layout");
bool valid(const Library &data) {
    if (data.version != 2 || !data.next_id || !data.controller || data.next_group < 2)
        return false;
    if (*reinterpret_cast<const uint8_t *>(&data.grouped) > 1)
        return false;
    for (int i = 0; i < slots; i++) {
        const auto &f = data.lamps[i];
        if (!f.id)
            continue;
        for (int j = 0; j < i; j++)
            if (f.id == data.lamps[j].id)
                return false;
        auto &d = f.device;
        auto caps = reinterpret_cast<const uint8_t *>(&d.caps);
        if (*reinterpret_cast<const uint8_t *>(&f.state.power) > 1 ||
            std::any_of(caps + 8, caps + 13, [](int b) { return b > 1; }))
            return false;
        if (network(d.brand) &&
            (!d.channel || (d.brand == Brand::ArtNet && (d.channel > 512 || d.universe > 32767))))
            return false;
        if (f.id >= data.next_id || f.team > 3 || d.brand > Brand::Unbound ||
            (f.pending() && (f.team || f.source > uint8_t(Brand::Unbound))) ||
            d.variant > YnVariant::Classic360 || d.caps.min_kelvin > d.caps.max_kelvin ||
            d.caps.min_tint > d.caps.max_tint || f.state.mode > Mode::Rgb || f.state.brightness > 1000 ||
            f.restore > 1000 || !memchr(d.name, 0, sizeof(d.name)) || !memchr(d.product, 0, sizeof(d.product)))
            return false;
    }
    return true;
}
} // namespace
bool persist(const Library &data) {
    if (!valid(data))
        return false;
    Settings s("lighting", true);
    if (s.SetBlob("fixtures_v2", &data, sizeof(data)) != ESP_OK || s.Commit() != ESP_OK)
        return false;
    auto check = std::unique_ptr<Library>(new (std::nothrow) Library);
    size_t n = sizeof(data);
    return check && s.GetBlob("fixtures_v2", check.get(), &n) == ESP_OK && n == sizeof(data) &&
           !memcmp(check.get(), &data, n);
}
Load load(Library &data) {
    Settings s("lighting");
    auto temp = std::unique_ptr<Library>(new (std::nothrow) Library);
    if (!temp)
        return Load::Invalid;
    size_t n = sizeof(Library);
    int r = s.GetBlob("fixtures_v2", temp.get(), &n);
    if (r == ESP_OK) {
        if (n != sizeof(Library) || !valid(*temp))
            return Load::Invalid;
        data = *temp;
        return Load::Ok;
    }
    if (r != ESP_ERR_NVS_NOT_FOUND)
        return Load::Invalid;
    Legacy old{};
    n = sizeof(old);
    r = s.GetBlob("fixtures", &old, &n);
    if (r == ESP_OK) {
        if (n != sizeof(old) || old.version != 1 || old.count > slots || old.next_group < 2)
            return Load::Invalid;
        temp->controller = old.controller;
        temp->next_group = old.next_group;
        for (int i = 0; i < old.count; i++) {
            auto &f = temp->lamps[i];
            auto *p = old.saved[i];
            if (p[0] > 10 || p[108] > 2 || p[96] > 1 ||
                std::any_of(p + 72, p + 77, [](int b) { return b > 1; }))
                return Load::Invalid;
            std::copy_n(p, 96, reinterpret_cast<uint8_t *>(&f.device));
            std::copy_n(p + 96, 15, reinterpret_cast<uint8_t *>(&f.state));
            f.id = temp->next_id++;
            if (f.state.brightness)
                f.restore = f.state.brightness;
        }
    } else if (r != ESP_ERR_NVS_NOT_FOUND)
        return Load::Invalid;
    if (!temp->controller)
        temp->controller = 1 + esp_random() % 0xfffe;
    if (!valid(*temp))
        return Load::Invalid;
    data = *temp;
    return persist(data) ? Load::Ok : Load::ReadOnly;
}
int Library::count() const {
    return std::count_if(std::begin(lamps), std::end(lamps), [](const Fixture &f) { return f.id != 0; });
}
bool same_device(const Device &a, const Device &b) {
    if (a.brand != b.brand)
        return false;
    if (is_broadcast(a.brand))
        return a.group == b.group && a.channel == b.channel && a.controller == b.controller;
    if (network(a.brand))
        return a.address == b.address && a.channel == b.channel && a.universe == b.universe;
    if (is_mesh(a.brand)) {
        const std::array<uint8_t, 16> empty{};
        if (a.uuid != empty && b.uuid != empty)
            return a.uuid == b.uuid;
        if (a.mesh_address && b.mesh_address)
            return a.mesh_address == b.mesh_address;
    }
    return a.address == b.address && a.address_type == b.address_type;
}
bool Fixture::accepts(const Device &d) const {
    if (!pending())
        return same_device(device, d);
    if (!source)
        return true;
    Device expected = device;
    expected.brand = Brand(source - 1);
    return same_device(expected, d);
}
int Library::reserve(const Device *candidate) {
    if (candidate)
        for (auto &f : lamps)
            if (f.id && (!f.pending() || f.source) && f.accepts(*candidate))
                return -1;
    Device d = candidate ? *candidate : Device{};
    if (!candidate)
        strcpy(d.name, "预留灯位");
    d.brand = Brand::Unbound;
    int index = add(d);
    if (index >= 0 && candidate)
        lamps[index].source = uint8_t(candidate->brand) + 1;
    return index;
}
int Library::add(const Device &d, int reserved) {
    if (reserved >= 0 &&
        (reserved >= slots || !lamps[reserved].id || !lamps[reserved].pending() || !lamps[reserved].accepts(d)))
        return -1;
    if (d.brand != Brand::Unbound)
        for (int i = 0; i < slots; ++i) {
            auto &f = lamps[i];
            if (i != reserved && f.id && (!f.pending() || f.source) && f.accepts(d))
                return -1;
        }
    for (int i = 0; i < slots; i++)
        if (reserved >= 0 ? i == reserved : !lamps[i].id) {
            auto &f = lamps[i];
            f = Fixture{};
            f.id = next_id++;
            f.device = d;
            f.state.power = false;
            f.state.kelvin = std::clamp<int>(5600, d.caps.min_kelvin, d.caps.max_kelvin);
            return i;
        }
    return -1;
}
std::vector<Target> Library::targets(bool picker) const {
    std::vector<Target> out;
    if (picker)
        out.push_back({});
    if (picker || grouped)
        for (int g = 1; g <= 3; g++) {
            for (auto &f : lamps)
                if (f.id && f.team == g) {
                    out.push_back({Kind::Group, g});
                    break;
                }
        }
    for (int i = 0; i < slots; i++)
        if (lamps[i].id && !(picker && lamps[i].pending()) && (picker || !grouped || !lamps[i].team))
            out.push_back({Kind::Single, i});
    return out;
}
bool rgb_capable(const Device &d) {
    return d.brand == Brand::Weeylite || (d.brand == Brand::Sidus && !strcmp(d.product, "400H5"));
}
std::vector<Effect> effects(const Device &d) {
    if (d.brand == Brand::Sidus && !strcmp(d.product, "400H5"))
        return {{1, "FX 14"}, {2, "FX 08"}, {3, "FX 02"}, {4, "FX 03"}};
    if (d.brand == Brand::Gvm && d.caps.fx)
        return {{1, "闪电"}, {2, "警灯"}, {3, "烛光"}, {4, "电视"}, {6, "派对"}, {11, "火焰"}, {12, "烟花"}};
    if (d.brand == Brand::Weeylite)
        return {{1, "WL 01"}, {2, "WL 02"}, {3, "WL 03"}, {4, "WL 04"}};
    return effects_for(d.brand, d.product, d.caps);
}
Summary summarize(const Library &lib, Target t) {
    Summary s;
    s.value.power = false;
    int sum = 0, kelvin = 0;
    for (int i = 0; i < slots; i++)
        if (lib.contains(t, i)) {
            const auto &f = lib.lamps[i];
            auto &c = f.device.caps;
            auto &v = f.state;
            if (!s.count++)
                s.value = v;
            if (v.power) {
                s.value.power = true;
                sum += v.brightness;
            }
            if (c.cct && c.min_kelvin < c.max_kelvin) {
                s.minimum = std::max<int>(s.minimum, c.min_kelvin);
                s.maximum = std::min<int>(s.maximum, c.max_kelvin);
                kelvin += v.kelvin;
                ++s.adjustable;
            }
            if (c.min_tint < c.max_tint) {
                ++s.tint;
                s.low = std::max<int>(s.low, c.min_tint);
                s.high = std::min<int>(s.high, c.max_tint);
            }
            if (c.hsi && !s.colors++) {
                s.value.hue = v.hue;
                s.value.saturation = v.saturation;
            }
            if (rgb_capable(f.device) && !s.rgb++)
                s.value.rgb = v.rgb;
            if (c.fx || (f.device.brand == Brand::Sidus && rgb_capable(f.device)))
                ++s.fx;
            s.decimal |= c.decimal;
        }
    if (s.count)
        s.value.brightness = (sum + s.count / 2) / s.count;
    if (s.cct())
        s.value.kelvin = std::clamp(kelvin / s.adjustable, s.minimum, s.maximum);
    return s;
}
void set_level(Fixture &f, int level) {
    level = std::clamp(level, 0, 1000);
    if (!f.device.caps.decimal)
        level = (level + 5) / 10 * 10;
    f.state.brightness = level;
    f.state.power = level > 0;
    if (level)
        f.restore = level;
}
void set_power(Fixture &f, bool on) {
    f.state.power = on;
    if (on && !f.state.brightness)
        f.state.brightness = f.restore ? f.restore : 500;
}
} // namespace toolbox::lighting
