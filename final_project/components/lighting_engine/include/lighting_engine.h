#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    LUMINA_SCENE_NORMAL = 0,
    LUMINA_SCENE_WARM_NIGHT,
    LUMINA_SCENE_READING,
    LUMINA_SCENE_RELAX,
    LUMINA_SCENE_RAINBOW,
    LUMINA_SCENE_NIGHT_PATH,
    LUMINA_SCENE_MAX
} lumina_scene_t;

typedef struct {
    bool power;
    uint16_t hue;           /* 0 - 359 */
    uint8_t saturation;     /* 0 - 100 */
    uint8_t brightness;     /* 0 - 100 */
    uint16_t cct_kelvin;    /* 2700 - 6500 */
    bool use_cct;           /* true: use cct_kelvin, false: use HSV */
    lumina_scene_t scene;

    bool path_power;
    uint8_t path_brightness; /* 1 - 20 */
} lumina_light_state_t;

esp_err_t lighting_engine_init(const lumina_light_state_t *initial_state);

esp_err_t lighting_engine_set_power(bool power, uint32_t fade_ms);
esp_err_t lighting_engine_set_hsv(uint16_t hue, uint8_t sat, uint8_t bright, uint32_t fade_ms);
esp_err_t lighting_engine_set_brightness(uint8_t bright, uint32_t fade_ms);
esp_err_t lighting_engine_set_cct(uint16_t kelvin, uint32_t fade_ms);
esp_err_t lighting_engine_set_scene(lumina_scene_t scene, uint32_t fade_ms);
esp_err_t lighting_engine_set_scene_by_name(const char *name, uint32_t fade_ms);

esp_err_t lighting_engine_set_path(bool power, uint8_t brightness, uint32_t fade_ms);

/* Direct sunrise / sleep fade helpers */
esp_err_t lighting_engine_start_sleep_fade(uint32_t duration_ms, uint8_t target_brightness);
esp_err_t lighting_engine_apply_sunrise(uint8_t brightness, float warm_ratio);

void lighting_engine_get_state(lumina_light_state_t *out_state);
const char *lighting_engine_scene_to_str(lumina_scene_t scene);

#ifdef __cplusplus
}
#endif
