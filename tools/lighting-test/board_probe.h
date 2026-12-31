#pragma once
// Built only with -DTOOLBOX_LIGHTING_PROBE=ON. No stored fixture, connect, provisioning or write.
#include <apps/app_lighting/app_lighting.h>
#include <system/ui.h>
#include <system/ble.h>
#include <hal/hal.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <atomic>
#include <memory>

extern std::atomic<unsigned> lighting_presented;
namespace toolbox::lighting {
struct BoardProbe {
    static inline std::atomic<unsigned> draws{0}, lv_stack{0};
    static void report(const char *stage) {
        ESP_LOGI("LightQA", "%s internal=%u largest=%u psram=%u main_stack=%u lvgl_stack=%u draws=%u", stage,
                 unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
                 unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
                 unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
                 unsigned(uxTaskGetStackHighWaterMark(nullptr)), lv_stack.load(), draws.load());
    }
    static void run() {
        using Page = Console::Page;
        auto opened = esp_timer_get_time();
        auto app = std::unique_ptr<Console>(new (std::nothrow) Console);
        if (!app) {
            report("allocation_failed");
            return;
        }
        auto &c = *app;
        report("begin");
        {
            LvglLockGuard lock;
            GetHAL().presentBootHome();
            c.root = ui::round_page(lv_screen_active());
            lv_obj_add_event_cb(c.root, Console::event, LV_EVENT_DELETE, &c);
            lv_obj_add_event_cb(c.root, Console::event, LV_EVENT_DRAW_MAIN_BEGIN, &c);
            lv_obj_add_event_cb(c.root, Console::event, LV_EVENT_DRAW_MAIN, &c);
            lv_obj_add_event_cb(
                c.root,
                [](lv_event_t *) {
                    auto count = ++draws;
                    if (count % 16 == 1)
                        lv_stack = uxTaskGetStackHighWaterMark(nullptr);
                },
                LV_EVENT_DRAW_POST, nullptr);
        }
        for (int i = 0; i < slots; i++) {
            Device d;
            d.brand = Brand::Sidus;
            d.address[5] = i + 1;
            d.mesh_address = i + 2;
            strcpy(d.product, "400H5");
            d.caps = find_product(d.brand, d.product)->caps;
            snprintf(d.name, sizeof(d.name), "QA PT2c %d", i + 1);
            c.data.add(d);
            set_level(c.data.lamps[i], 800 - i * 75);
        }
        c.frame_at = GetHAL().millis();
        c.show(Page::Home);
        ESP_LOGI("LightQA", "setup_us=%u", unsigned(esp_timer_get_time() - opened));
        auto pause = [](int ms) { vTaskDelay(std::max<TickType_t>(1, pdMS_TO_TICKS(ms))); };
        pause(350);
        for (int cycle = 0; cycle < 3; cycle++) {
            uint32_t start = GetHAL().millis(), last = start;
            unsigned before = draws.load(), flings = 0, shown = lighting_presented.load();
            while (GetHAL().millis() - start < 8000) {
                auto now = GetHAL().millis();
                if (!c.scroll.moving) {
                    c.scroll.velocity = flings++ % 2 ? -3000 : 3000;
                    c.scroll.release();
                }
                c.scroll.step(now - last);
                last = now;
                c.present(97, 291);
                pause(12);
            }
            ESP_LOGI("LightQA", "scroll cycle=%d ms=%u flings=%u draw_callbacks=%u presented=%u", cycle,
                     unsigned(GetHAL().millis() - start), flings, draws.load() - before,
                     lighting_presented.load() - shown);
            c.target = {Kind::Single, 0};
            c.mode = Mode::Cct;
            c.show(Page::Detail);
            {
                LvglLockGuard lock;
                c.shade = 0;
                lv_obj_invalidate(c.root);
            }
            pause(200);
            before = draws.load();
            shown = lighting_presented.load();
            start = GetHAL().millis();
            for (unsigned k = 0;; k++) {
                auto now = GetHAL().millis();
                int dx = int((now - start) % 1200);
                TouchSample s{dx >= 0, int16_t(40 + std::min(dx, 1200 - dx) * 385 / 600), 207, now};
                s.event = k ? TouchEvent::Move : TouchEvent::Down;
                if (now - start >= 3000) {
                    s.event = TouchEvent::Up;
                    s.pressed = false;
                }
                c.touch(s);
                c.update_motion(now);
                if (!s.pressed)
                    break;
                pause(8);
            }
            // Synthetic commands are discarded here, never passed to Session::update.
            c.session.cancel(0);
            c.dirty = false;
            ESP_LOGI("LightQA", "slider cycle=%d ms=%u draw_callbacks=%u presented=%u", cycle,
                     unsigned(GetHAL().millis() - start), draws.load() - before,
                     lighting_presented.load() - shown);
            for (auto m : {Mode::Cct, Mode::Hsi, Mode::Rgb, Mode::Fx}) {
                c.mode = m;
                c.show(Page::Detail);
                for (int k = 0; k < 24; k++) {
                    set_level(c.data.lamps[0], 40 * k);
                    {
                        LvglLockGuard lock;
                        c.shade = 0;
                    }
                    c.present(0, 466);
                    pause(18);
                }
            }
            c.show(Page::Groups);
            pause(150);
            c.show(Page::Targets);
            pause(150);
            c.home_at = 0;
            c.show(Page::Home);
            {
                LvglLockGuard lock;
                c.shade = 0;
                lv_obj_invalidate(c.root);
            }
            pause(300);
            report("after_pages");
        }
        c.tab = 0;
        auto scanning = esp_timer_get_time();
        c.scan();
        ESP_LOGI("LightQA", "scan_start_us=%u", unsigned(esp_timer_get_time() - scanning));
        c.show(Page::Discover);
        auto start = GetHAL().millis();
        while (GetHAL().millis() - start < 12000) {
            tick();
            if (c.poll_scan(GetHAL().millis()))
                c.present();
            pause(20);
        }
        ESP_LOGI("LightQA", "scan phase=%d candidates=%u ble=%d", int(status().phase), unsigned(c.found.size()),
                 int(ble_enabled()));
        report("scan");
        auto closing = esp_timer_get_time();
        c.onClose();
        ESP_LOGI("LightQA", "close_us=%u", unsigned(esp_timer_get_time() - closing));
        app.reset();
        pause(550);
        report("finished");
    }
};
} // namespace toolbox::lighting
