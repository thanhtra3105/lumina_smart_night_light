#include "mode_manager.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"

#include "led_strip_driver.h"
#include "audio_i2s.h"
#include "ble_proximity.h"
#include "rainmaker_adapter.h"
#include "insights_adapter.h"

static const char *TAG = "mode_mgr";

static SemaphoreHandle_t s_mutex = NULL;
static ls_settings_t s_cfg;
static bool s_prox_paired = false;
static bool s_sleeping = false;
static ls_hsv_t s_prox_color = { .h = 60, .s = 100, .v = 100 };

static led_pattern_t event_scene_to_pattern(ls_event_scene_t scene)
{
    switch (scene) {
    case LS_SCENE_BREATHE: return LED_PATTERN_BREATHE;
    case LS_SCENE_RAINBOW: return LED_PATTERN_RAINBOW;
    case LS_SCENE_PULSE:   return LED_PATTERN_PULSE;
    case LS_SCENE_SOLID:
    default:               return LED_PATTERN_SOLID;
    }
}

static void apply_render_locked(void)
{
    if (s_sleeping) {
        led_render_state_t off_render = {
            .power = false,
            .brightness = 0,
            .audio_level = 0,
        };
        led_strip_driver_set_state(&off_render);
        audio_i2s_set_active(false);
        ble_proximity_set_active(false, s_cfg.proximity_threshold);
        app_pm_lock_release();
        return;
    }

    led_render_state_t render = {
        .power = s_cfg.power,
        .brightness = s_cfg.brightness,
        .audio_level = 0,
    };

    if (s_cfg.power) {
        app_pm_lock_acquire();
    } else {
        app_pm_lock_release();
    }

    switch (s_cfg.control_mode) {
    case LS_MODE_EVENT:
        render.hue = s_cfg.event_color.h;
        render.saturation = s_cfg.event_color.s;
        render.pattern = event_scene_to_pattern(s_cfg.event_scene);
        render.sequence_count = s_cfg.event_color_count;
        render.sequence_interval_ms = s_cfg.event_interval_ms;
        render.sequence_start_ms = s_cfg.event_start_ms;
        if (s_cfg.event_color_count > 0 && s_cfg.event_color_count <= LS_EVENT_MAX_COLORS) {
            memcpy(render.sequence_colors, s_cfg.event_colors,
                   s_cfg.event_color_count * sizeof(ls_hsv_t));
        }
        break;

    case LS_MODE_PROXIMITY:
        if (s_prox_paired) {
            render.hue = s_prox_color.h;
            render.saturation = s_prox_color.s;
            render.pattern = LED_PATTERN_PROXIMITY_PAIRED;
        } else {
            render.hue = s_cfg.personal_color.h;
            render.saturation = s_cfg.personal_color.s;
            render.pattern = LED_PATTERN_PROXIMITY_SEARCH;
        }
        break;

    case LS_MODE_MUSIC:
        render.hue = s_cfg.personal_color.h;
        render.saturation = s_cfg.personal_color.s;
        render.pattern = LED_PATTERN_MUSIC_SYNC;
        break;

    case LS_MODE_MANUAL:
    default:
        render.hue = s_cfg.personal_color.h;
        render.saturation = s_cfg.personal_color.s;
        render.pattern = LED_PATTERN_SOLID;
        break;
    }

    led_strip_driver_set_state(&render);

    bool want_audio = s_cfg.power && (s_cfg.control_mode == LS_MODE_MUSIC);
    audio_i2s_set_active(want_audio);

    bool want_ble = s_cfg.power && (s_cfg.control_mode == LS_MODE_PROXIMITY) &&
                    s_cfg.proximity_enabled;
    ble_proximity_set_active(want_ble, s_cfg.proximity_threshold);
}

const char *mode_manager_mode_to_str(ls_mode_t mode)
{
    switch (mode) {
    case LS_MODE_EVENT:     return "EVENT";
    case LS_MODE_PROXIMITY: return "PROXIMITY";
    case LS_MODE_MUSIC:     return "MUSIC";
    case LS_MODE_MANUAL:
    default:                return "MANUAL";
    }
}

bool mode_manager_str_to_mode(const char *str, ls_mode_t *out)
{
    if (!str || !out) return false;
    if (strcasecmp(str, "EVENT") == 0) {
        *out = LS_MODE_EVENT;
        return true;
    }
    if (strcasecmp(str, "PROXIMITY") == 0) {
        *out = LS_MODE_PROXIMITY;
        return true;
    }
    if (strcasecmp(str, "MUSIC") == 0) {
        *out = LS_MODE_MUSIC;
        return true;
    }
    if (strcasecmp(str, "MANUAL") == 0) {
        *out = LS_MODE_MANUAL;
        return true;
    }
    return false;
}

esp_err_t mode_manager_init(void)
{
    s_mutex = xSemaphoreCreateMutex();
    if (!s_mutex) return ESP_ERR_NO_MEM;

    settings_store_load(&s_cfg);
    ble_proximity_set_preferred_color(s_cfg.personal_color.h, s_cfg.personal_color.s);

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    apply_render_locked();
    xSemaphoreGive(s_mutex);

    ESP_LOGI(TAG, "Mode manager ready: mode=%s power=%d bright=%d",
             mode_manager_mode_to_str(s_cfg.control_mode), s_cfg.power, s_cfg.brightness);
    return ESP_OK;
}

ls_mode_t mode_manager_get_mode(void)
{
    ls_mode_t m;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    m = s_cfg.control_mode;
    xSemaphoreGive(s_mutex);
    return m;
}

void mode_manager_set_mode(ls_mode_t mode)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_sleeping = false;
    if (s_cfg.control_mode != mode) {
        ESP_LOGI(TAG, "Mode change: %s -> %s",
                 mode_manager_mode_to_str(s_cfg.control_mode),
                 mode_manager_mode_to_str(mode));
        s_cfg.control_mode = mode;
        if (mode != LS_MODE_PROXIMITY) {
            s_prox_paired = false;
        }
        apply_render_locked();
        settings_store_save(&s_cfg);
        insights_adapter_log_mode_change(mode_manager_mode_to_str(mode));
    }
    xSemaphoreGive(s_mutex);
    rainmaker_adapter_sync_status();
}

void mode_manager_cycle_mode(void)
{
    ls_mode_t cur = mode_manager_get_mode();
    ls_mode_t next = (ls_mode_t)((cur + 1) % 4);
    mode_manager_set_mode(next);
}

static const uint16_t PRESET_HUES[5] = { 0, 38, 120, 180, 280 };
static uint8_t s_preset_idx = 0;

static void cycle_preset_color_locked(void)
{
    s_preset_idx = (s_preset_idx + 1) % 5;
    s_cfg.personal_color.h = PRESET_HUES[s_preset_idx];
    s_cfg.personal_color.s = 100;
    ble_proximity_set_preferred_color(s_cfg.personal_color.h, s_cfg.personal_color.s);

    if (s_cfg.control_mode == LS_MODE_MANUAL) {
        apply_render_locked();
        ESP_LOGI(TAG, "Manual color -> preset #%u (hue=%u)", s_preset_idx, s_cfg.personal_color.h);
    } else if (s_cfg.control_mode == LS_MODE_PROXIMITY && s_prox_paired && ble_proximity_is_leader()) {
        s_prox_color = s_cfg.personal_color;
        apply_render_locked();
        ble_proximity_update_leader_color(s_cfg.personal_color.h, s_cfg.personal_color.s);
        ESP_LOGI(TAG, "Leader broadcast preset #%u (hue=%u)", s_preset_idx, s_cfg.personal_color.h);
    } else if (s_cfg.control_mode == LS_MODE_PROXIMITY) {
        apply_render_locked();
    }
    settings_store_save(&s_cfg);
}

void mode_manager_on_action_button(void)
{
    bool need_sync = false;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    if (s_cfg.control_mode == LS_MODE_MANUAL || s_cfg.control_mode == LS_MODE_PROXIMITY) {
        cycle_preset_color_locked();
        need_sync = true;
    } else {
        s_cfg.power = !s_cfg.power;
        apply_render_locked();
        settings_store_save(&s_cfg);
        need_sync = true;
    }
    xSemaphoreGive(s_mutex);
    if (need_sync) {
        rainmaker_adapter_sync_status();
    }
}

void mode_manager_on_shake(void)
{
    bool need_sync = false;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    if (s_cfg.power && s_cfg.shake_enabled &&
        (s_cfg.control_mode == LS_MODE_MANUAL ||
         (s_cfg.control_mode == LS_MODE_PROXIMITY && s_prox_paired && ble_proximity_is_leader()))) {
        cycle_preset_color_locked();
        need_sync = true;
    }
    xSemaphoreGive(s_mutex);
    if (need_sync) {
        rainmaker_adapter_sync_status();
    }
}

void mode_manager_set_power(bool power)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_sleeping = false;
    s_cfg.power = power;
    apply_render_locked();
    settings_store_save(&s_cfg);
    xSemaphoreGive(s_mutex);
    rainmaker_adapter_sync_status();
}

bool mode_manager_get_power(void)
{
    bool p;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    p = s_cfg.power;
    xSemaphoreGive(s_mutex);
    return p;
}

void mode_manager_set_sleeping(bool sleeping)
{
    if (!s_mutex) return;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    if (s_sleeping != sleeping) {
        s_sleeping = sleeping;
        apply_render_locked();
    }
    xSemaphoreGive(s_mutex);
}

bool mode_manager_is_sleeping(void)
{
    if (!s_mutex) return false;
    bool s;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s = s_sleeping;
    xSemaphoreGive(s_mutex);
    return s;
}

void mode_manager_set_brightness(uint8_t brightness)
{
    if (brightness > 100) brightness = 100;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_cfg.brightness = brightness;
    apply_render_locked();
    settings_store_save(&s_cfg);
    xSemaphoreGive(s_mutex);
}

uint8_t mode_manager_get_brightness(void)
{
    uint8_t b;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    b = s_cfg.brightness;
    xSemaphoreGive(s_mutex);
    return b;
}

void mode_manager_set_personal_hue(uint16_t hue)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_cfg.personal_color.h = hue % 360;
    ble_proximity_set_preferred_color(s_cfg.personal_color.h, s_cfg.personal_color.s);
    if (s_cfg.control_mode == LS_MODE_MANUAL) {
        apply_render_locked();
    } else if (s_cfg.control_mode == LS_MODE_PROXIMITY && s_prox_paired && ble_proximity_is_leader()) {
        s_prox_color = s_cfg.personal_color;
        apply_render_locked();
        ble_proximity_update_leader_color(s_cfg.personal_color.h, s_cfg.personal_color.s);
    }
    settings_store_save(&s_cfg);
    xSemaphoreGive(s_mutex);
    rainmaker_adapter_sync_status();
}

void mode_manager_set_personal_sat(uint8_t sat)
{
    if (sat > 100) sat = 100;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_cfg.personal_color.s = sat;
    ble_proximity_set_preferred_color(s_cfg.personal_color.h, s_cfg.personal_color.s);
    if (s_cfg.control_mode == LS_MODE_MANUAL) {
        apply_render_locked();
    } else if (s_cfg.control_mode == LS_MODE_PROXIMITY && s_prox_paired && ble_proximity_is_leader()) {
        s_prox_color = s_cfg.personal_color;
        apply_render_locked();
        ble_proximity_update_leader_color(s_cfg.personal_color.h, s_cfg.personal_color.s);
    }
    settings_store_save(&s_cfg);
    xSemaphoreGive(s_mutex);
    rainmaker_adapter_sync_status();
}

void mode_manager_set_personal_color_hex(const char *hex)
{
    uint16_t h;
    uint8_t s, v;
    if (!ls_hex_to_hsv(hex, &h, &s, &v)) return;

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_cfg.personal_color.h = h;
    s_cfg.personal_color.s = s;
    ble_proximity_set_preferred_color(s_cfg.personal_color.h, s_cfg.personal_color.s);
    if (s_cfg.control_mode == LS_MODE_MANUAL) {
        apply_render_locked();
    } else if (s_cfg.control_mode == LS_MODE_PROXIMITY && s_prox_paired && ble_proximity_is_leader()) {
        s_prox_color = s_cfg.personal_color;
        apply_render_locked();
        ble_proximity_update_leader_color(s_cfg.personal_color.h, s_cfg.personal_color.s);
    }
    settings_store_save(&s_cfg);
    xSemaphoreGive(s_mutex);
    rainmaker_adapter_sync_status();
}

void mode_manager_set_manual_effect(ls_manual_effect_t effect)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_cfg.manual_effect = effect;
    if (s_cfg.control_mode == LS_MODE_MANUAL) {
        apply_render_locked();
    }
    settings_store_save(&s_cfg);
    xSemaphoreGive(s_mutex);
}

ls_manual_effect_t mode_manager_get_manual_effect(void)
{
    ls_manual_effect_t eff;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    eff = s_cfg.manual_effect;
    xSemaphoreGive(s_mutex);
    return eff;
}

void mode_manager_set_shake_enabled(bool enabled)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_cfg.shake_enabled = enabled;
    settings_store_save(&s_cfg);
    xSemaphoreGive(s_mutex);
}

bool mode_manager_get_shake_enabled(void)
{
    bool en;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    en = s_cfg.shake_enabled;
    xSemaphoreGive(s_mutex);
    return en;
}

void mode_manager_set_event_color_hex(const char *hex)
{
    uint16_t h;
    uint8_t s, v;
    if (!ls_hex_to_hsv(hex, &h, &s, &v)) return;

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_cfg.event_color.h = h;
    s_cfg.event_color.s = s;
    s_cfg.event_colors[0] = s_cfg.event_color;
    s_cfg.event_color_count = 1;
    if (s_cfg.control_mode == LS_MODE_EVENT) {
        apply_render_locked();
    } else {
        ESP_LOGI(TAG, "Event color %s cached (current mode: %s)",
                 hex, mode_manager_mode_to_str(s_cfg.control_mode));
        insights_adapter_log_event_ignored(mode_manager_mode_to_str(s_cfg.control_mode));
    }
    settings_store_save(&s_cfg);
    xSemaphoreGive(s_mutex);
    rainmaker_adapter_sync_status();
}

void mode_manager_set_event_sequence(const ls_hsv_t *colors, uint8_t count,
                                     uint32_t interval_ms, int64_t start_ms,
                                     ls_event_scene_t scene, uint32_t rev)
{
    if (!colors || count == 0) return;
    if (count > LS_EVENT_MAX_COLORS) count = LS_EVENT_MAX_COLORS;
    if (interval_ms < 200) interval_ms = 200;
    if (scene >= LS_SCENE_MAX) scene = LS_SCENE_SOLID;

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_cfg.event_color = colors[0];
    s_cfg.event_color_count = count;
    s_cfg.event_interval_ms = interval_ms;
    s_cfg.event_start_ms = start_ms;
    s_cfg.event_scene = scene;
    s_cfg.event_rev = rev;
    memcpy(s_cfg.event_colors, colors, count * sizeof(ls_hsv_t));

    if (s_cfg.control_mode == LS_MODE_EVENT) {
        apply_render_locked();
        ESP_LOGI(TAG, "Applied Event sequence: %u colors, %lu ms, scene=%d, rev=%lu",
                 count, (unsigned long)interval_ms, (int)scene, (unsigned long)rev);
    } else {
        ESP_LOGI(TAG, "Cached Event sequence (%u colors, rev=%lu) while in %s",
                 count, (unsigned long)rev, mode_manager_mode_to_str(s_cfg.control_mode));
        insights_adapter_log_event_ignored(mode_manager_mode_to_str(s_cfg.control_mode));
    }
    settings_store_save(&s_cfg);
    xSemaphoreGive(s_mutex);
    rainmaker_adapter_sync_status();
}

void mode_manager_set_event_scene(ls_event_scene_t scene)
{
    if (scene >= LS_SCENE_MAX) scene = LS_SCENE_SOLID;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_cfg.event_scene = scene;
    if (s_cfg.control_mode == LS_MODE_EVENT) {
        apply_render_locked();
    } else {
        insights_adapter_log_event_ignored(mode_manager_mode_to_str(s_cfg.control_mode));
    }
    settings_store_save(&s_cfg);
    xSemaphoreGive(s_mutex);
}

void mode_manager_set_event_rev(uint32_t rev)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_cfg.event_rev = rev;
    settings_store_save(&s_cfg);
    xSemaphoreGive(s_mutex);
}

void mode_manager_set_proximity_enabled(bool enabled)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_cfg.proximity_enabled = enabled;
    if (!enabled) s_prox_paired = false;
    apply_render_locked();
    settings_store_save(&s_cfg);
    xSemaphoreGive(s_mutex);
}

void mode_manager_set_proximity_threshold(int8_t threshold_dbm)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_cfg.proximity_threshold = threshold_dbm;
    apply_render_locked();
    settings_store_save(&s_cfg);
    xSemaphoreGive(s_mutex);
}

int8_t mode_manager_get_proximity_threshold(void)
{
    int8_t t;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    t = s_cfg.proximity_threshold;
    xSemaphoreGive(s_mutex);
    return t;
}

void mode_manager_on_proximity_paired(bool paired, uint16_t hue, uint8_t sat)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_prox_paired = paired;
    if (paired) {
        s_prox_color.h = hue % 360;
        s_prox_color.s = sat;
    }
    if (s_cfg.control_mode == LS_MODE_PROXIMITY) {
        apply_render_locked();
    }
    xSemaphoreGive(s_mutex);
    rainmaker_adapter_sync_status();
}

void mode_manager_on_audio_level(uint8_t level, bool beat)
{
    led_strip_driver_set_audio_level(level, beat);
}

void mode_manager_get_settings(ls_settings_t *out)
{
    if (!out) return;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    *out = s_cfg;
    xSemaphoreGive(s_mutex);
}

void mode_manager_get_active_color_hex(char *buf, size_t len)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    ls_hsv_t active = s_cfg.personal_color;
    if (!s_cfg.power) {
        snprintf(buf, len, "#000000");
        xSemaphoreGive(s_mutex);
        return;
    }
    if (s_cfg.control_mode == LS_MODE_EVENT) {
        active = s_cfg.event_color;
    } else if (s_cfg.control_mode == LS_MODE_PROXIMITY && s_prox_paired) {
        active = s_prox_color;
    }
    xSemaphoreGive(s_mutex);
    ls_hsv_to_hex(active.h, active.s, 100, buf, len);
}
