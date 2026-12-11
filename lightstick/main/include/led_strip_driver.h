#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "app_priv.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    LED_PATTERN_SOLID = 0,
    LED_PATTERN_BREATHE,
    LED_PATTERN_RAINBOW,
    LED_PATTERN_PULSE,
    LED_PATTERN_PROXIMITY_SEARCH,
    LED_PATTERN_PROXIMITY_PAIRED,
    LED_PATTERN_MUSIC_SYNC,
} led_pattern_t;

typedef struct {
    bool power;
    uint16_t hue;        /* 0..359 */
    uint8_t saturation;  /* 0..100 */
    uint8_t brightness;  /* 0..100 (capped by CONFIG_LIGHTSTICK_MAX_BRIGHTNESS_PCT) */
    led_pattern_t pattern;
    uint8_t audio_level; /* 0..100 for MUSIC_SYNC */
    ls_hsv_t sequence_colors[LS_EVENT_MAX_COLORS];
    uint8_t sequence_count;
    uint32_t sequence_interval_ms;
    int64_t sequence_start_ms;
} led_render_state_t;

esp_err_t led_strip_driver_init(void);
void led_strip_driver_set_state(const led_render_state_t *state);
void led_strip_driver_set_audio_level(uint8_t level, bool beat);

#ifdef __cplusplus
}
#endif
