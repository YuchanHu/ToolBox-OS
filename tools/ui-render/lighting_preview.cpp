#include <apps/app_lighting/app_lighting.h>
#include <apps/app_lighting/display_name.h>
#include <apps/app_launcher/view/view.h>
#include <system/lighting/bridge.h>
#include <system/ble.h>
#include <system/fonts.h>
#include <hal/utils/settings/settings.h>
#include <iostream>
#include <utility>
extern toolbox::TouchHistory input_history;
extern unsigned flushed_pixels;
extern bool full_render, list_render;
void record_motion(const char*, int, std::function<void(int)>, std::function<void()>);
void advance(unsigned);
void require(bool, const char *);
void screenshot(const char *);
lv_obj_t *find_text(lv_obj_t *, const char *);

namespace toolbox::lighting {
namespace {
RadioState preview;
std::vector<std::pair<Device, State>> sent;
int fail_address = -1;
Device sample(int i) {
    Device d;
    constexpr Brand brands[] = {Brand::Sidus, Brand::Zhiyun, Brand::Godox, Brand::Yongnuo,
                                Brand::Inkee, Brand::Neewer, Brand::Gvm,   Brand::Lyd};
    constexpr const char *ids[] = {"400H5", "PL105", "0010", "", "", "", "", ""};
    constexpr const char *names[] = {"amaran PT2c", "MOLUS X100",    "Godox ML60Bi", "YN150ULTRABI",
                                     "影器 5",      "Neewer RGB660", "GVM 800D-RGB", "LYD"};
    d.brand = brands[i];
    d.address[5] = i + 1;
    snprintf(d.name, sizeof(d.name), "%s", names[i]);
    snprintf(d.product, sizeof(d.product), "%s", ids[i]);
    if (i < 3)
        d.caps = find_product(d.brand, d.product)->caps;
    if (i == 1)
        d.target = 0x8003;
    if (i == 3) {
        d.caps.decimal = true;
        d.channel = 12;
    }
    if (i == 5)
        d.caps.cct = false;
    if (is_mesh(d.brand)) {
        d.mesh_address = d.mesh_element = i + 2;
        d.uuid[0] = i + 1;
    }
    return d;
}
} // namespace
const char *brand_name(Brand b) {
    const char *n[] = {"影器",   "永诺", "amaran", "LYD",      "神牛",      "印迹",  "金贝",
                       "新摄角", "南光", "Ulanzi", "智云",     "Weeylite",  "HTTP",  "Art-Net",
                       "Neewer", "GVM",  "斯丹德", "SmallRig", "南光 Mesh", "待配对"};
    return n[int(b)];
}
bool is_broadcast(Brand b) {
    return b == Brand::Inkee || b == Brand::Lyd || b == Brand::Weeylite;
}
bool is_mesh(Brand b) {
    return b == Brand::Sidus || b == Brand::Godox || b == Brand::Lumin || b == Brand::Jinbei ||
           b == Brand::NanliteMesh || b == Brand::SmallRig;
}
void start(Brand b) {
    set_ble_enabled(true);
    preview = {};
    preview.phase = Phase::Scanning;
    for (int i : {6, 5, 1, 3, 2, 0})
        if (is_mesh(sample(i).brand) == is_mesh(b))
            preview.devices.push_back(sample(i));
}
void stop() {
    preview = {};
}
void defer_readback() {
}
void tick() {
}
RadioState status() {
    return preview;
}
void stop_discovery(bool) {
    stop();
}
bool inspect(const Device &d, RadioState &r) {
    if (!preview.selected_valid || !same_device(preview.selected, d))
        return false;
    r = preview;
    return true;
}
bool activate(const Device &d, bool) {
    preview = {};
    preview.selected = d;
    preview.selected_valid = true;
    preview.phase = d.address[5] == fail_address ? Phase::Error : Phase::Ready;
    return true;
}
void forget(const Device &) {
    stop();
}
void set_channel(uint16_t channel) {
    preview.selected.channel = channel;
}
void send(const State &s, bool) {
    sent.emplace_back(preview.selected, s);
}
void pair_inkee() {
}
namespace bridge {
uint32_t submit(const Device &, const State &) {
    return 1;
}
Result poll(uint32_t) {
    return Result::Datagram;
}
void cancel() {
}
} // namespace bridge
static void check_store() {
    auto &db = Settings::storage;
    for (int count : {0, 1, 8}) {
        std::string bytes(904, 0);
        bytes[0] = 1;
        bytes[4] = 0x34;
        bytes[5] = 0x12;
        bytes[6] = 9;
        bytes[7] = char(count);
        for (int i = 0; i < count; i++) {
            auto d = sample(i);
            if (d.brand > Brand::Zhiyun)
                d.brand = Brand::Xsj;
            State v;
            v.brightness = 651;
            memcpy(bytes.data() + 8 + i * 112, &d, 96);
            memcpy(bytes.data() + 104 + i * 112, &v, 15);
        }
        db.erase("lightingfixtures_v2");
        db["lightingfixtures"] = bytes;
        Library a, b;
        require(load(a) == Load::Ok && load(b) == Load::Ok && b.count() == count && b.controller == 0x1234 &&
                    b.next_group == 9 && db["lightingfixtures"] == bytes,
                "V1 migration/restart");
        for (int i = 0; i < count; i++)
            require(b.lamps[i].state.brightness == 651 && b.lamps[i].device.address[5] == i + 1 &&
                        b.lamps[i].device.channel == sample(i).channel,
                    "V1 fields");
        if (count == 8) {
            require(b.add(sample(0)) < 0, "ninth fixture");
            auto id = b.lamps[1].id;
            b.lamps[1] = {};
            require(b.add(sample(1)) == 1 && b.lamps[1].id != id && !b.lamps[1].team, "slot identity");
        }
        db.erase("lightingfixtures_v2");
        Settings::fail_write = true;
        require(load(a) == Load::ReadOnly && db["lightingfixtures"] == bytes, "NVS full");
        Settings::fail_write = false;
        Settings::fail_commit = true;
        require(load(a) == Load::ReadOnly && db["lightingfixtures"] == bytes, "commit failure");
        Settings::fail_commit = false;
        db["lightingfixtures"] = bytes.substr(1);
        require(load(a) == Load::Invalid, "truncated V1");
        bytes[0] = 9;
        db["lightingfixtures"] = bytes;
        require(load(a) == Load::Invalid && !db.count("lightingfixtures_v2"), "unknown V1");
        db.erase("lightingfixtures");
    }
    db["lightingfixtures_v2"] = "invalid";
    Library lib;
    require(load(lib) == Load::Invalid && db["lightingfixtures_v2"] == "invalid", "invalid V2 preserved");
    db.erase("lightingfixtures_v2");
}
static void check_session() {
    set_ble_enabled(false);
    Library lib;
    Session queue;
    for (int i = 0; i < 3; i++) {
        lib.add(sample(i));
        lib.lamps[i].team = 1;
        set_level(lib.lamps[i], 400 + i * 100);
        queue.queue(lib, i, Op::Adjust, LevelField);
    }
    fail_address = 2;
    for (unsigned t = 1; t < 400; t += 10)
        queue.update(lib, t);
    require(ble_enabled(), "Saved fixtures must start BLE on demand");
    require(sent.size() == 2 && sent[0].first.address[5] == 1 && sent[1].first.address[5] == 3 &&
                queue.device[1].delivery == Delivery::Offline,
            "partial failure attribution");
    fail_address = -1;
    set_ble_enabled(false);
    queue.queue(lib, 1, Op::Sync);
    queue.update(lib, 400);
    require(!ble_enabled() && queue.idle() && sent.size() == 2, "Background sync respects disabled BLE");
    queue.queue(lib, 1, Op::Retry);
    for (unsigned t = 401; t < 500; t += 10)
        queue.update(lib, t);
    require(ble_enabled() && sent.size() == 3 && sent.back().first.address[5] == 2,
            "Explicit retry restarts BLE for the failed fixture only");
    preview.selected = sample(0);
    preview.report.fields = LevelField;
    preview.report.value.brightness = 123;
    preview.report.at = 501;
    queue.update(lib, 510);
    require(lib.lamps[1].state.brightness == 500, "stale report");
    queue.cancel();
    for (int i = 0; i < 100; i++) {
        set_level(lib.lamps[0], i * 10);
        queue.queue(lib, 0, Op::Adjust, LevelField);
    }
    queue.queue(lib, 1, Op::Switch, PowerField);
    for (unsigned t = 601; t < 800; t += 10)
        queue.update(lib, t);
    require(sent.size() == 5 && sent[3].second.brightness == 990 && sent[4].second.brightness == 500,
            "coalesce per fixture");
    queue.queue(lib, 1, Op::Switch);
    lib.lamps[1] = {};
    lib.add(sample(3));
    queue.update(lib, 810);
    require(sent.size() == 5, "reused slot rejects stale write");
    queue.cancel();
    sent.clear();
    set_level(lib.lamps[0], 700);
    queue.queue(lib, 0, Op::Adjust, LevelField);
    queue.update(lib, 910);
    queue.update(lib, 920);
    preview.report.fields = LevelField;
    preview.report.at = 925;
    preview.report.value.brightness = 620;
    queue.update(lib, 930);
    require(queue.device[0].delivery == Delivery::Mismatch && lib.lamps[0].state.brightness == 620,
            "mismatched brightness is visible");
    preview.report.at = 1000;
    preview.report.value.brightness = 670;
    queue.update(lib, 1010);
    require(queue.device[0].delivery == Delivery::Read && queue.device[0].actual.fields == LevelField &&
                lib.lamps[0].state.brightness == 670,
            "partial readback");
    queue.update(lib, 16001);
    require(queue.device[0].delivery == Delivery::Saved && !queue.device[0].actual.fields,
            "expired notification cannot confirm");
    preview.phase = Phase::Error;
    queue.update(lib, 16002);
    fail_address = -1;
    for (unsigned t = 17003; t < 17100; t += 10)
        queue.update(lib, t);
    require(sent.size() == 1 && queue.idle(), "reconnect must not replay");
    queue.cancel();
    sent.clear();
    lib.lamps[2].device.caps.min_kelvin = 12000;
    lib.lamps[2].device.caps.max_kelvin = 14000;
    require(!summarize(lib, {}).cct(), "disjoint CCT ranges");
    auto &f = lib.lamps[0];
    set_level(f, 651);
    set_level(f, 0);
    set_power(f, true);
    require(f.state.brightness == 651, "restore after zero");
    for (int n = 1; n <= 4; n++) {
        Panel p;
        for (int i = 0; i < n; i++) {
            Item x;
            x.hit = {Action::Quick, i};
            p.foot.push_back(x);
        }
        int y = footer(n, 0).y;
        for (int x = 0; x < 466; x++)
            require(p.hit(x, y - 6).action == Action::None, "footer extends too high");
        for (int i = 1; i < n; i++) {
            auto b = footer(n, i);
            for (int x = b.x - 10; x < b.x; x++)
                require(p.hit(x, y + 15).action == Action::None, "gap hit");
            require(p.hit(b.x + 12, y + 12).index == i, "wrong footer segment");
        }
    }
}
} // namespace toolbox::lighting
void check_lighting() {
    using namespace toolbox::lighting;
    check_store();
    check_session();
    for (auto stage : {WaitScreen::Stage::Open, WaitScreen::Stage::Close}) {
        auto count = lv_obj_get_child_count(lv_screen_active());
        {
            WaitScreen wait(stage);
            advance(100);
            require(lv_obj_get_child_count(lv_screen_active()) == count, "fast operation has no splash");
            advance(160);
            require(lv_obj_get_child_count(lv_screen_active()) == count + 1, "slow operation shows progress");
            screenshot(stage == WaitScreen::Stage::Open ? "lighting-open" : "lighting-exit");
        }
        require(lv_obj_get_child_count(lv_screen_active()) == count, "progress overlay cleanup");
    }
    Device malformed;
    strcpy(malformed.name, "YN灯光（Ａ）🧪\xF0\x9F");
    require(display_name(malformed, toolbox_misans_lighting_20) == "YN灯光(A)", "BLE glyph normalization");
    {
        AppLighting app;
        mooncake::AppProps_t props;
        props.appID = 1;
        props.info = app.getAppInfo();
        view::LauncherView drawer;
        drawer.init({props});
        advance(40);
        require(find_text(drawer.root(), "灯光控制"), "lighting drawer");
        screenshot("lighting-drawer");
    }
    AppLighting app;
    app.baseCreate();
    auto poll = [&](int ms) {
        for (int i = 0; i < ms; i += 10) {
            advance(10);
            app.baseUpdate();
        }
    };
    auto touch = [&](bool pressed, int x, int y, int delay = 30) {
        input_history.push({pressed, int16_t(x + 1), int16_t(y), lv_tick_get()});
        poll(delay);
    };
    auto tap = [&](int x, int y) {
        touch(true, x, y);
        touch(false, x, y, 230);
    };
    auto key = [&](bool a) {
        auto &h = GetHAL();
        h.rawA = a;
        h.rawB = !a;
        poll(90);
        h.rawA = h.rawB = false;
        poll(230);
    };
    auto open = [&]() {
        app.open();
        app.baseUpdate();
        poll(80);
    };
    auto close = [&]() {
        app.close();
        app.baseUpdate();
        poll(30);
        require(status().phase == Phase::Off, "stop radio");
    };
    open();
    key(true);
    require(app.currentState() != mooncake::AppAbility::StateSleeping && sent.empty(), "empty home ignores A");
    screenshot("lighting-empty");
    toolbox::set_ble_enabled(false);
    tap(233, 420);
    require(toolbox::ble_enabled(), "Discovery must start BLE on demand");
    screenshot("lighting-scan");
    tap(230, 210);
    tap(233, 420);
    screenshot("lighting-pending");
    Library pending;
    require(load(pending) == Load::Ok && pending.count() == 1 && pending.lamps[0].pending() &&
                !pending.contains({}, 0) && pending.lamps[0].accepts(sample(6)) &&
                !pending.lamps[0].accepts(sample(5)),
            "pre-save identity and exclusion");
    auto id = pending.lamps[0].id;
    close();
    open();
    key(true);
    require(app.currentState() != mooncake::AppAbility::StateSleeping, "home ignores A");
    tap(323, 60);
    tap(233, 420);
    tap(233, 420);
    require(load(pending) == Load::Ok && pending.count() == 2 && pending.lamps[1].pending() && sent.empty(),
            "add while unpaired");
    tap(230, 190);
    screenshot("lighting-bind");
    tap(230, 265);
    tap(295, 420);
    poll(300);
    require(load(pending) == Load::Ok && pending.count() == 2 && !pending.lamps[0].pending() &&
                pending.lamps[0].id != id && pending.lamps[1].pending() && sent.empty(),
            "bind in place without replay");
    close();
    Settings::storage.erase("lightingfixtures_v2");
    open();
    tap(233, 420);
    key(false);
    require(sent.empty(), "scan ignores B");
    tap(232, 121);
    screenshot("lighting-broadcast");
    tap(232, 210);
    screenshot("lighting-pair");
    key(true);
    tap(355, 121);
    screenshot("lighting-bridge");
    tap(231, 322);
    screenshot("lighting-address");
    key(true);
    tap(113, 121);
    poll(6300);
    tap(175, 420);
    tap(295, 420);
    screenshot("lighting-confirm");
    key(false);
    require(sent.empty(), "confirmation ignores B");
    key(true);
    tap(323, 60);
    poll(180);
    tap(175, 420);
    tap(295, 420);
    poll(600);
    close();
    Library added;
    auto loaded = load(added);
    require(loaded == Load::Ok && added.count() == 4, "batch add");
    Library lib;
    lib.controller = 321;
    for (int i = 0; i < 8; i++) {
        lib.add(sample(i));
        set_level(lib.lamps[i], i == 0 ? 800 : i == 1 ? 650 : i == 2 ? 400 : 1000);
        lib.lamps[i].state.kelvin = i == 1 ? 4300 : i == 2 ? 3200 : 5600;
        if (i == 0 || i == 2 || i == 5 || i == 7) {
            require(persist(lib), "fixture save");
            open();
            screenshot(("lighting-count-" + std::to_string(i + 1)).c_str());
            close();
        }
    }
    Library fixed;
    fixed.controller = 123;
    auto unit = sample(5);
    strcpy(unit.name, "Neewer RGB660-0123456789 ABCD V2");
    fixed.add(unit);
    set_level(fixed.lamps[0], 1000);
    require(persist(fixed), "long name");
    open();
    screenshot("lighting-long");
    tap(230, 230);
    screenshot("lighting-fixed");
    close();
    require(persist(lib), "restore eight fixtures");
    open();
    screenshot("lighting-home");
    if (list_render) {
        poll(350);
        record_motion("lighting-motion", 144, [](int i) {
            for (int start : {10, 78}) {
                const int t = i - start;
                if (t < 0 || t > 10) continue;
                input_history.push({t < 10, 233, int16_t(start == 10 ? 350 - 23*t : 120 + 23*t), lv_tick_get()});
            }
        }, [&] { app.baseUpdate(); });
        require(sent.empty(), "Scrolling preview must never send a lighting command");
        close();
        open();
    }
    key(false);
    require(sent.empty(), "home ignores B");
    touch(true, 210, 330);
    touch(true, 210, 235);
    touch(true, 210, 105);
    touch(false, 210, 105);
    for (int k = 0; k < 36; k++) {
        poll(30);
        if (!full_render)
            screenshot(("lighting-motion-" + std::to_string(k)).c_str());
    }
    require(sent.empty(), "scroll emits zero frames");
    screenshot("lighting-last");
    touch(true, 220, 175);
    touch(true, 220, 280);
    touch(false, 220, 280, 90);
    touch(true, 220, 310);
    touch(true, 220, 155);
    touch(false, 220, 155, 1300);
    require(sent.empty(), "Braking and reversing a flick must not send brightness commands");
    tap(143, 60);
    require(app.currentState() == mooncake::AppAbility::StateSleeping && sent.empty(),
            "Lighting home back must exit without switching view or commanding fixtures");
    open();
    tap(233, 140);
    require(preview.selected.brand == Brand::Sidus, "open first slot");
    screenshot("lighting-cct");
    require(sent.empty(), "no replay on selection");
    touch(true, 323, 60);
    touch(true, 318, 92, 160); // Hold before releasing so the system retracts this short pull.
    touch(false, 318, 92, 310);
    require(sent.empty(), "header drag cannot toggle power");
    tap(323, 60);
    require(sent.size() == 1 && !sent.back().second.power, "header power tap routed once");
    tap(323, 60);
    require(sent.size() == 2 && sent.back().second.power, "header power on");
    sent.clear();
    tap(183, 121);
    screenshot("lighting-hsi");
    tap(280, 121);
    screenshot("lighting-rgb");
    tap(369, 121);
    screenshot("lighting-fx");
    tap(91, 121);
    tap(233, 50);
    screenshot("lighting-select");
    key(false);
    tap(233, 141);
    poll(400);
    screenshot("lighting-all");
    key(false);
    require(sent.empty(), "all and selector ignore B");
    key(true);
    tap(295, 420);
    tap(230, 141);
    tap(230, 241);
    screenshot("lighting-group");
    key(false);
    require(sent.empty(), "groups ignore B");
    tap(230, 418);
    screenshot("lighting-grouped");
    tap(230, 144);
    screenshot("lighting-groupctl");
    key(false);
    poll(200);
    require(sent.size() == 2 && !sent[0].second.power && !sent[1].second.power, "group B off");
    key(false);
    poll(200);
    require(sent.size() == 4 && sent[2].second.brightness == 800 && sent[3].second.brightness == 650,
            "group B restore");
    key(true);
    tap(233, 60);
    tap(213, 140);
    sent.clear();
    key(false);
    require(sent.size() == 1 && !sent[0].second.power, "single B off");
    key(false);
    sent.clear();
    touch(true, 160, 200, 70);
    require(!sent.empty() && sent.back().second.brightness < 400, "slider reacts before finger moves");
    flushed_pixels = 0;
    for (int x = 170; x <= 440; x += 10)
        touch(true, x, 200);
    if (!full_render)
        require(flushed_pixels < 28u * 466 * 220, "slider redraw region");
    touch(false, 445, 200, 200);
    require(!sent.empty() && sent.back().second.brightness == 1000, "absolute right endpoint");
    tap(41, 326);
    require(sent.back().second.kelvin == 2700, "absolute CCT endpoint");
    tap(335, 412);
    screenshot("lighting-options");
    tap(175, 420);
    screenshot("lighting-delete");
    sent.clear();
    key(false);
    require(sent.empty(), "delete ignores B");
    key(true);
    key(true);
    key(true);
    sent.clear();
    touch(true, 160, 143);
    touch(true, 106, 143);
    touch(false, 106, 143, 220);
    require(!sent.empty() && sent.back().second.brightness == 800, "row swipe left");
    close();
    open();
    sent.clear();
    GetHAL().rawA = GetHAL().rawB = true;
    poll(1100);
    GetHAL().rawA = false;
    poll(40);
    GetHAL().rawB = false;
    poll(240);
    require(app.currentState() == mooncake::AppAbility::StateSleeping && sent.empty(), "GoHome chord");
    std::cout << "Passed lighting V2.5 migration, identity, queue, groups, touch, KEY A/B and LVGL pages\n";
}
