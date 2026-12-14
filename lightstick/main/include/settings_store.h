#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "app_priv.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    ls_mode_t control_mode;
    bool power;
    uint8_t brightness;

    /* Manual state */
    ls_hsv_t personal_color;
    ls_manual_effect_t manual_effect;

    /* Cached Event state */
    ls_hsv_t event_color;
    ls_hsv_t event_colors[LS_EVENT_MAX_COLORS];
    uint8_t event_color_count;
    uint32_t event_interval_ms;
    int64_t event_start_ms;
    ls_event_scene_t event_scene;
    uint32_t event_rev;

    /* Proximity settings */
    bool proximity_enabled;
    int8_t proximity_threshold;

    /* Motion / Shake settings */
    bool shake_enabled;
} ls_settings_t;

esp_err_t settings_store_init(void);
esp_err_t settings_store_load(ls_settings_t *out);
esp_err_t settings_store_save(const ls_settings_t *in);
void settings_store_get_defaults(ls_settings_t *out);

#ifdef __cplusplus
}
#endif
