#pragma once
// Optional COM3 benchmark. Record completed panel transfers without logging during motion.
#include <hal/hal.h>
#include <system/shell.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <atomic>
#include <apps/app_lighting/app_lighting.h>
#include <memory>
#include <algorithm>

namespace {
std::atomic<unsigned> list_frames{0};
uint32_t list_times[2400];
}

void list_frame_presented(uint32_t us)
{
    unsigned n = list_frames.load();
    if (n < std::size(list_times)) {
        list_times[n] = us;
        list_frames.store(n + 1);
    }
}

// Drive the real panel and shell with synthetic data only. No radio commands or storage changes.
namespace toolbox::lighting {
struct MotionProbe {
    static void run() {
        auto app = std::make_unique<Console>();
        auto& c = *app;
        {
            LvglLockGuard lock;
            GetHAL().presentBootHome();
            c.root = ui::round_page(lv_screen_active());
            lv_obj_add_event_cb(c.root, Console::event, LV_EVENT_ALL, &c);
        }
        for (int i = 0; i < slots; ++i) {
            Device d{};
            d.brand = Brand::Sidus;
            d.address[5] = i + 1;
            d.mesh_address = i + 2;
            strcpy(d.product, "400H5");
            d.caps = find_product(d.brand, d.product)->caps;
            snprintf(d.name, sizeof(d.name), "QA PT2c %d", i + 1);
            c.data.add(d);
            set_level(c.data.lamps[i], 800 - i * 75);
        }
        c.show(Console::Page::Home);
        vTaskDelay(pdMS_TO_TICKS(700));
        for (int phase = 0; phase < 3; ++phase) {
            const int range = phase == 0 ? std::min(500, int(c.scroll.limit)) : phase == 1 ? 128 : 432;
            if (phase) {
                LvglLockGuard lock;
                shell_touch(true, 233, 16);
            }
            const unsigned begin = list_frames.load();
            const auto start = esp_timer_get_time();
            const int duration = phase == 0 ? 4000 : 2500;
            while (true) {
                const int t = int((esp_timer_get_time() - start) / 1000);
                if (t >= duration) break;
                const int half = phase == 0 ? 1000 : 500;
                const int y = range * (half - std::abs(half - t % (2 * half))) / half;
                if (!phase) {
                    c.scroll.position = float(y);
                    c.present(97, 291);
                } else {
                    LvglLockGuard lock;
                    shell_touch(true, 233, 16 + y);
                }
                vTaskDelay(pdMS_TO_TICKS(4));
            }
            unsigned end = list_frames.load();
            if (end > begin + 1) {
                auto* times = list_times + begin;
                unsigned n = end - begin - 1, elapsed = times[n] - times[0];
                for (unsigned i = 0; i < n; ++i) times[i] = times[i+1] - times[i];
                std::sort(times, times + n);
                ESP_LOGI("ListQA", "phase=%d range=%d frames=%u elapsed=%u fps_x100=%u p50=%u p95=%u max=%u",
                         phase, range, n+1, elapsed, unsigned(n * 100000000ULL / elapsed),
                         times[n/2], times[n*95/100], times[n-1]);
            }
            if (phase) {
                LvglLockGuard lock;
                shell_touch(false, 233, 16 + range);
            }
            vTaskDelay(pdMS_TO_TICKS(350));
        }
        LvglLockGuard lock;
        shell_dismiss_touch_overlays();
        lv_obj_delete(c.root);
    }
};
}
static void run_list_probe()
{
    toolbox::lighting::MotionProbe::run();
    lv_obj_t* list;
    {
        LvglLockGuard lock;
        toolbox::shell_open_settings();
        list = lv_obj_get_child(lv_obj_get_child(lv_layer_top(), 0), 2);
    }
    vTaskDelay(pdMS_TO_TICKS(650));
    for (int pass = 0; pass < 3; ++pass) {
        unsigned begin = list_frames.load();
        auto start = esp_timer_get_time();
        while (true) {
            {
                LvglLockGuard lock;
                if (!lv_obj_is_valid(list)) return;
                int t = int((esp_timer_get_time() - start) / 1000);
                if (t >= 6000) break;
                // Six full-length passes, 500 pixels per second. Request positions every 4 ms when the GUI lock is available.
                lv_obj_scroll_to_y(list, 500 - std::abs(500 - (t / 2) % 1000), LV_ANIM_OFF);
            }
            vTaskDelay(pdMS_TO_TICKS(4));
        }
        // Allow DMA to finish. The idle layout pass after motion is separate.
        vTaskDelay(pdMS_TO_TICKS(150));
        unsigned end = list_frames.load();
        unsigned all = end;
        while (end > begin && uint32_t(list_times[end-1] - uint32_t(start)) >= 6000000) --end;
        ESP_LOGI("ListQA", "round=%d tail_frames=%u", pass+1, all-end);
        if (end > begin + 1) {
            auto* times = list_times + begin;
            unsigned n = end - begin - 1, elapsed = times[n] - times[0];
            for (unsigned i = 0; i < n; ++i) times[i] = times[i+1] - times[i];
            std::sort(times, times + n);
            ESP_LOGI("ListQA", "frames=%u elapsed_us=%u fps_x100=%u p50=%u p95=%u max=%u over25ms=%u",
                     n + 1, elapsed, unsigned(n * 100000000ULL / elapsed), times[n/2], times[n*95/100],
                     times[n-1], unsigned(times + n - std::upper_bound(times, times+n, 25000)));
        }
    }
    LvglLockGuard lock;
    toolbox::shell_close_settings();
}
