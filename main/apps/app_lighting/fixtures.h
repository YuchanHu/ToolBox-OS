#pragma once
#include <system/lighting/radio.h>
#include <algorithm>
#include <cstring>

namespace toolbox::lighting {
constexpr int slots = 8;
enum class Kind { Single, Group, All };
struct Target {
    Kind kind = Kind::All;
    int index = 0;
    bool operator==(Target t) const { return kind == t.kind && index == t.index; }
    bool allows_key() const {
        return kind == Kind::Single || (kind == Kind::Group && index >= 1 && index <= 3);
    }
};
struct Fixture {
    uint32_t id = 0;
    Device device;
    State state;
    uint16_t restore = 500;
    uint8_t team = 0;
    // Former V2 tail padding. Read only for the new local-only brand.
    uint8_t source = 0;
    bool pending() const { return device.brand == Brand::Unbound; }
    bool accepts(const Device &d) const;
};
struct Library {
    uint32_t version = 2, next_id = 1;
    uint16_t controller = 0;
    uint8_t next_group = 2;
    bool grouped = false;
    Fixture lamps[slots]{};
    int count() const;
    int add(const Device &d, int reserved = -1);
    int reserve(const Device *candidate = nullptr);
    bool contains(Target t, int i) const {
        const auto &f = lamps[i];
        return f.id && !f.pending() &&
               (t.kind == Kind::All || (t.kind == Kind::Single ? i == t.index : f.team == t.index));
    }
    std::vector<Target> targets(bool picker = false) const;
};
enum class Load { Ok, ReadOnly, Invalid };
Load load(Library &data);
bool persist(const Library &data);
inline bool network(Brand b) {
    return b == Brand::Http || b == Brand::ArtNet;
}
bool same_device(const Device &, const Device &);
bool rgb_capable(const Device &);
std::vector<Effect> effects(const Device &);
struct Summary {
    State value{};
    int count = 0, adjustable = 0, colors = 0, rgb = 0, fx = 0, tint = 0;
    int minimum = 0, maximum = 65535, low = -32768, high = 32767;
    bool decimal = false;
    bool cct() const { return adjustable && minimum < maximum; }
};
Summary summarize(const Library &, Target);
void set_level(Fixture &, int level);
void set_power(Fixture &, bool on);
} // namespace toolbox::lighting
