#include "shell.h"
#include "fonts.h"
#include "ui.h"
#include "round_ui.h"
#include "ble.h"
#include "runtime.h"
#include <src/core/lv_obj_draw_private.h>
#include <src/misc/lv_area_private.h>
#include <src/misc/cache/instance/lv_image_cache.h>
#include <hal/hal.h>
#include <hal/refresh_metrics.h>
#include <hal/utils/settings/settings.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <ctime>
#include <string>
#include <atomic>

namespace toolbox {
namespace {
constexpr uint32_t accent = 0x9dc6ff;
constexpr int wipe_height = ui::screen_diameter;
lv_obj_t *drawer, *lockscreen, *lock_content, *digital, *date_label, *status, *dial;
lv_obj_t *overlay, *clock_panel, *clock_time, *clock_battery, *controls;
lv_obj_t *control_battery, *wifi_button, *settings, *dial_date, *dial_battery;
lv_obj_t *brightness, *volume, *network_text;
lv_obj_t* settings_list = nullptr;
int settings_offset = 0;
lv_obj_t *wifi_icon, *wifi_indicator;
lv_obj_t *network_name = nullptr;
lv_obj_t *control_time, *brightness_value, *volume_value, *dial_battery_icon;
lv_obj_t *lock_wifi, *lock_battery, *dial_day, *lock_status_row;
lv_obj_t *clock_battery_icon, *control_battery_icon;
lv_obj_t *unlock_wipe = nullptr;
lv_draw_buf_t *unlock_lock_pixels = nullptr, *unlock_drawer_pixels = nullptr;
// One image serves both directions of the second pull. Live widgets take over at rest.
lv_obj_t *controls_motion = nullptr;
lv_draw_buf_t *controls_pixels = nullptr, *clock_pixels = nullptr;
lv_obj_t* clock_content = nullptr;
bool taking_clock_snapshot = false;
bool controls_captured = false, prepare_pending = false;
int controls_sheet_y = 0;
bool overlay_face_cached = false, backdrop_dimmed = false;

// Exponentially-smoothed vertical drag speed, shared by the unlock-swipe and
// pull-down gestures so both can do a velocity-aware release animation.
struct VelocityTracker {
    bool sampled = false;
    int y = 0;
    uint32_t tick = 0;
    float velocity = 0;
    void reset(int start_y, uint32_t now) { sampled = false; y = start_y; tick = now; velocity = 0; }
    void sample(int current_y, uint32_t now) {
        const uint32_t elapsed = now - tick;
        if (!elapsed || y == current_y) return;
        const float speed = static_cast<float>(y - current_y) / elapsed;
        velocity = sampled ? 0.65f * speed + 0.35f * velocity : speed;
        sampled = true;
        tick = now;
        y = current_y;
    }
};
VelocityTracker unlock_motion, pull_motion;
lv_obj_t *wifi_switch = nullptr;
enum class Page { None, Settings, Wifi, Ap, Faces, Ble, Display, Sound, Info, Power, Phone };
Page page = Page::None;
std::function<void()> settings_closed;
uint32_t clock_shown_at = 0;
bool overlay_closing = false;
std::array<std::array<lv_point_precise_t, 2>, 60> tick_points;
void render_page(Page target);
void update_time();
lv_obj_t *ble_status = nullptr;
bool pending_ble = false, desired_ble = false;
bool pending_provision = false, desired_provision = false;
bool provisioning_visible = false;
std::array<lv_obj_t*, 3> hands;
std::array<std::array<lv_point_precise_t, 2>, 3> hand_points;
bool locked = true, analog = false, settling = false;
int overlay_level = 0;
int dial_battery_percent = -1;
int unlock_progress = 0;
int rendered_progress = -1;
bool lock_snapshot_dirty = true;
bool drawer_snapshot_dirty = false;
std::array<int, 3> hand_steps{-1, -1, -1};
uint32_t last_second = UINT32_MAX;
bool was_pressed = false, captured = false, unlock_dragging = false;
lv_obj_t* top_tap_target = nullptr;
bool top_tap_moved = false;
uint32_t top_tap_down = 0;
const ShellTap* current_top_tap = nullptr;
// Live-tracked drag state for the two pull-down overlays (time card / control center).
bool pull_dragging = false, pull_closing = false;
lv_obj_t *pull_surface = nullptr;
int pull_height = 0, pull_origin = 0;
int start_x, start_y, last_x, last_y;
bool pending_brightness = false, pending_volume = false, pending_wifi = false;
bool save_brightness = false, save_volume = false;
int desired_brightness = 0, desired_volume = 0;
bool desired_wifi = false;
bool pending_face = false;
std::atomic<uint32_t> activity_tick{0};
std::atomic<int> home_seconds{60}, power_seconds{600};
bool resume_drawer = false;
uint32_t shift_tick = 0;

using ui::panel;
using ui::text;
using ui::icon;
using ui::button;
using ui::icon_button;

void set_analog(bool enabled)
{
    analog = enabled;
    if (!lockscreen) return;
    lv_obj_set_flag(dial, LV_OBJ_FLAG_HIDDEN, !analog);
    lv_obj_set_flag(digital, LV_OBJ_FLAG_HIDDEN, analog);
    lv_obj_set_flag(date_label, LV_OBJ_FLAG_HIDDEN, analog);
    lv_obj_set_flag(lock_status_row, LV_OBJ_FLAG_HIDDEN, analog);
    last_second = UINT32_MAX;
    lock_snapshot_dirty = true;
}

constexpr int clock_height = 132, controls_height = 466;
constexpr lv_opa_t backdrop_opacity = 85;

int surface_height(const lv_obj_t* surface) { return surface == controls ? controls_height : clock_height; }
bool controls_sliding() { return controls_motion && !lv_obj_has_flag(controls_motion, LV_OBJ_FLAG_HIDDEN); }
int surface_y(const lv_obj_t* surface)
{
    return surface == controls && controls_sliding() ? controls_sheet_y : lv_obj_get_style_y(surface, LV_PART_MAIN);
}

// Applies a change whose pixels the caller repaints itself. Layout work that was
// already pending is flushed first so that it still invalidates normally.
template<typename Change>
void without_invalidation(Change change)
{
    auto* display = lv_obj_get_display(overlay);
    lv_obj_update_layout(overlay);
    lv_display_enable_invalidation(display, false);
    change();
    lv_obj_update_layout(overlay);
    lv_display_enable_invalidation(display, true);
}

// Bounds of what a child of the control center paints. A transparent row only
// paints its own children.
bool painted_bounds(lv_obj_t* object, lv_area_t& bounds)
{
    if (lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) return false;
    auto extended = [](lv_obj_t* target) {
        lv_area_t area;
        lv_obj_get_coords(target, &area);
        const auto extra = lv_obj_get_ext_draw_size(target);
        return lv_area_t{area.x1 - extra, area.y1 - extra, area.x2 + extra, area.y2 + extra};
    };
    const uint32_t children = lv_obj_get_child_count(object);
    const bool transparent_row = children && lv_obj_check_type(object, &lv_obj_class) &&
        lv_obj_get_style_bg_opa(object, LV_PART_MAIN) == LV_OPA_TRANSP &&
        lv_obj_get_style_border_width(object, LV_PART_MAIN) == 0;
    if (!transparent_row) {
        bounds = extended(object);
        return true;
    }
    bool found = false;
    for (uint32_t index = 0; index < children; ++index) {
        auto* child = lv_obj_get_child(object, index);
        if (lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN)) continue;
        const auto area = extended(child);
        bounds = found ? lv_area_t{std::min(bounds.x1, area.x1), std::min(bounds.y1, area.y1),
                                   std::max(bounds.x2, area.x2), std::max(bounds.y2, area.y2)} : area;
        found = true;
    }
    return found;
}

// The sheet is black. Repaint the rows its edge crosses and the old and new
// positions of its visible widgets.
void invalidate_controls_move(int previous_y, int y, bool sliding)
{
    lv_area_t sheet;
    lv_obj_get_coords(sliding ? overlay : controls, &sheet);
    const int shift = y - previous_y;
    const int offset = sliding ? y : 0;
    const int bottom = sheet.y2 + offset;
    const lv_area_t edge{sheet.x1, bottom - std::max(shift, 0) + 1,
                         sheet.x2, bottom - std::min(shift, 0)};
    lv_obj_invalidate_area(overlay, &edge);
    if (sliding) {
        // A single continuous band avoids separate DMA windows for each slider.
        // The black margins outside these rows never change.
        const lv_area_t content{sheet.x1 + 16, sheet.y1 + std::min(previous_y, y) + 24,
                                sheet.x2 - 16, sheet.y1 + std::max(previous_y, y) + 429};
        lv_obj_invalidate_area(overlay, &content);
        return;
    }
    for (uint32_t index = 0; index < lv_obj_get_child_count(controls); ++index) {
        lv_area_t area;
        if (!painted_bounds(lv_obj_get_child(controls, index), area)) continue;
        area.y1 += offset - std::max(shift, 0);
        area.y2 += offset - std::min(shift, 0);
        lv_obj_invalidate_area(overlay, &area);
    }
}

// Seed the cache from the composed frame when the panel settles. After that,
// keep it synchronized using only the rows and columns each flush repaints.
void capture_control_center(lv_event_t* event)
{
    if (pull_dragging || overlay_closing || overlay_level != 2 ||
        !controls || lv_obj_has_flag(controls, LV_OBJ_FLAG_HIDDEN) || surface_y(controls) != 0 ||
        !lv_obj_has_flag(settings, LV_OBJ_FLAG_HIDDEN))
        return;
    auto* display = static_cast<lv_display_t*>(lv_event_get_target(event));
    if (lv_display_get_render_mode(display) == LV_DISPLAY_RENDER_MODE_PARTIAL ||
        (!controls_captured && !lv_display_flush_is_last(display))) return;
    const auto* frame = lv_display_get_buf_active(display);
    if (frame->header.cf != LV_COLOR_FORMAT_RGB565_SWAPPED) return;
    if (!controls_pixels) {
        controls_pixels = lv_draw_buf_create(lv_obj_get_width(controls), controls_height, LV_COLOR_FORMAT_RGB565_SWAPPED, 0);
        if (!controls_pixels) return;
    }
    const auto& target = controls_pixels->header;
    lv_area_t coords;
    lv_obj_get_coords(controls, &coords);
    if (coords.x1 < 0 || coords.y1 < 0 ||
        coords.x1 + target.w > frame->header.w || coords.y1 + target.h > frame->header.h) return;
    lv_area_t dirty = coords;
    if (controls_captured) {
        auto flushed = *static_cast<const lv_area_t*>(lv_event_get_param(event));
        lv_area_move(&flushed, -lv_display_get_offset_x(display), -lv_display_get_offset_y(display));
        if (!lv_area_intersect(&dirty, &flushed, &coords)) return;
    }
    const auto start = perf::now();
    lv_image_cache_drop(controls_pixels);
    for (int y = dirty.y1; y <= dirty.y2; ++y)
        std::memcpy(controls_pixels->data + (y - coords.y1) * target.stride + (dirty.x1 - coords.x1) * 2,
                    frame->data + y * frame->header.stride + dirty.x1 * 2, lv_area_get_width(&dirty) * 2);
    controls_captured = true;
    perf::sample(perf::snapshot_time, perf::now() - start);
}

// Draws the cached sheet; the panel carries the sheet's current position.
// The panel's opaque background lets LVGL skip the face beneath it.
void draw_sheet(lv_event_t* event)
{
    auto* surface = lv_event_get_current_target_obj(event);
    auto* pixels = surface == controls_motion ? controls_pixels : clock_pixels;
    if (!pixels || taking_clock_snapshot) return;
    auto* layer = lv_event_get_layer(event);
    lv_area_t box;
    lv_obj_get_coords(surface, &box);
#if LV_USE_OS == LV_OS_NONE && LV_DRAW_SW_DRAW_UNIT_CNT == 1
    if (layer->draw_buf && layer->color_format == LV_COLOR_FORMAT_RGB565_SWAPPED && layer->opa >= LV_OPA_MAX) {
        const auto clip = layer->_clip_area;
        const auto* src = pixels->data + (clip.y1 - box.y1) * pixels->header.stride +
                          2 * (clip.x1 - box.x1);
        auto* dst = static_cast<uint8_t*>(lv_draw_buf_goto_xy(layer->draw_buf, clip.x1 - layer->buf_area.x1,
                                                               clip.y1 - layer->buf_area.y1));
        const int bytes = lv_area_get_width(&clip) * 2;
        for (int y = clip.y1; y <= clip.y2; ++y) {
            std::memcpy(dst, src, bytes);
            dst += layer->draw_buf->header.stride;
            src += pixels->header.stride;
        }
        layer->_clip_area = {0, 0, -1, -1};
        return;
    }
#endif
    lv_draw_image_dsc_t image;
    lv_draw_image_dsc_init(&image);
    image.src = pixels;
    lv_draw_image(layer, &image, &box);
    layer->_clip_area = {0, 0, -1, -1};
}

void start_controls_slide()
{
    if (controls_sliding() || !controls_captured) return;
    const int y = surface_y(controls);
    // The cached pixels match what is already on screen, so showing the panel
    // repaints nothing; each later step asks for its own band.
    without_invalidation([&] {
        lv_obj_add_flag(controls, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(controls_motion, 0, y);
        lv_obj_remove_flag(controls_motion, LV_OBJ_FLAG_HIDDEN);
    });
    controls_sheet_y = y;
}

// Ends the cached slide. `restore` brings the live widgets back at their
// settled spot; otherwise the last visible rows are invalidated so the face
// behind them reappears.
void stop_controls_slide(bool restore)
{
    if (!controls_sliding()) return;
    lv_area_t dirty;
    lv_obj_get_coords(controls_motion, &dirty);
    without_invalidation([&] {
        lv_obj_add_flag(controls_motion, LV_OBJ_FLAG_HIDDEN);
        if (restore) {
            lv_obj_set_y(controls, 0);
            lv_obj_remove_flag(controls, LV_OBJ_FLAG_HIDDEN);
        }
    });
    if (restore) lv_obj_invalidate(controls);
    else lv_obj_invalidate_area(overlay, &dirty);
}

// Moves a pull-down sheet. LVGL would repaint the whole control center for every
// step. It is opaque black, so a step changes only its content and the rows that
// its lower edge crossed.
void move_surface(lv_obj_t* surface, int y)
{
    const int previous_y = surface_y(surface);
    if (previous_y == y) return;
    if (surface == controls && controls_sliding()) {
        without_invalidation([&] { lv_obj_set_y(controls_motion, y); });
        invalidate_controls_move(previous_y, y, true);
        controls_sheet_y = y;
        return;
    }
    if (surface == clock_panel && !lv_obj_has_flag(overlay, LV_OBJ_FLAG_HIDDEN) &&
        !lv_obj_has_flag(surface, LV_OBJ_FLAG_HIDDEN)) {
        without_invalidation([&] { lv_obj_set_y(surface, y); });
        lv_area_t area;
        lv_obj_get_coords(surface, &area);
        area.y2 += std::max(0, previous_y - y);
        lv_obj_invalidate_area(overlay, &area);
        return;
    }
    if (surface != controls || lv_obj_has_flag(surface, LV_OBJ_FLAG_HIDDEN) ||
        lv_obj_has_flag(overlay, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_set_y(surface, y);
        lv_obj_update_layout(surface);
        return;
    }
    without_invalidation([&] { lv_obj_set_y(surface, y); });
    invalidate_controls_move(previous_y, y, false);
}

// The face stays still during a pull. Reuse the unlock snapshot beneath the
// moving sheets, including when dimming, so LVGL skips the live dial and labels.
void draw_overlay_face(lv_event_t* event)
{
    if (!overlay_face_cached) return;
    lv_draw_image_dsc_t image;
    lv_draw_image_dsc_init(&image);
    image.src = unlock_lock_pixels;
    image.opa = backdrop_dimmed ? LV_OPA_COVER - backdrop_opacity : LV_OPA_COVER;
    lv_area_t bounds;
    lv_obj_get_coords(overlay, &bounds);
    lv_draw_image(lv_event_get_layer(event), &image, &bounds);
}

void set_overlay_face(bool cached)
{
    if (overlay_face_cached == cached) return;
    overlay_face_cached = cached;
    const lv_opa_t live_opacity = backdrop_dimmed ? backdrop_opacity : lv_opa_t(LV_OPA_TRANSP);
    lv_obj_set_style_bg_opa(overlay, cached ? lv_opa_t(LV_OPA_COVER) : live_opacity, 0);
}

// A settled control center covers the backdrop already.
void set_backdrop(bool dimmed)
{
    if (backdrop_dimmed == dimmed) return;
    backdrop_dimmed = dimmed;
    const auto refresh = [&] {
        if (overlay_face_cached) lv_obj_invalidate(overlay);
        else lv_obj_set_style_bg_opa(overlay, dimmed ? backdrop_opacity : lv_opa_t(LV_OPA_TRANSP), 0);
    };
    if (!lv_obj_has_flag(controls, LV_OBJ_FLAG_HIDDEN) && surface_y(controls) == 0)
        without_invalidation(refresh);
    else
        refresh();
}

void hide_overlay()
{
    // A hidden overlay ignores invalidation, so clear what it still shows first.
    set_backdrop(false);
    for (auto* surface : {clock_panel, controls}) move_surface(surface, -surface_height(surface));
    without_invalidation([] {
        lv_obj_add_flag(overlay, LV_OBJ_FLAG_HIDDEN);
        set_overlay_face(false);
    });
}

// Makes `surface` the sheet being pulled. A sheet that was not showing starts
// above the screen edge, so bringing it in repaints nothing.
void present_surface(lv_obj_t* surface)
{
    // Let the second sheet cover the clock progressively, including reversals.
    if (surface == clock_panel) {
        stop_controls_slide(false);
        lv_obj_add_flag(controls, LV_OBJ_FLAG_HIDDEN);
    } else if (overlay_level != 1) {
        lv_obj_add_flag(clock_panel, LV_OBJ_FLAG_HIDDEN);
    }
    const bool sliding = surface == controls && controls_sliding();
    const bool overlay_hidden = lv_obj_has_flag(overlay, LV_OBJ_FLAG_HIDDEN);
    if (!sliding && (overlay_hidden || lv_obj_has_flag(surface, LV_OBJ_FLAG_HIDDEN))) {
        lv_obj_set_y(surface, -surface_height(surface));
        lv_obj_update_layout(surface);
        lv_obj_remove_flag(surface, LV_OBJ_FLAG_HIDDEN);
    }
    if (overlay_hidden) {
        controls_captured = false;
        const bool can_reuse_face = locked && lockscreen && unlock_lock_pixels && !lock_snapshot_dirty &&
            rendered_progress == 0 && page == Page::None && lv_obj_get_child(lv_screen_active(), -1) == lockscreen;
        without_invalidation([&] {
            set_overlay_face(can_reuse_face);
            lv_obj_remove_flag(overlay, LV_OBJ_FLAG_HIDDEN);
        });
    }
    lv_obj_move_foreground(overlay);
}

void overlay_position(void* object, int32_t value)
{
    move_surface(static_cast<lv_obj_t*>(object), value);
}

// The backdrop changes once a sheet has stopped, so that its full-screen repaint
// never lands between two frames of the motion.
void overlay_settled(lv_anim_t*)
{
    overlay_closing = false;
    if (overlay_level == 0) {
        // Retire the cached slide first so its last visible rows repaint the
        // face, and fold the hand catch-up into that same repaint instead of
        // paying for a second large frame a tick later.
        stop_controls_slide(false);
        hide_overlay();
        update_time();
        return;
    }
    if (overlay_level == 1) {
        // An abandoned second pull retreats and leaves the time card showing.
        stop_controls_slide(false);
        lv_obj_add_flag(controls, LV_OBJ_FLAG_HIDDEN);
        move_surface(clock_panel, 0);
        lv_obj_remove_flag(clock_panel, LV_OBJ_FLAG_HIDDEN);
    }
    if (overlay_level == 2) {
        lv_obj_add_flag(clock_panel, LV_OBJ_FLAG_HIDDEN);
        stop_controls_slide(true);
    }
    set_backdrop(overlay_level == 1);
    prepare_pending = overlay_level == 1;
}

void animate_surface(lv_obj_t* surface, int target_y, int duration)
{
    lv_anim_delete(clock_panel, overlay_position);
    lv_anim_delete(controls, overlay_position);
    lv_anim_t animation;
    lv_anim_init(&animation);
    lv_anim_set_var(&animation, surface);
    lv_anim_set_values(&animation, surface_y(surface), target_y);
    lv_anim_set_duration(&animation, duration);
    lv_anim_set_exec_cb(&animation, overlay_position);
    lv_anim_set_path_cb(&animation, lv_anim_path_custom_bezier3);
    lv_anim_set_bezier3_param(&animation, 220, 625, 330, 1024);
    lv_anim_set_completed_cb(&animation, overlay_settled);
    lv_anim_start(&animation);
}

void show_overlay(int level)
{
    const int previous = overlay_level;
    if (level == 0 && previous == 0) {
        stop_controls_slide(false);
        lv_anim_delete(clock_panel, overlay_position);
        lv_anim_delete(controls, overlay_position);
        hide_overlay();
        return;
    }
    overlay_level = level;
    last_second = UINT32_MAX;
    auto* surface = (level == 2 || previous == 2) ? controls : clock_panel;
    present_surface(surface);
    if (surface == controls) start_controls_slide();
    overlay_closing = level == 0;
    if (overlay_closing && overlay_face_cached) set_backdrop(false);
    if (level == 1) clock_shown_at = lv_tick_get();
    animate_surface(surface, level ? 0 : -surface_height(surface), 200);
    if (level) update_time();
    if (GetHAL().lvTouchpad) lv_indev_reset(GetHAL().lvTouchpad, nullptr);
}

void destroy_snapshot(lv_draw_buf_t*& pixels)
{
    if (!pixels) return;
    lv_image_cache_drop(pixels);
    lv_draw_buf_destroy(pixels);
    pixels = nullptr;
}

void refresh_snapshot(lv_obj_t* root, lv_draw_buf_t*& pixels)
{
    const auto start = perf::now();
    const bool hidden = lv_obj_has_flag(root, LV_OBJ_FLAG_HIDDEN);
    auto* display = lv_obj_get_display(root);
    if (hidden) {
        lv_obj_update_layout(root);
        lv_display_enable_invalidation(display, false);
        lv_obj_remove_flag(root, LV_OBJ_FLAG_HIDDEN);
    }
    if (pixels) {
        lv_image_cache_drop(pixels);
        if (lv_snapshot_take_to_draw_buf(root, LV_COLOR_FORMAT_RGB565_SWAPPED, pixels) != LV_RESULT_OK)
            destroy_snapshot(pixels);
    }
    if (!pixels) pixels = lv_snapshot_take(root, LV_COLOR_FORMAT_RGB565_SWAPPED);
    if (hidden) {
        lv_obj_add_flag(root, LV_OBJ_FLAG_HIDDEN);
        lv_display_enable_invalidation(display, true);
    }
    perf::sample(perf::snapshot_time, perf::now() - start);
}

int wipe_edge(int revealed_pixels) { return wipe_height - revealed_pixels; }

void draw_unlock_wipe(lv_event_t* event)
{
    auto* layer = lv_event_get_layer(event);
    const lv_area_t original = layer->_clip_area;
    const int edge = wipe_edge(rendered_progress);
    lv_draw_image_dsc_t image;
    lv_draw_image_dsc_init(&image);

    auto draw_slice = [&](lv_draw_buf_t* pixels, int x, int top, int bottom) {
        top = std::max<int>(top, original.y1);
        bottom = std::min<int>(bottom, original.y2);
        if (top > bottom) return;
        layer->_clip_area = {original.x1, top, original.x2, bottom};
        lv_area_t bounds{x, 0, x + pixels->header.w - 1, pixels->header.h - 1};
        image.src = pixels;
        lv_draw_image(layer, &image, &bounds);
    };
    draw_slice(unlock_lock_pixels, lv_obj_get_x(lockscreen), 0, edge - 1);
    draw_slice(unlock_drawer_pixels, lv_obj_get_x(drawer), edge, wipe_height - 1);
    layer->_clip_area = original;

    // Keep motion visible even as the boundary passes over empty black rows.
    lv_draw_rect_dsc_t line;
    lv_draw_rect_dsc_init(&line);
    line.bg_color = lv_color_hex(0x516a86);
    lv_area_t boundary{0, edge, lv_obj_get_width(unlock_wipe) - 1, edge};
    lv_draw_rect(layer, &line, &boundary);
}

// Copy each composited dirty area of the bare watch face into its snapshot.
void capture_visible_face(lv_event_t* event)
{
    if (!lock_snapshot_dirty || !unlock_lock_pixels || !locked || settling || was_pressed ||
        !lockscreen || rendered_progress != 0 || page != Page::None || overlay_level || overlay_closing)
        return;
    auto* display = static_cast<lv_display_t*>(lv_event_get_target(event));
    if (lv_display_get_render_mode(display) == LV_DISPLAY_RENDER_MODE_PARTIAL ||
        lv_obj_get_child(lv_screen_active(), -1) != lockscreen ||
        !lv_obj_has_flag(overlay, LV_OBJ_FLAG_HIDDEN) || !lv_obj_has_flag(settings, LV_OBJ_FLAG_HIDDEN))
        return;
    const auto* frame = lv_display_get_buf_active(display);
    const auto& target = unlock_lock_pixels->header;
    if (frame->header.cf != LV_COLOR_FORMAT_RGB565_SWAPPED || target.cf != LV_COLOR_FORMAT_RGB565_SWAPPED ||
        target.w != ui::screen_diameter || target.h != ui::screen_diameter) return;
    lv_area_t coords, dirty;
    lv_obj_get_coords(lockscreen, &coords);
    auto flushed = *static_cast<const lv_area_t*>(lv_event_get_param(event));
    lv_area_move(&flushed, -lv_display_get_offset_x(display), -lv_display_get_offset_y(display));
    if (lv_display_flush_is_last(display)) lock_snapshot_dirty = false;
    if (!lv_area_intersect(&dirty, &flushed, &coords)) return;
    const auto start = perf::now();
    lv_image_cache_drop(unlock_lock_pixels);
    for (int y = dirty.y1; y <= dirty.y2; ++y)
        std::memcpy(unlock_lock_pixels->data + (y - coords.y1) * target.stride + (dirty.x1 - coords.x1) * 2,
                    frame->data + y * frame->header.stride + dirty.x1 * 2, lv_area_get_width(&dirty) * 2);
    perf::sample(perf::snapshot_time, perf::now() - start);
}

void unlock_frame(void*, int32_t value)
{
    unlock_progress = value;
    if (!lockscreen || !drawer) return;
    if (rendered_progress == value) return;
    const int previous = rendered_progress;
    rendered_progress = value;
    auto* screen = lv_screen_active();
    auto* display = lv_obj_get_display(screen);
    const bool intermediate = value > 0 && value < wipe_height;
    const bool cached = unlock_lock_pixels && unlock_drawer_pixels;
    const bool band_only = previous >= 0 && cached &&
        (unlock_wipe || intermediate) &&
        ((previous != 0 && value != 0) || !lock_snapshot_dirty) &&
        ((previous != wipe_height && value != wipe_height) || !drawer_snapshot_dirty);

    // Switching between a page and its identical cached pixels changes only the
    // swept rows. Flush pending layout here so a later pass cannot invalidate
    // the whole new surface. Leave existing dirty regions in LVGL's queue.
    const bool switching = intermediate != (unlock_wipe != nullptr);
    if (band_only && switching) lv_display_enable_invalidation(display, false);
    if (intermediate && cached) {
        if (!unlock_wipe) {
            unlock_wipe = panel(screen, 0, 0, lv_display_get_horizontal_resolution(display), wipe_height, 0);
            lv_obj_add_event_cb(unlock_wipe, draw_unlock_wipe, LV_EVENT_DRAW_MAIN, nullptr);
        }
    } else {
        if (unlock_wipe) {
            lv_obj_delete(unlock_wipe);
            unlock_wipe = nullptr;
        }
        lv_obj_set_flag(drawer, LV_OBJ_FLAG_HIDDEN, value == 0);
        lv_obj_set_flag(lockscreen, LV_OBJ_FLAG_HIDDEN, value == wipe_height);
        // A cache allocation failure still leaves a slide transition.
        lv_obj_set_y(lockscreen, intermediate ? wipe_edge(value) - wipe_height : 0);
    }
    if (band_only && switching) {
        lv_obj_update_layout(screen);
        lv_display_enable_invalidation(display, true);
    }
    if (band_only) {
        const int from = wipe_edge(previous);
        const int to = wipe_edge(value);
        const lv_area_t band{0, std::min(from, to), lv_display_get_horizontal_resolution(display) - 1,
                             std::min(wipe_height - 1, std::max(from, to))};
        lv_obj_invalidate_area(screen, &band);
    }
}

void unlock_finished(lv_anim_t*)
{
    settling = false;
    locked = unlock_progress == 0;
    if (lockscreen) lv_obj_set_flag(lockscreen, LV_OBJ_FLAG_HIDDEN, !locked);
}

void settle_unlock(bool complete)
{
    settling = true;
    lv_anim_t animation;
    lv_anim_init(&animation);
    lv_anim_set_var(&animation, &unlock_progress);
    const int target = complete ? wipe_height : 0;
    const int remaining = std::abs(target - unlock_progress);
    lv_anim_set_values(&animation, unlock_progress, target);
    const int duration = complete && unlock_motion.velocity > 0
        ? std::clamp(static_cast<int>(remaining / unlock_motion.velocity), std::min(2 * remaining, 180), 280)
        : std::clamp(2 * remaining, 100, 280);
    lv_anim_set_duration(&animation, duration);
    lv_anim_set_exec_cb(&animation, unlock_frame);
    lv_anim_set_path_cb(&animation, lv_anim_path_linear);
    lv_anim_set_completed_cb(&animation, unlock_finished);
    lv_anim_start(&animation);
}

void refresh_wifi_button(bool enabled)
{
    const auto fg = lv_color_hex(enabled ? round_ui::blue : round_ui::muted);
    if (!lv_color_eq(lv_obj_get_style_image_recolor(wifi_icon, LV_PART_MAIN), fg))
        lv_obj_set_style_image_recolor(wifi_icon, fg, 0);
    lv_obj_set_state(wifi_indicator, LV_STATE_CHECKED, enabled);
}

// Refreshes the time/battery card shown by the pull-down overlays: `clock` selects the
// small time-card widgets (level 1) vs. the control-center widgets (level 2).
void refresh_overlay_card(bool clock)
{
    std::time_t now = std::time(nullptr);
    std::tm tm = {};
    localtime_r(&now, &tm);
    const auto power = GetHAL().getBatteryStatus();
    auto* battery_icon = clock ? clock_battery_icon : control_battery_icon;
    ui::battery_level(battery_icon, power.percent, clock ? 0xc3ddff : 0xffffff);
    ui::battery_external_power(battery_icon, power.external_power);
    ui::set_text_fmt(clock ? clock_time : control_time, "%02d:%02d", tm.tm_hour, tm.tm_min);
    ui::set_text_fmt(clock ? clock_battery : control_battery, "%d%%", power.percent);
    if (clock) {
        static int last_minute = -1, last_power = -1;
        const int minute = tm.tm_hour * 60 + tm.tm_min;
        const int charge = power.percent + (power.external_power ? 256 : 0);
        if (!clock_pixels || minute != last_minute || charge != last_power) {
            last_minute = minute;
            last_power = charge;
            taking_clock_snapshot = true;
            refresh_snapshot(clock_content, clock_pixels);
            taking_clock_snapshot = false;
        }
    }
}

// Build the second sheet while the first is stationary. A failed allocation
// leaves the existing live-widget path available, including on a rapid repull.
void prepare_controls()
{
    refresh_overlay_card(false);
    refresh_wifi_button(GetHAL().isWifiEnabled());
    if (!pending_brightness) {
        int value = GetHAL().getBackLightBrightness();
        lv_slider_set_value(brightness, value, LV_ANIM_OFF);
        ui::set_text_fmt(brightness_value, "%d", value);
    }
    if (!pending_volume) {
        int value = GetHAL().getSpeakerVolume();
        lv_slider_set_value(volume, value, LV_ANIM_OFF);
        ui::set_text_fmt(volume_value, "%d", value);
    }
    refresh_snapshot(controls, controls_pixels);
    controls_captured = controls_pixels != nullptr;
}

// Arms live finger-tracking for the pull-down overlays, mirroring unlock_dragging but for
// the opposite (downward-open / upward-close) gesture. `opening` picks which direction;
// `pull_surface`/`pull_height` are fixed for the rest of this press so the move-phase and
// release-time settle just read them back.
void arm_pull_drag(bool opening)
{
    pull_dragging = true;
    pull_closing = !opening;
    const int target_level = opening ? std::min(2, overlay_level + 1) : 0;
    pull_surface = (target_level == 2 || overlay_level == 2) ? controls : clock_panel;
    pull_height = surface_height(pull_surface);
    lv_anim_delete(clock_panel, overlay_position);
    lv_anim_delete(controls, overlay_position);
    if (opening) {
        present_surface(pull_surface);
        refresh_overlay_card(target_level == 1);
        if (pull_surface == controls) {
            refresh_wifi_button(GetHAL().isWifiEnabled());
            start_controls_slide();
        }
    } else if (pull_surface == controls) {
        // Closing slides the cached pixels; a sheet that was never captured
        // simply keeps the live-render path.
        start_controls_slide();
    } else {
        stop_controls_slide(false);
        lv_obj_add_flag(controls, LV_OBJ_FLAG_HIDDEN);
        // Restore the face as the time card starts sliding out, while its
        // covered rows can still be painted from the same cached image.
        if (overlay_face_cached) set_backdrop(false);
    }
    pull_origin = surface_y(pull_surface);
}

// Finishes a pull-down drag: continues from wherever the finger left the surface, with a
// short duration shaped by drag distance and release velocity (same formula as settle_unlock).
void settle_pull(int target_level)
{
    // The dragged sheet either is the one shown at `target_level` or retreats.
    const bool shown = target_level == (pull_surface == controls ? 2 : 1);
    present_surface(pull_surface);
    const int current_y = surface_y(pull_surface);
    const int target_y = shown ? 0 : -pull_height;
    const int remaining = std::abs(target_y - current_y);
    const float speed = (target_y - current_y) * pull_motion.velocity < 0 ? std::abs(pull_motion.velocity) : 0.f;
    const int duration = std::clamp(int(remaining * 1.6f / std::max(speed, 0.5f)),
                                    std::min(125, 60 + remaining), std::min(210, 105 + remaining));
    last_second = UINT32_MAX;
    // Only a real "was showing, now hiding" transition should block new touches/snapshots
    // while it finishes; reverting an aborted open-drag back to 0 shouldn't.
    overlay_closing = target_level == 0 && overlay_level != 0;
    if (target_level == 1) clock_shown_at = lv_tick_get();
    overlay_level = target_level;
    animate_surface(pull_surface, target_y, duration);
    if (target_level) update_time();
}

// The analog face is drawn dimmed on black to limit AMOLED power draw and wear.
// Scaling each color gives the pixels of a translucent layer over black without
// rendering the whole dial off-screen for every hand movement.
constexpr uint32_t dial_opacity = 90;
constexpr uint32_t dial_color(uint32_t color)
{
    return ((color >> 16 & 0xff) * dial_opacity / 100) << 16 |
           ((color >> 8 & 0xff) * dial_opacity / 100) << 8 |
           (color & 0xff) * dial_opacity / 100;
}
constexpr uint32_t dial_battery_color = dial_color(0x617184);

// LVGL sizes a line from its local origin to its furthest point. Anchor each
// line at its own bounds so moving a hand only invalidates its old and new area.
void position_dial_line(lv_obj_t* line, std::array<lv_point_precise_t, 2>& points,
                        lv_point_precise_t start, lv_point_precise_t end)
{
    const auto x = std::min(start.x, end.x);
    const auto y = std::min(start.y, end.y);
    // Include the endpoint in the line's bounds, including horizontal and
    // vertical lines, whose content height or width would otherwise be zero.
    lv_obj_set_size(line, std::max(start.x, end.x) - x + 1, std::max(start.y, end.y) - y + 1);
    lv_obj_set_pos(line, x, y);
    points = {{{start.x - x, start.y - y}, {end.x - x, end.y - y}}};
    lv_line_set_points(line, points.data(), points.size());
}

void create_dial()
{
    dial = panel(lock_content, 0, 0, 466, 466);
    // Only the 4 cardinal hours are drawn, to keep the static luminous area small on AMOLED.
    for (int hour : {12, 3, 6, 9}) {
        const double angle = hour * 3.141592653589793 / 6;
        text(dial, std::to_string(hour).c_str(),
             209 + std::lround(166 * std::sin(angle)),
             211 - std::lround(166 * std::cos(angle)), 48, &toolbox_misans_36, dial_color(0x8e9cad));
    }
    for (int tick = 0; tick < 60; ++tick) {
        const double angle = tick * 3.141592653589793 / 30;
        const bool hour_mark = tick % 5 == 0;
        const int inner = hour_mark ? 193 : 205;
        const lv_point_precise_t start{
            static_cast<lv_value_precise_t>(233 + 214 * std::sin(angle)),
            static_cast<lv_value_precise_t>(233 - 214 * std::cos(angle))};
        const lv_point_precise_t end{
            static_cast<lv_value_precise_t>(233 + inner * std::sin(angle)),
            static_cast<lv_value_precise_t>(233 - inner * std::cos(angle))};
        auto* line = lv_line_create(dial);
        position_dial_line(line, tick_points[tick], start, end);
        // Minute ticks stay low luminance to reduce static emissive stress; hour ticks a bit brighter.
        lv_obj_set_style_line_color(line, lv_color_hex(dial_color(hour_mark ? 0x566477 : 0x293441)), 0);
        lv_obj_set_style_line_width(line, hour_mark ? 3 : 2, 0);
        lv_obj_set_style_line_rounded(line, true, 0);
    }
    // A brighter accent marker layered on the 12 o'clock tick.
    auto* accent_tick = lv_line_create(dial);
    position_dial_line(accent_tick, tick_points[0], {233, 19}, {233, 40});
    lv_obj_set_style_line_color(accent_tick, lv_color_hex(dial_color(0x8fb7df)), 0);
    lv_obj_set_style_line_width(accent_tick, 3, 0);
    lv_obj_set_style_line_rounded(accent_tick, true, 0);
    // The weekday is Chinese text, so it needs a font with CJK glyphs.
    dial_day = text(dial, "", 153, 107, 160, &toolbox_misans_20, dial_color(0x738499));
    dial_date = text(dial, "", 153, 136, 160, &toolbox_misans_32, dial_color(0xa6b7c7));
    // Low-luminance battery glyph instead of a large static circular progress meter.
    dial_battery_icon = ui::battery(dial, dial_battery_color, 0x91dcb5);
    lv_obj_set_pos(dial_battery_icon, 174, 312);
    dial_battery = text(dial, "", 222, 316, 60, &toolbox_misans_20, dial_color(0x8a9bac));
    const uint32_t hand_colors[] = {dial_color(0xdce7f0), dial_color(0xc3d2e0), dial_color(0x8ebfef)};
    for (int index = 0; index < 3; ++index) {
        hands[index] = lv_line_create(dial);
        lv_obj_set_style_line_color(hands[index], lv_color_hex(hand_colors[index]), 0);
        lv_obj_set_style_line_width(hands[index], index == 0 ? 12 : index == 1 ? 8 : 2, 0);
        lv_obj_set_style_line_rounded(hands[index], true, 0);
    }
    panel(dial, 223, 223, 20, 20, dial_color(0xdce7f0), 10);
    panel(dial, 227, 227, 12, 12, dial_color(0x182735), 6);
    panel(dial, 230, 230, 6, 6, dial_color(0x8ebfef), 3);
}

void update_time()
{
    if (overlay_level) refresh_overlay_card(overlay_level == 1);
    // Hand and time-label updates repaint large regions of the watch face, so
    // they wait until the pull-down overlays are done: the face is dimmed or
    // covered while a sheet is showing, moving or settling. The closing
    // animation refreshes the live hands as the face reappears.
    if (!lockscreen || !locked || settling || was_pressed || page != Page::None ||
        overlay_level || overlay_closing || pull_dragging) return;
    std::time_t now = std::time(nullptr);
    std::tm tm = {};
    localtime_r(&now, &tm);
    const auto power = GetHAL().getBatteryStatus();
    const int battery = power.percent;
    auto redraw_if_changed = [](bool changed) { lock_snapshot_dirty |= changed; };
    const char* weekdays[] = {"日", "一", "二", "三", "四", "五", "六"};
    if (!analog) {
        ui::battery_level(lock_battery, battery, 0xb9c7db);
        redraw_if_changed(ui::battery_external_power(lock_battery, power.external_power));
        redraw_if_changed(ui::set_text_fmt(digital, "%02d:%02d", tm.tm_hour, tm.tm_min));
        redraw_if_changed(ui::set_text_fmt(date_label, "%d月%d日 · 星期%s", tm.tm_mon + 1, tm.tm_mday, weekdays[tm.tm_wday]));
        redraw_if_changed(ui::set_text_fmt(status, "%d%%", battery));
        const auto opa = GetHAL().getWifiStatus().connected ? LV_OPA_COVER : LV_OPA_30;
        if (lv_obj_get_style_opa(lock_wifi, LV_PART_MAIN) != opa) {
            lv_obj_set_style_opa(lock_wifi, opa, 0);
            lock_snapshot_dirty = true;
        }
        return;
    }
    redraw_if_changed(ui::set_text_fmt(dial_day, "周%s", weekdays[tm.tm_wday]));
    redraw_if_changed(ui::set_text_fmt(dial_date, "%d", tm.tm_mday));
    if (dial_battery_percent != battery) {
        dial_battery_percent = battery;
        ui::battery_level(dial_battery_icon, battery, dial_battery_color);
        lock_snapshot_dirty = true;
    }
    redraw_if_changed(ui::battery_external_power(dial_battery_icon, power.external_power));
    redraw_if_changed(ui::set_text_fmt(dial_battery, "%d%%", battery));
    const int steps[] = {(tm.tm_hour % 12) * 60 + tm.tm_min, tm.tm_min * 60 + tm.tm_sec, tm.tm_sec};
    const double degrees_per_step[] = {.5, .1, 6};
    const int lengths[] = {102, 148, 187};
    for (int i = 0; i < 3; ++i) {
        if (hand_steps[i] == steps[i]) continue;
        hand_steps[i] = steps[i];
        const double angle = steps[i] * degrees_per_step[i] * 3.141592653589793 / 180;
        const int tail = i == 2 ? 30 : 13;
        position_dial_line(hands[i], hand_points[i],
            {static_cast<lv_value_precise_t>(233 - tail * std::sin(angle)),
             static_cast<lv_value_precise_t>(233 + tail * std::cos(angle))},
            {static_cast<lv_value_precise_t>(233 + lengths[i] * std::sin(angle)),
             static_cast<lv_value_precise_t>(233 - lengths[i] * std::cos(angle))});
        lock_snapshot_dirty = true;
    }
}

void tick(lv_timer_t*)
{
    if (lockscreen && locked && !settling && !was_pressed && !overlay_level && !overlay_closing &&
        lv_obj_has_flag(overlay, LV_OBJ_FLAG_HIDDEN) && lv_tick_elaps(shift_tick) >= 300000) {
        shift_tick = lv_tick_get();
        lock_snapshot_dirty = true;
        lv_obj_set_style_translate_x(lock_content, static_cast<int>(lv_rand(0, 8)) - 4, 0);
        lv_obj_set_style_translate_y(lock_content, static_cast<int>(lv_rand(0, 8)) - 4, 0);
    }
    if (overlay_level == 1 && !was_pressed && lv_tick_elaps(clock_shown_at) >= 1500) show_overlay(0);
    // Keep snapshot work out of the final frame and out of an immediate repull.
    if (prepare_pending && overlay_level == 1 && !was_pressed && !controls_sliding() &&
        lv_tick_elaps(clock_shown_at) >= 245) {
        prepare_pending = false;
        prepare_controls();
    }
    if (pending_brightness && runtime().post({CommandType::Brightness, desired_brightness, save_brightness})) {
        pending_brightness = save_brightness = false;
    }
    if (pending_volume && runtime().post({CommandType::Volume, desired_volume, save_volume})) {
        pending_volume = save_volume = false;
    }
    if (pending_ble && runtime().post({CommandType::Ble, desired_ble, true})) pending_ble = false;
    if (pending_provision && runtime().post({CommandType::Provision, desired_provision, true})) pending_provision = false;
    if (pending_face && runtime().post({CommandType::Face, analog, true})) pending_face = false;
    if (pending_wifi && runtime().post({CommandType::Wifi, desired_wifi, true})) pending_wifi = false;
    if (drawer_snapshot_dirty && locked && !was_pressed && !settling && page == Page::None && overlay_level < 2) {
        refresh_snapshot(drawer, unlock_drawer_pixels);
        drawer_snapshot_dirty = false;
    }
    auto second = lv_tick_get() / 1000;
    if (second == last_second) return;
    last_second = second;
    update_time();
    if (lockscreen && locked && !settling && !was_pressed && page == Page::None &&
        overlay_level < 2 && lock_snapshot_dirty && !unlock_lock_pixels) {
        refresh_snapshot(lockscreen, unlock_lock_pixels);
        lock_snapshot_dirty = false;
    }
    if (ble_status) {
        const auto error = ble_error();
        ui::set_text(ble_status, error == ESP_ERR_NO_MEM ? "内部内存不足" : error != ESP_OK ? "BLE 开启失败" :
                     ble_enabled() ? "BLE 已开启" : "BLE 已关闭");
    }
    auto network = GetHAL().getWifiStatus();
    if (network.configMode && !provisioning_visible) {
        show_overlay(0);
        shell_open_settings();
        render_page(Page::Ap);
    }
    provisioning_visible = network.configMode;
    if (page == Page::Wifi || page == Page::Ap) {
        if (page == Page::Ap && !network.configMode) render_page(Page::Wifi);
        if (page == Page::Ap) {
            ui::set_text(network_name, network.apSsid.c_str());
            ui::set_text(network_text, network.apUrl.c_str());
        } else {
            const char* state = network.connected ? "已连接" : network.mode == Hal::WifiMode::Error ? "连接失败" : network.enabled ? "正在连接" : "Wi-Fi 已关闭";
            ui::set_text(network_name, network.ssid.empty() ? "未连接" : network.ssid.c_str());
            ui::set_text(network_text, network.connected ? network.ipAddress.c_str() : "开启后连接已保存网络");
            ui::set_text(lv_obj_get_child(lv_obj_get_parent(wifi_switch), 1), state);
            lv_obj_set_state(wifi_switch, LV_STATE_CHECKED, network.enabled);
        }
    }
    if (overlay_level != 2) return;
    refresh_wifi_button(network.enabled);
    if (lv_indev_get_state(GetHAL().lvTouchpad) == LV_INDEV_STATE_RELEASED) {
        if (!pending_brightness) {
            const int value = GetHAL().getBackLightBrightness();
            if (lv_slider_get_value(brightness) != value) lv_slider_set_value(brightness, value, LV_ANIM_OFF);
            ui::set_text_fmt(brightness_value, "%d", value);
        }
        if (!pending_volume) {
            const int value = GetHAL().getSpeakerVolume();
            if (lv_slider_get_value(volume) != value) lv_slider_set_value(volume, value, LV_ANIM_OFF);
            ui::set_text_fmt(volume_value, "%d", value);
        }
    }
}

void slider_event(lv_event_t* event)
{
    auto* slider = static_cast<lv_obj_t*>(lv_event_get_target(event));
    bool save = lv_event_get_code(event) == LV_EVENT_RELEASED;
    if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED && !save) return;
    lv_label_set_text_fmt(static_cast<lv_obj_t*>(lv_event_get_user_data(event)), "%d", static_cast<int>(lv_slider_get_value(slider)));
    if (lv_obj_get_user_data(slider)) {
        desired_brightness = lv_slider_get_value(slider);
        pending_brightness = true;
        save_brightness |= save;
    } else {
        desired_volume = lv_slider_get_value(slider);
        pending_volume = true;
        save_volume |= save;
    }
}

lv_obj_t* slider_card(lv_obj_t* parent, bool is_brightness, int top, lv_obj_t** output)
{
    const int width = parent == controls && !is_brightness ? 396 : 432;
    auto* card = panel(parent, (466-width)/2, top, width, 80, round_ui::card, 40);
    auto* slider = lv_slider_create(card);
    lv_obj_remove_style_all(slider);
    lv_obj_set_pos(slider, 0, 0);
    lv_obj_set_size(slider, width, 80);
    lv_slider_set_range(slider, is_brightness ? 10 : 0, 100);
    const int value = is_brightness ? GetHAL().getBackLightBrightness() : GetHAL().getSpeakerVolume();
    lv_slider_set_value(slider, value, LV_ANIM_OFF);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, lv_color_hex(is_brightness ? 0x325f97 : 0x654887), LV_PART_INDICATOR);
    lv_obj_set_style_radius(slider, 40, LV_PART_MAIN);
    lv_obj_set_style_radius(slider, 40, LV_PART_INDICATOR);
    icon(card, is_brightness ? &toolbox_icon_sun_28 : &toolbox_icon_sound_28, 26, 26, round_ui::ink);
    text(card, is_brightness ? "亮度" : "音量", 63, 23, 75, &toolbox_misans_26, round_ui::ink);
    *output = text(card, "", width-113, 19, 68, &toolbox_misans_semibold_36, round_ui::ink);
    lv_obj_set_style_text_align(*output, LV_TEXT_ALIGN_RIGHT, 0);
    lv_label_set_text_fmt(*output, "%d", value);
    text(card, "%", width-45, 32, 23, &toolbox_misans_20, round_ui::ink);
    lv_obj_set_user_data(slider, reinterpret_cast<void*>(static_cast<uintptr_t>(is_brightness ? 1 : 0)));
    lv_obj_add_event_cb(slider, slider_event, LV_EVENT_ALL, *output);
    return slider;
}

void return_to_menu(lv_event_t*) { render_page(Page::Settings); }

void render_page(Page target)
{
    if (page == Page::Settings && settings_list)
        settings_offset = lv_obj_get_scroll_y(settings_list);
    settings_list = nullptr;
    page = target;
    set_overlay_face(false);
    network_name = network_text = wifi_switch = ble_status = nullptr;
    lv_obj_clean(settings);
    lv_obj_remove_flag(settings, LV_OBJ_FLAG_HIDDEN);
    last_second = UINT32_MAX;
    if (target == Page::Settings) {
        round_ui::heading(settings, "设置", [](lv_event_t*) { shell_close_settings(); });
        auto* rows = settings_list = round_ui::list(settings);
        panel(settings, 209, 14, 48, 5, 0x484848, 3);
        lv_obj_set_y(lv_obj_get_child(settings, 0), 32);
        text(settings, "设备与系统", 168, 66, 130, &toolbox_misans_16, round_ui::muted);
        const char* names[] = {"Wi-Fi", "蓝牙", "屏幕", "声音", "系统信息", "表盘样式", "手机配置", "自动返回 / 关机"};
        const lv_image_dsc_t* symbols[] = {&toolbox_icon_wifi_28, &toolbox_icon_ble_28, &toolbox_icon_sun_28, &toolbox_icon_sound_28, &toolbox_icon_box_28, &toolbox_icon_clock_28, &toolbox_icon_phone_28, &toolbox_icon_power_28};
        const Page pages[] = {Page::Wifi, Page::Ble, Page::Display, Page::Sound, Page::Info, Page::Faces, Page::Phone, Page::Power};
        const auto network = GetHAL().getWifiStatus();
        const auto wifi = network.connected ? network.ssid + " · 已连接" : network.enabled ? "正在连接" : "已关闭";
        char light[32], sound[32];
        snprintf(light, sizeof(light), "亮度 %d%%", int(GetHAL().getBackLightBrightness()));
        snprintf(sound, sizeof(sound), "音量 %d%%", int(GetHAL().getSpeakerVolume()));
        char timeout[40];
        snprintf(timeout, sizeof(timeout), "%d 秒 · %d 分钟", home_seconds.load(), power_seconds / 60);
        const char* details[] = {wifi.c_str(), ble_enabled() ? "BLE 已开启" : "BLE 已关闭", light, sound,
                                 "ToolBox OS 1.2", analog ? "指针表盘" : "数字表盘",
                                 network.configMode ? "配置热点已开启" : "配置热点", home_seconds ? timeout : "永不"};
        const uint32_t colors[] = {round_ui::blue, round_ui::purple, round_ui::amber, round_ui::teal,
                                   0xf5a9d0, 0x77deea, 0xa5d778, 0xff897d};
        for (int index = 0; index < 8; ++index) {
            auto* row = round_ui::row(rows, index, names[index], details[index], symbols[index], colors[index], true);
            lv_obj_add_event_cb(row, [](lv_event_t* event) {
                render_page(static_cast<Page>(reinterpret_cast<uintptr_t>(lv_obj_get_user_data(static_cast<lv_obj_t*>(lv_event_get_target(event))))));
            }, LV_EVENT_CLICKED, nullptr);
            lv_obj_set_user_data(row, reinterpret_cast<void*>(static_cast<uintptr_t>(pages[index])));
        }
        if (settings_offset) {
            lv_obj_update_layout(rows);
            lv_obj_scroll_to_y(rows, settings_offset, LV_ANIM_OFF);
        }
        return;
    }
    const char* title = target == Page::Wifi ? "Wi-Fi" : target == Page::Ap ? "连接手机" : target == Page::Faces ? "表盘样式" : target == Page::Ble ? "蓝牙" : target == Page::Display ? "屏幕" : target == Page::Sound ? "声音" : "系统信息";
    round_ui::heading(settings, target == Page::Power ? "电源策略" : target == Page::Phone ? "手机配置" : title, return_to_menu);
    if (target == Page::Power) {
        text(settings, "返回主页时长", 69, 145, 328, &toolbox_misans_23);
        auto* home = lv_dropdown_create(settings);
        lv_obj_remove_style_all(home);
        lv_obj_set_pos(home, 89, 185);
        lv_obj_set_size(home, 288, 50);
        lv_dropdown_set_options(home, "30s\n60s\n90s\n永不");
        lv_dropdown_set_selected(home, home_seconds == 0 ? 3 : home_seconds / 30 - 1);
        text(settings, "自动关机时长", 69, 265, 328, &toolbox_misans_23);
        auto* power = lv_dropdown_create(settings);
        lv_obj_remove_style_all(power);
        lv_obj_set_pos(power, 89, 305);
        lv_obj_set_size(power, 288, 50);
        lv_dropdown_set_options(power, home_seconds ? "5min\n10min\n20min\n30min" : "永不");
        lv_dropdown_set_selected(power, !home_seconds ? 0 : power_seconds == 300 ? 0 : power_seconds == 600 ? 1 : power_seconds == 1200 ? 2 : 3);
        lv_obj_set_state(power, LV_STATE_DISABLED, !home_seconds);
        for (auto* dropdown : {home, power}) {
            lv_obj_set_style_text_font(dropdown, &toolbox_misans_20, 0);
            lv_obj_set_style_text_color(dropdown, lv_color_hex(0xffffff), 0);
            lv_obj_set_style_bg_color(dropdown, lv_color_hex(0x202020), 0);
            lv_obj_set_style_bg_opa(dropdown, LV_OPA_COVER, 0);
            lv_obj_set_style_radius(dropdown, 22, 0);
            lv_obj_set_style_pad_hor(dropdown, 20, 0);
            lv_obj_set_style_pad_ver(dropdown, 13, 0);
            lv_obj_set_style_bg_color(dropdown, lv_color_hex(0x303030), LV_STATE_PRESSED);
            lv_obj_set_style_opa(dropdown, LV_OPA_40, LV_STATE_DISABLED);
            lv_dropdown_set_symbol(dropdown, LV_SYMBOL_DOWN);
            lv_obj_set_style_text_font(dropdown, LV_FONT_DEFAULT, LV_PART_INDICATOR);
            lv_obj_set_style_text_color(dropdown, lv_color_hex(accent), LV_PART_INDICATOR);
            auto* list = lv_dropdown_get_list(dropdown);
            lv_obj_remove_style_all(list);
            lv_obj_set_style_text_font(list, &toolbox_misans_20, 0);
            lv_obj_set_style_text_color(list, lv_color_hex(0xffffff), 0);
            lv_obj_set_style_bg_color(list, lv_color_hex(0x202020), 0);
            lv_obj_set_style_bg_opa(list, LV_OPA_COVER, 0);
            lv_obj_set_style_radius(list, 20, 0);
            lv_obj_set_style_pad_all(list, 14, 0);
            lv_obj_set_style_text_line_space(list, 16, 0);
            lv_obj_set_style_max_height(list, 200, 0);
            lv_obj_set_style_bg_color(list, lv_color_hex(0x404040), lv_style_selector_t(LV_PART_SELECTED) | LV_STATE_CHECKED);
            lv_obj_set_style_bg_opa(list, LV_OPA_COVER, lv_style_selector_t(LV_PART_SELECTED) | LV_STATE_CHECKED);
            lv_obj_set_style_text_color(list, lv_color_hex(accent), lv_style_selector_t(LV_PART_SELECTED) | LV_STATE_CHECKED);
            lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
        }
        lv_obj_add_event_cb(home, [](lv_event_t* e) {
            int selected = lv_dropdown_get_selected(static_cast<lv_obj_t*>(lv_event_get_target(e)));
            int seconds = selected == 3 ? 0 : (selected + 1) * 30;
            if (runtime().post({CommandType::HomeTimeout, seconds, true})) home_seconds = seconds;
            shell_note_activity();
            render_page(Page::Power);
        }, LV_EVENT_VALUE_CHANGED, nullptr);
        lv_obj_add_event_cb(power, [](lv_event_t* e) {
            const int durations[] = {300, 600, 1200, 1800};
            int seconds = durations[lv_dropdown_get_selected(static_cast<lv_obj_t*>(lv_event_get_target(e)))];
            if (runtime().post({CommandType::PowerTimeout, seconds, true})) power_seconds = seconds;
        }, LV_EVENT_VALUE_CHANGED, nullptr);
        return;
    }
    if (target == Page::Wifi || target == Page::Ble || target == Page::Phone) {
        const bool wifi = target == Page::Wifi, phone = target == Page::Phone;
        const bool active = wifi ? GetHAL().isWifiEnabled() :
                            phone ? GetHAL().getWifiStatus().configMode : ble_enabled();
        auto* list = round_ui::list(settings);
        auto* row = round_ui::row(list, 0, wifi ? "Wi-Fi" : phone ? "手机配置" : "BLE",
                                  active ? "已开启" : "已关闭", wifi ? &toolbox_icon_wifi_28 :
                                  phone ? &toolbox_icon_phone_28 : &toolbox_icon_ble_28);
        auto* toggle = lv_switch_create(row);
        lv_obj_set_size(toggle, 56, 32);
        lv_obj_align(toggle, LV_ALIGN_RIGHT_MID, -24, 0);
        lv_obj_set_style_bg_color(toggle, lv_color_hex(0x484848), LV_PART_MAIN);
        lv_obj_set_style_bg_color(toggle, lv_color_hex(round_ui::blue), lv_style_selector_t(LV_PART_INDICATOR) | LV_STATE_CHECKED);
        lv_obj_set_state(toggle, LV_STATE_CHECKED, active);
        lv_obj_add_event_cb(toggle, [](lv_event_t* event) {
            auto* sw = lv_event_get_current_target_obj(event);
            const bool enabled = lv_obj_has_state(sw, LV_STATE_CHECKED);
            ui::set_text(lv_obj_get_child(lv_obj_get_parent(sw), 1), enabled ? "已开启" : "已关闭");
            if (page == Page::Wifi) { desired_wifi = enabled; pending_wifi = true; }
            else if (page == Page::Phone) { desired_provision = enabled; pending_provision = true; }
            else { desired_ble = enabled; pending_ble = true; }
        }, LV_EVENT_VALUE_CHANGED, nullptr);
        lv_obj_add_event_cb(row, [](lv_event_t* e) {
            auto* sw = static_cast<lv_obj_t*>(lv_event_get_user_data(e));
            lv_obj_set_state(sw, LV_STATE_CHECKED, !lv_obj_has_state(sw, LV_STATE_CHECKED));
            lv_obj_send_event(sw, LV_EVENT_VALUE_CHANGED, nullptr);
        }, LV_EVENT_CLICKED, toggle);
        auto* status = round_ui::row(list, 1, wifi ? "未连接" : phone ? "配置热点" : "BLE",
                                     wifi ? "开启后连接已保存网络" : phone ? "保留已保存的 Wi-Fi" : "低功耗蓝牙",
                                     wifi ? &toolbox_icon_wifi_28 : &toolbox_icon_box_28, round_ui::purple);
        lv_obj_remove_flag(status, LV_OBJ_FLAG_CLICKABLE);
        if (phone) return;
        if (!wifi) {
            ble_status = lv_obj_get_child(status, 0);
            return;
        }
        wifi_switch = toggle;
        network_name = lv_obj_get_child(status, 0);
        network_text = lv_obj_get_child(status, 1);
        lv_obj_set_width(network_name, 304);
        lv_obj_set_width(network_text, 304);
        auto* setup = button(settings, "重新配网", 0, 398, 466, 68, [](lv_event_t*) {
            if (GetHAL().getWifiStatus().configMode) render_page(Page::Ap);
            else { desired_provision = true; pending_provision = true; }
        }, round_ui::button, &toolbox_misans_semibold_23);
        lv_obj_align(lv_obj_get_child(setup, 0), LV_ALIGN_TOP_MID, 0, 10);
    } else if (target == Page::Ap) {
        auto* list = round_ui::list(settings);
        const auto ap = GetHAL().getWifiStatus();
        auto* ssid = round_ui::row(list, 0, ap.apSsid.c_str(), "手机连接此热点", &toolbox_icon_wifi_28);
        auto* url = round_ui::row(list, 1, ap.apUrl.c_str(), "在手机浏览器打开", &toolbox_icon_phone_28, round_ui::purple);
        network_name = lv_obj_get_child(ssid, 0);
        network_text = lv_obj_get_child(url, 0);
        lv_obj_set_width(network_name, 300);
        lv_obj_set_width(network_text, 300);
        auto* leave = button(settings, "退出配网", 0, 398, 466, 68, [](lv_event_t*) {
            desired_provision = false; pending_provision = true;
        }, round_ui::button, &toolbox_misans_semibold_23);
        lv_obj_align(lv_obj_get_child(leave, 0), LV_ALIGN_TOP_MID, 0, 10);
    } else if (target == Page::Faces) {
        auto* faces = round_ui::list(settings);
        for (int i = 0; i < 2; ++i) {
            auto* face = round_ui::row(faces, i, i ? "指针表盘" : "数字表盘", i ? "模拟刻度" : "数字时间",
                                       i ? &toolbox_icon_clock_28 : &toolbox_icon_timer_28,
                                       i ? round_ui::purple : round_ui::blue);
            if (i == int(analog))
                lv_obj_align(icon(face, &toolbox_camera_check, 0, 0, round_ui::blue), LV_ALIGN_RIGHT_MID, -25, 0);
            lv_obj_add_event_cb(face, [](lv_event_t* e) {
                set_analog(lv_obj_get_index(lv_event_get_current_target_obj(e)) == 1);
                pending_face = true;
                render_page(Page::Settings);
            }, LV_EVENT_CLICKED, nullptr);
        }
    } else if (target == Page::Display || target == Page::Sound) {
        lv_obj_t* value;
        auto* slider = slider_card(settings, target == Page::Display, 173, &value);
        for (int i = 0; i < 2; ++i) {
            auto* step = button(settings, i ? "+" : "-", 134 + i*120, 278, 78, 78, [](lv_event_t* e) {
                auto* b = lv_event_get_current_target_obj(e);
                auto* s = static_cast<lv_obj_t*>(lv_obj_get_user_data(b));
                lv_slider_set_value(s, lv_slider_get_value(s) + (lv_obj_get_x(b) > 233 ? 5 : -5), LV_ANIM_OFF);
                lv_obj_send_event(s, LV_EVENT_VALUE_CHANGED, nullptr);
                lv_obj_send_event(s, LV_EVENT_RELEASED, nullptr);
            }, round_ui::button, &toolbox_misans_26);
            lv_obj_set_user_data(step, slider);
            round_ui::pill(step);
        }
    } else {
        auto* info = round_ui::list(settings);
        round_ui::row(info, 0, "ToolBox OS", "版本 1.2.0", &toolbox_icon_box_28);
        auto* device = round_ui::row(info, 1, "M5Stack StopWatch", "ESP32-S3", &toolbox_icon_timer_28, round_ui::purple);
        lv_obj_set_width(lv_obj_get_child(device, 0), 300);
        round_ui::row(info, 2, "AMOLED", "466 × 466", &toolbox_icon_sun_28, round_ui::amber);
    }
}
}

void shell_init()
{
    lv_display_add_event_cb(lv_display_get_default(), capture_visible_face, LV_EVENT_FLUSH_START, nullptr);
    lv_obj_remove_flag(lv_screen_active(), LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scrollbar_mode(lv_screen_active(), LV_SCROLLBAR_MODE_OFF);
    Settings preferences("toolbox", false);
    analog = preferences.GetInt("analog", 0) != 0;
    home_seconds = preferences.GetInt("home_secs", 60);
    power_seconds = preferences.GetInt("power_secs", 600);
    if (home_seconds != 0 && home_seconds != 30 && home_seconds != 60 && home_seconds != 90) home_seconds = 60;
    if (power_seconds != 300 && power_seconds != 600 && power_seconds != 1200 && power_seconds != 1800) power_seconds = 600;
    shell_note_activity();
    settings = ui::round_page(lv_layer_top());
    lv_obj_add_flag(settings, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_HIDDEN));
    overlay = ui::round_page(lv_layer_top());
    lv_obj_set_style_bg_opa(overlay, LV_OPA_TRANSP, 0);
    lv_obj_add_event_cb(overlay, draw_overlay_face, LV_EVENT_DRAW_MAIN, nullptr);
    lv_obj_add_flag(overlay, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_HIDDEN));
    clock_panel = panel(overlay, 113, 0, 240, 132, 0x202020, 44);
    // Square top corners retain the hanging-tab shape of the prototype.
    panel(clock_panel, 0, 0, 240, 44, 0x202020);
    // Only cache the opaque center. The two rounded corners must still
    // composite against the actual app behind the hanging tab.
    clock_content = panel(clock_panel, 44, 0, 152, 110, 0x202020);
    lv_obj_add_event_cb(clock_content, draw_sheet, LV_EVENT_DRAW_MAIN_BEGIN, nullptr);
    clock_time = text(clock_content, "", 0, 26, 152, &toolbox_misans_semibold_36, 0xc3ddff);
    auto* clock_row = ui::row(clock_content, 0, 77, 152, 28, 8);
    clock_battery_icon = ui::battery(clock_row, 0xc3ddff, 0xafe4ca);
    clock_battery = ui::row_text(clock_row, "82%", &toolbox_misans_20, 0xc3ddff);
    controls = panel(overlay, 0, 0, 466, 466);
    control_time = text(controls, "", 123, 29, 220, &toolbox_misans_semibold_36, round_ui::ink);
    wifi_button = ui::row(controls, 56, 91, 354, 78, 14);
    lv_obj_add_flag(wifi_button, LV_OBJ_FLAG_CLICKABLE);
    round_ui::pill(wifi_button);
    lv_obj_set_style_pad_hor(wifi_button, 28, 0);
    lv_obj_set_style_bg_opa(wifi_button, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(wifi_button, lv_color_hex(round_ui::card), 0);
    wifi_icon = icon(wifi_button, &toolbox_icon_wifi_28, 0, 0);
    auto* caption = ui::row_text(wifi_button, "Wi-Fi", &toolbox_misans_26);
    lv_obj_set_flex_grow(caption, 1);
    lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_LEFT, 0);
    wifi_indicator = lv_switch_create(wifi_button);
    lv_obj_set_size(wifi_indicator, 62, 36);
    lv_obj_remove_flag(wifi_indicator, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(wifi_indicator, lv_color_hex(0x484848), 0);
    lv_obj_set_style_bg_color(wifi_indicator, lv_color_hex(0x418cf5), lv_style_selector_t(LV_PART_INDICATOR) | LV_STATE_CHECKED);
    lv_obj_add_event_cb(wifi_button, [](lv_event_t*) {
        desired_wifi = pending_wifi ? !desired_wifi : !GetHAL().isWifiEnabled(); pending_wifi = true;
    }, LV_EVENT_CLICKED, nullptr);
    brightness = slider_card(controls, true, 182, &brightness_value);
    volume = slider_card(controls, false, 275, &volume_value);
    auto* bottom = ui::row(controls, 0, 373, 466, 52, 15);
    control_battery_icon = ui::battery(bottom);
    control_battery = ui::row_text(bottom, "82%", &toolbox_misans_22);
    round_ui::pill(icon_button(bottom, &toolbox_icon_settings_28, 0, 0, 58, 52, [](lv_event_t*) {
        show_overlay(0); shell_open_settings();
    }, round_ui::button));
    controls_motion = panel(overlay, 0, 0, 466, 466);
    lv_obj_add_flag(controls_motion, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(controls_motion, draw_sheet, LV_EVENT_DRAW_MAIN_BEGIN, nullptr);
    lv_display_add_event_cb(lv_display_get_default(), capture_control_center, LV_EVENT_FLUSH_START, nullptr);
    lv_timer_create(tick, 20, nullptr);
}

void shell_open_settings(std::function<void()> on_close)
{
    if (page == Page::None) {
        settings_offset = 0;
        settings_closed = std::move(on_close);
    }
    render_page(Page::Settings);
}

void shell_scroll_settings(int direction)
{
    if (page != Page::Settings || !settings_list || overlay_level || overlay_closing) return;
    shell_note_activity();
    lv_point_t end;
    lv_obj_get_scroll_end(settings_list, &end);
    lv_obj_scroll_to_y(settings_list, end.y + direction * round_ui::pitch, LV_ANIM_ON);
}

void shell_close_settings()
{
    if (page == Page::None && lv_obj_has_flag(settings, LV_OBJ_FLAG_HIDDEN)) return;
    settings_list = nullptr;
    lv_obj_clean(settings);
    page = Page::None;
    last_second = UINT32_MAX;
    network_text = ble_status = wifi_switch = nullptr;
    lv_obj_add_flag(settings, LV_OBJ_FLAG_HIDDEN);
    auto callback = std::move(settings_closed);
    settings_closed = {};
    if (callback) callback();
}

void shell_key_unlock()
{
    if (!shell_is_locked() || page != Page::None || overlay_level || overlay_closing || settling || was_pressed) return;
    shell_note_activity();
    unlock_motion.velocity = 0;
    settle_unlock(true);
}

void shell_lock()
{
    resume_drawer = false;
    if (!lockscreen || (locked && !settling && rendered_progress == 0)) return;
    lv_anim_delete(&unlock_progress, unlock_frame);
    settling = false;
    locked = true;
    const bool changed = rendered_progress != 0;
    lv_obj_remove_flag(lockscreen, LV_OBJ_FLAG_HIDDEN);
    unlock_frame(nullptr, 0);
    if (changed) {
        update_time();
        // Defer both snapshots to the existing lazy paths (tick()'s drawer refresh,
        // capture_visible_face()'s free post-flush memcpy) instead of rendering two
        // full offscreen trees synchronously in the frame the user expects an
        // instant return to the watch face.
        drawer_snapshot_dirty = true;
        lock_snapshot_dirty = true;
    }
}

void shell_attach(lv_obj_t* root)
{
    drawer = root;
    drawer_snapshot_dirty = false;
    rendered_progress = -1;
    hand_steps.fill(-1);
    dial_battery_percent = -1;
    lockscreen = ui::round_page(lv_screen_active());
    lock_content = ui::round_page(lockscreen);
    digital = text(lock_content, "", 0, 150, 466, &toolbox_misans_98);
    lv_obj_set_style_text_letter_space(digital, -5, 0);
    date_label = text(lock_content, "", 33, 280, 400, &toolbox_misans_25, 0xaeb9c9);
    lock_status_row = ui::row(lock_content, 0, 64, 466, 32, 13);
    lock_wifi = icon(lock_status_row, &toolbox_icon_wifi_28, 0, 0, 0xb9c7db);
    lock_battery = ui::battery(lock_status_row, 0xb9c7db);
    status = ui::row_text(lock_status_row, "82%", &toolbox_misans_23, 0xb9c7db);
    auto* unlock_button = icon_button(lock_content, &toolbox_icon_up_28, 201, 348, 64, 56, [](lv_event_t*) { settle_unlock(true); });
    lv_obj_set_style_bg_opa(unlock_button, LV_OPA_TRANSP, LV_PART_MAIN);
    create_dial();
    lv_obj_set_style_text_opa(digital, LV_OPA_70, 0);
    set_analog(analog);
    locked = true;
    settling = false;
    unlock_frame(nullptr, 0);
    update_time();
    if (!resume_drawer) {
        GetHAL().presentBootHome();
        refresh_snapshot(drawer, unlock_drawer_pixels);
        refresh_snapshot(lockscreen, unlock_lock_pixels);
        lock_snapshot_dirty = false;
    }
    if (resume_drawer) {
        locked = false;
        unlock_frame(nullptr, wipe_height);
        resume_drawer = false;
    }
}

void shell_detach()
{
    lv_anim_delete(&unlock_progress, unlock_frame);
    if (unlock_wipe) lv_obj_delete(unlock_wipe);
    unlock_wipe = nullptr;
    set_overlay_face(false);
    destroy_snapshot(unlock_lock_pixels);
    destroy_snapshot(unlock_drawer_pixels);
    if (lockscreen) lv_obj_delete(lockscreen);
    lockscreen = lock_content = drawer = nullptr;
    drawer_snapshot_dirty = false;
    settling = false;
}

void shell_drawer_settled(lv_obj_t* root)
{
    if (root == drawer && locked) drawer_snapshot_dirty = true;
}

bool shell_is_locked() { return lockscreen && locked; }
void shell_resume_drawer() { resume_drawer = true; }
void shell_note_activity() { activity_tick = lv_tick_get(); }
uint32_t shell_idle_ms() { return lv_tick_get() - activity_tick.load(); }
int shell_home_timeout() { return home_seconds.load(); }
int shell_power_timeout() { return home_seconds ? power_seconds.load() : 0; }

void shell_cancel_touch()
{
    const bool was_pulling = pull_dragging;
    was_pressed = captured = unlock_dragging = pull_dragging = false;
    unlock_motion.velocity = 0;
    if (shell_is_locked() && rendered_progress > 0) {
        unlock_progress = rendered_progress;
        settle_unlock(false);
    }
    if (was_pulling) settle_pull(overlay_level);
}

void shell_dismiss_touch_overlays()
{
    shell_cancel_touch();
    if (overlay && !lv_obj_has_flag(overlay, LV_OBJ_FLAG_HIDDEN)) {
        lv_anim_delete(clock_panel, overlay_position);
        lv_anim_delete(controls, overlay_position);
        overlay_level = 0;
        overlay_settled(nullptr);
    }
    if (settings) shell_close_settings();
}

const ShellTap* shell_current_top_tap() { return current_top_tap; }
void shell_set_top_tap_target(lv_obj_t* target) { top_tap_target = target; }

bool shell_touch(bool pressed, int x, int y, uint32_t sample_tick, bool draw)
{
    if (pressed) shell_note_activity();
    const uint32_t now = sample_tick == UINT32_MAX ? lv_tick_get() : sample_tick;
    if (!overlay) return false;
    if (overlay_closing) return true;
    if (settling) { was_pressed = pressed; return true; }
    if (pressed && !was_pressed) {
        unlock_dragging = false;
        pull_dragging = false;
        unlock_motion.reset(y, now);
        pull_motion.reset(y, now);
        start_x = last_x = x;
        start_y = last_y = y;
        top_tap_moved = false;
        top_tap_down = now;
        captured = (shell_is_locked() && page == Page::None && overlay_level == 0) || y < 64 || overlay_level == 1;
    }
    if (pressed) {
        last_x = x;
        last_y = y;
        top_tap_moved |= start_y < 64 && (std::abs(x - start_x) > 6 || std::abs(y - start_y) > 6);
        if (shell_is_locked() && page == Page::None && overlay_level == 0) {
            if (start_y - y > 6 && start_y - y > std::abs(x - start_x)) unlock_dragging = true;
            if (unlock_dragging) {
                unlock_motion.sample(y, now);
                const int progress = std::clamp(start_y - y, 0, wipe_height);
                if (draw) unlock_frame(nullptr, progress);
                else unlock_progress = progress;
            } else {
                unlock_motion.y = y;
                unlock_motion.tick = now;
            }
        }
        // Mirror image of the unlock-swipe arming above: downward motion opens the pull-down
        // overlays further, upward motion closes them. A bigger deadzone guards the controls
        // panel's own sliders/switches, same as the single-case check this replaces used to.
        if (!unlock_dragging && !pull_dragging) {
            const bool open_eligible = overlay_level != 2 && (start_y < 64 || overlay_level == 1);
            const bool close_eligible = overlay_level >= 1;
            const int close_threshold = overlay_level == 2 ? 35 : 6;
            if (open_eligible && y - start_y > 6 && y - start_y > std::abs(x - start_x)) {
                arm_pull_drag(true);
            } else if (close_eligible && start_y - y > close_threshold && start_y - y > std::abs(x - start_x)) {
                arm_pull_drag(false);
                captured = true;
            }
        }
        if (pull_dragging) {
            pull_motion.sample(y, now);
            const int dragged_y = std::clamp(pull_origin + y - start_y, -pull_height, 0);
            if (draw) move_surface(pull_surface, dragged_y);
        }
    }
    const bool consume = captured;
    if (!pressed && was_pressed && !settling) {
        const int previous_level = overlay_level;
        if (pull_dragging) {
            const int sheet_y = std::clamp(pull_origin + last_y - start_y, -pull_height, 0);
            // A queued release may follow a coalesced move that never drew.
            move_surface(pull_surface, sheet_y);
            if ((now - pull_motion.tick) > 100) pull_motion.velocity = 0;
            // The tracker reports upward motion as positive.
            const bool flick_open = pull_motion.velocity <= -0.30f;
            const bool flick_close = pull_motion.velocity >= 0.30f;
            int target_level = overlay_level;
            if (pull_closing) {
                if (flick_close || -sheet_y > pull_height / 2) target_level = 0;
            } else if (flick_open || -sheet_y < pull_height / 2) {
                target_level = std::min(2, overlay_level + 1);
            }
            settle_pull(target_level);
            pull_dragging = false;
        } else {
            const int dy = last_y - start_y;
            if (std::abs(dy) > std::abs(last_x - start_x)) {
                if (dy > 45 && (start_y < 64 || overlay_level == 1)) show_overlay(std::min(2, overlay_level + 1));
                else if (dy < -45 && overlay_level) show_overlay(0);
            }
            // The shell owns the top 64 px until it can distinguish a tap from a pull.
            // Resolve marked header controls on release so a redraw cannot leave a stale pointer.
            if (!top_tap_moved && start_y < 64 && previous_level == 0 && overlay_level == 0 &&
                (page != Page::None || (!top_tap_target && !shell_is_locked()))) {
                lv_point_t point{start_x, start_y};
                auto* button = lv_indev_search_obj(page == Page::None ? lv_screen_active() : settings, &point);
                if (button && lv_obj_has_flag(button, round_ui::header_control) && !lv_obj_has_state(button, LV_STATE_DISABLED))
                    lv_obj_send_event(button, LV_EVENT_CLICKED, nullptr);
            } else if (top_tap_target && !top_tap_moved && start_y < 64 && overlay_level == 0 &&
                page == Page::None && !shell_is_locked() &&
                lv_obj_has_flag(top_tap_target, LV_OBJ_FLAG_CLICKABLE)) {
                lv_area_t hit;
                lv_obj_get_coords(top_tap_target, &hit);
                if (start_x >= hit.x1 && start_x <= hit.x2 && start_y >= hit.y1 && start_y <= hit.y2) {
                    const ShellTap tap{start_x, start_y, top_tap_down, now};
                    current_top_tap = &tap;
                    lv_obj_send_event(top_tap_target, LV_EVENT_CLICKED, nullptr);
                    current_top_tap = nullptr;
                }
            }
        }
        if (shell_is_locked() && previous_level == 0 && unlock_dragging) {
            if (unlock_progress == 0) {
                unlock_frame(nullptr, 0);
            } else {
                if ((now - unlock_motion.tick) > 100) unlock_motion.velocity = 0;
                const int distance = start_y - last_y;
                const bool flick = distance >= 16 && unlock_motion.velocity >= 0.30f;
                settle_unlock(unlock_motion.velocity > -0.15f && (distance >= 64 || flick));
            }
        }
    }
    was_pressed = pressed;
    if (!pressed) captured = false;
    return consume;
}
}
