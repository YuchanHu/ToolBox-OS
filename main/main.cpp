#include "system/runtime.h"
#ifdef TOOLBOX_LIST_PROBE
#include "../tools/ui-render/list_probe.h"
#endif
#ifdef TOOLBOX_LIGHTING_PROBE
#include "../tools/lighting-test/board_probe.h"
#endif
#include <esp_log.h>
#include <esp_timer.h>
#ifdef TOOLBOX_SONY_PROBE
#include "sony/probe.h"
#endif

extern "C" void app_main(void)
{
    ESP_LOGI("Boot", "app_main_us=%lld", esp_timer_get_time());
#ifdef TOOLBOX_SONY_PROBE
    sony::enterProbeOnRequest();
#endif
    auto& system = toolbox::runtime();
    system.init();
#ifdef TOOLBOX_LIST_PROBE
    run_list_probe();
#endif
#ifdef TOOLBOX_LIGHTING_PROBE
    toolbox::lighting::BoardProbe::run();
#endif
    while (true) {
        system.update();
    }
}
