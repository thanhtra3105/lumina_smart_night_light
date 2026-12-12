#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define LS_EVENT_MAX_COLORS 8

typedef enum {
    LS_MODE_EVENT = 0,
    LS_MODE_PROXIMITY = 1,
    LS_MODE_MANUAL = 2,
    LS_MODE_MUSIC = 3,
} ls_mode_t;

typedef enum {
    LS_MANUAL_STATIC = 0,
    LS_MANUAL_MUSIC = 1,
} ls_manual_effect_t;

typedef enum {
    LS_SCENE_SOLID = 0,
    LS_SCENE_BREATHE = 1,
    LS_SCENE_RAINBOW = 2,
    LS_SCENE_PULSE = 3,
    LS_SCENE_MAX
} ls_event_scene_t;

typedef struct {
    uint16_t h; /* 0..359 */
    uint8_t s;  /* 0..100 */
    uint8_t v;  /* 0..100 */
} ls_hsv_t;

/* Power management helpers (adapted from 7_insights) */
esp_err_t app_pm_init(void);
esp_err_t app_pm_lock_acquire(void);
esp_err_t app_pm_lock_release(void);
bool app_pm_is_lock_acquired(void);
void app_pm_report_insights(void);
void app_pm_enter_light_sleep(void);

/* Color conversion helpers */
void ls_hsv_to_rgb(uint16_t h, uint8_t s, uint8_t v, uint8_t *r, uint8_t *g, uint8_t *b);
void ls_rgb_to_hsv(uint8_t r, uint8_t g, uint8_t b, uint16_t *h, uint8_t *s, uint8_t *v);
void ls_hsv_to_hex(uint16_t h, uint8_t s, uint8_t v, char *buf, size_t len);
bool ls_hex_to_hsv(const char *hex, uint16_t *h, uint8_t *s, uint8_t *v);

#ifdef __cplusplus
}
#endif
