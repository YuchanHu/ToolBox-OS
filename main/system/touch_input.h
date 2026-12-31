#pragma once
#include <hal/touch_history.h>
#include <lvgl.h>

namespace toolbox {
bool touch_input_blocked();
// Acquisition time for the current LVGL sample, even when a burst is drained in one tick.
uint32_t touch_sample_tick();
uint32_t previous_touch_tick();
void set_touch_input_blocked(lv_indev_t* input, bool blocked);
void route_touch_sample(lv_indev_t* input, lv_indev_data_t* data,
                        const TouchSample& sample, bool more);
}
