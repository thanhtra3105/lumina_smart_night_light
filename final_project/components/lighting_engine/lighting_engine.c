#include "lighting_engine.h"
#include "board_lumina.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "led_strip.h"
#include <math.h>
#include <string.h>

static const char *TAG = "lighting_engine";

#define LIGHTING_TICK_MS 30

static led_strip_handle_t s_strip = NULL;
static SemaphoreHandle_t s_lock = NULL;

static lumina_light_state_t s_target = {
    .power = true,
    .hue = 30,
    .saturation = 85,
    .brightness = 30,
    .cct_kelvin = 3000,
    .use_cct = false,
    .scene = LUMINA_SCENE_NORMAL,
    .path_power = false,
    .path_brightness = 5,
};

/* Current interpolated values (0..10000 fixed-point or float for smooth low-dim) */
static float s_cur_main_bright = 0.0f;
static float s_start_main_bright = 0.0f;
static float s_goal_main_bright = 0.0f;
static int64_t s_main_fade_start_ms = 0;
static uint32_t s_main_fade_dur_ms = 300;

static float s_cur_path_bright = 0.0f;
static float s_start_path_bright = 0.0f;
static float s_goal_path_bright = 0.0f;
static int64_t s_path_fade_start_ms = 0;
static uint32_t s_path_fade_dur_ms = 300;

static float s_cur_hue = 30.0f;
static float s_cur_sat = 85.0f;
static uint16_t s_anim_phase = 0;

/* Gamma 2.2 lookup table for 0..255 */
static uint8_t s_gamma_lut[256];

static void build_gamma_lut(void)
{
    for (int i = 0; i < 256; i++) {
        float norm = (float)i / 255.0f;
        uint8_t val = (uint8_t)(powf(norm, 2.2f) * 255.0f + 0.5f);
        if (i > 0 && val == 0) {
            val = 1; /* Keep minimum visible step at 1% */
        }
        s_gamma_lut[i] = val;
    }
}

static void hsv_to_rgb(float h, float s, float v, uint8_t *r, uint8_t *g, uint8_t *b)
{
    h = fmodf(h, 360.0f);
    if (h < 0.0f) h += 360.0f;
    s = fminf(fmaxf(s, 0.0f), 100.0f) / 100.0f;
    v = fminf(fmaxf(v, 0.0f), 100.0f) / 100.0f;

    float c = v * s;
    float x = c * (1.0f - fabsf(fmodf(h / 60.0f, 2.0f) - 1.0f));
    float m = v - c;
    float rp = 0, gp = 0, bp = 0;

    if (h < 60)       { rp = c; gp = x; bp = 0; }
    else if (h < 120) { rp = x; gp = c; bp = 0; }
    else if (h < 180) { rp = 0; gp = c; bp = x; }
    else if (h < 240) { rp = 0; gp = x; bp = c; }
    else if (h < 300) { rp = x; gp = 0; bp = c; }
    else              { rp = c; gp = 0; bp = x; }

    *r = s_gamma_lut[(uint8_t)((rp + m) * 255.0f)];
    *g = s_gamma_lut[(uint8_t)((gp + m) * 255.0f)];
    *b = s_gamma_lut[(uint8_t)((bp + m) * 255.0f)];
}

static void cct_to_rgb(uint16_t kelvin, float bright_pct, uint8_t *r, uint8_t *g, uint8_t *b)
{
    if (kelvin < 2000) kelvin = 2000;
    if (kelvin > 6500) kelvin = 6500;
    float t = (float)(kelvin - 2000) / 4500.0f; /* 0 = 2000K warm, 1 = 6500K cool */
    float rf = 1.0f;
    float gf = 0.52f + 0.44f * t;
    float bf = 0.14f + 0.86f * t;
    float scale = fminf(fmaxf(bright_pct, 0.0f), 100.0f) / 100.0f;

    *r = s_gamma_lut[(uint8_t)(rf * scale * 255.0f)];
    *g = s_gamma_lut[(uint8_t)(gf * scale * 255.0f)];
    *b = s_gamma_lut[(uint8_t)(bf * scale * 255.0f)];
}

static void schedule_main_fade(float goal_bright, uint32_t fade_ms)
{
    s_start_main_bright = s_cur_main_bright;
    s_goal_main_bright = goal_bright;
    s_main_fade_start_ms = esp_timer_get_time() / 1000;
    s_main_fade_dur_ms = fade_ms;
}

static void schedule_path_fade(float goal_bright, uint32_t fade_ms)
{
    s_start_path_bright = s_cur_path_bright;
    s_goal_path_bright = goal_bright;
    s_path_fade_start_ms = esp_timer_get_time() / 1000;
    s_path_fade_dur_ms = fade_ms;
}

static void update_pm_lock(bool any_led_on)
{
    if (any_led_on) {
        board_pm_lock_acquire();
    } else {
        board_pm_lock_release();
    }
}

static void render_strip(void)
{
    if (!s_strip) return;

    int64_t now_ms = esp_timer_get_time() / 1000;

    if (s_main_fade_dur_ms == 0) {
        s_cur_main_bright = s_goal_main_bright;
    } else {
        float t = (float)(now_ms - s_main_fade_start_ms) / (float)s_main_fade_dur_ms;
        if (t >= 1.0f) {
            s_cur_main_bright = s_goal_main_bright;
        } else if (t > 0.0f) {
            s_cur_main_bright = s_start_main_bright + (s_goal_main_bright - s_start_main_bright) * t;
        }
    }

    if (s_path_fade_dur_ms == 0) {
        s_cur_path_bright = s_goal_path_bright;
    } else {
        float t = (float)(now_ms - s_path_fade_start_ms) / (float)s_path_fade_dur_ms;
        if (t >= 1.0f) {
            s_cur_path_bright = s_goal_path_bright;
        } else if (t > 0.0f) {
            s_cur_path_bright = s_start_path_bright + (s_goal_path_bright - s_start_path_bright) * t;
        }
    }

    /* Smoothly slew hue and saturation */
    s_cur_hue += ((float)s_target.hue - s_cur_hue) * 0.25f;
    s_cur_sat += ((float)s_target.saturation - s_cur_sat) * 0.25f;
    s_anim_phase = (s_anim_phase + 2) % 360;

    bool any_on = (s_cur_main_bright > 0.05f) || (s_cur_path_bright > 0.05f);
    update_pm_lock(any_on);

    if (!any_on) {
        led_strip_clear(s_strip);
        return;
    }

    for (int i = 0; i < LUMINA_LED_STRIP_COUNT; i++) {
        uint8_t r = 0, g = 0, b = 0;

        if (s_cur_main_bright > 0.05f) {
            switch (s_target.scene) {
            case LUMINA_SCENE_RAINBOW: {
                float px_hue = fmodf((float)s_anim_phase + (360.0f * i) / LUMINA_LED_STRIP_COUNT, 360.0f);
                hsv_to_rgb(px_hue, 100.0f, s_cur_main_bright, &r, &g, &b);
                break;
            }
            case LUMINA_SCENE_RELAX: {
                float breath = 0.65f + 0.35f * sinf((float)s_anim_phase * 3.14159f / 180.0f);
                hsv_to_rgb(24.0f, 90.0f, s_cur_main_bright * breath, &r, &g, &b);
                break;
            }
            case LUMINA_SCENE_WARM_NIGHT:
                cct_to_rgb(2400, s_cur_main_bright, &r, &g, &b);
                break;
            case LUMINA_SCENE_READING:
                cct_to_rgb(4500, s_cur_main_bright, &r, &g, &b);
                break;
            case LUMINA_SCENE_NIGHT_PATH:
                if (i < LUMINA_PATH_LED_COUNT) {
                    hsv_to_rgb(28.0f, 95.0f, s_cur_main_bright, &r, &g, &b);
                }
                break;
            case LUMINA_SCENE_NORMAL:
            default:
                if (s_target.use_cct) {
                    cct_to_rgb(s_target.cct_kelvin, s_cur_main_bright, &r, &g, &b);
                } else {
                    hsv_to_rgb(s_cur_hue, s_cur_sat, s_cur_main_bright, &r, &g, &b);
                }
                break;
            }
        } else if (s_cur_path_bright > 0.05f && i < LUMINA_PATH_LED_COUNT) {
            /* Warm amber low-glare path light */
            hsv_to_rgb(28.0f, 95.0f, s_cur_path_bright, &r, &g, &b);
        }

        led_strip_set_pixel(s_strip, i, r, g, b);
    }
    led_strip_refresh(s_strip);
}

static void lighting_task(void *arg)
{
    while (1) {
        if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(50)) == pdTRUE) {
            render_strip();
            xSemaphoreGive(s_lock);
        }
        vTaskDelay(pdMS_TO_TICKS(LIGHTING_TICK_MS));
    }
}

esp_err_t lighting_engine_init(const lumina_light_state_t *initial_state)
{
    build_gamma_lut();
    s_lock = xSemaphoreCreateMutex();
    if (!s_lock) return ESP_ERR_NO_MEM;

    if (initial_state) {
        s_target = *initial_state;
        s_cur_hue = (float)s_target.hue;
        s_cur_sat = (float)s_target.saturation;
    }

    led_strip_config_t strip_config = {
        .strip_gpio_num = LUMINA_LED_STRIP_GPIO,
        .max_leds = LUMINA_LED_STRIP_COUNT,
        .led_model = LED_MODEL_WS2812,
        .flags.invert_out = false,
    };
    led_strip_rmt_config_t rmt_config = {
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 10 * 1000 * 1000,
        .flags.with_dma = false,
    };
    esp_err_t err = led_strip_new_rmt_device(&strip_config, &rmt_config, &s_strip);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "led_strip_new_rmt_device failed: %s", esp_err_to_name(err));
        return err;
    }

    schedule_main_fade(s_target.power ? (float)s_target.brightness : 0.0f, 300);
    schedule_path_fade(s_target.path_power ? (float)s_target.path_brightness : 0.0f, 300);

    xTaskCreate(lighting_task, "lighting_task", 3072, NULL, 5, NULL);
    ESP_LOGI(TAG, "Lighting engine initialized on GPIO%d (%d LEDs)",
             LUMINA_LED_STRIP_GPIO, LUMINA_LED_STRIP_COUNT);
    return ESP_OK;
}

esp_err_t lighting_engine_set_power(bool power, uint32_t fade_ms)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_target.power = power;
    schedule_main_fade(power ? (float)s_target.brightness : 0.0f, fade_ms);
    xSemaphoreGive(s_lock);
    return ESP_OK;
}

esp_err_t lighting_engine_set_hsv(uint16_t hue, uint8_t sat, uint8_t bright, uint32_t fade_ms)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_target.hue = hue % 360;
    s_target.saturation = sat > 100 ? 100 : sat;
    s_target.brightness = bright > 100 ? 100 : bright;
    s_target.use_cct = false;
    s_target.scene = LUMINA_SCENE_NORMAL;
    s_target.power = (bright > 0);
    schedule_main_fade(s_target.power ? (float)s_target.brightness : 0.0f, fade_ms);
    xSemaphoreGive(s_lock);
    return ESP_OK;
}

esp_err_t lighting_engine_set_brightness(uint8_t bright, uint32_t fade_ms)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_target.brightness = bright > 100 ? 100 : bright;
    s_target.power = (bright > 0);
    schedule_main_fade(s_target.power ? (float)s_target.brightness : 0.0f, fade_ms);
    xSemaphoreGive(s_lock);
    return ESP_OK;
}

esp_err_t lighting_engine_set_cct(uint16_t kelvin, uint32_t fade_ms)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_target.cct_kelvin = kelvin;
    s_target.use_cct = true;
    s_target.scene = LUMINA_SCENE_NORMAL;
    if (!s_target.power) {
        s_target.power = true;
    }
    schedule_main_fade((float)s_target.brightness, fade_ms);
    xSemaphoreGive(s_lock);
    return ESP_OK;
}

esp_err_t lighting_engine_set_scene(lumina_scene_t scene, uint32_t fade_ms)
{
    if (scene >= LUMINA_SCENE_MAX) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_target.scene = scene;
    s_target.power = true;
    if (s_target.brightness == 0) {
        s_target.brightness = 25;
    }
    schedule_main_fade((float)s_target.brightness, fade_ms);
    xSemaphoreGive(s_lock);
    return ESP_OK;
}

esp_err_t lighting_engine_set_scene_by_name(const char *name, uint32_t fade_ms)
{
    if (!name) return ESP_ERR_INVALID_ARG;
    for (int i = 0; i < LUMINA_SCENE_MAX; i++) {
        if (strcasecmp(name, lighting_engine_scene_to_str((lumina_scene_t)i)) == 0) {
            return lighting_engine_set_scene((lumina_scene_t)i, fade_ms);
        }
    }
    return ESP_ERR_NOT_FOUND;
}

esp_err_t lighting_engine_set_path(bool power, uint8_t brightness, uint32_t fade_ms)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_target.path_power = power;
    if (brightness > 0) {
        s_target.path_brightness = brightness > 20 ? 20 : brightness;
    }
    schedule_path_fade(power ? (float)s_target.path_brightness : 0.0f, fade_ms);
    xSemaphoreGive(s_lock);
    return ESP_OK;
}

esp_err_t lighting_engine_start_sleep_fade(uint32_t duration_ms, uint8_t target_brightness)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_target.use_cct = true;
    s_target.cct_kelvin = 2400;
    s_target.scene = LUMINA_SCENE_NORMAL;
    s_target.power = (target_brightness > 0);
    s_target.brightness = target_brightness;
    schedule_main_fade((float)target_brightness, duration_ms);
    xSemaphoreGive(s_lock);
    return ESP_OK;
}

esp_err_t lighting_engine_apply_sunrise(uint8_t brightness, float warm_ratio)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_target.power = (brightness > 0);
    s_target.brightness = brightness > 100 ? 100 : brightness;
    s_target.use_cct = true;
    s_target.scene = LUMINA_SCENE_NORMAL;
    /* warm_ratio: 1.0 -> 2200K, 0.0 -> 5000K */
    s_target.cct_kelvin = (uint16_t)(5000.0f - warm_ratio * 2800.0f);
    schedule_main_fade((float)s_target.brightness, 150);
    xSemaphoreGive(s_lock);
    return ESP_OK;
}

void lighting_engine_get_state(lumina_light_state_t *out_state)
{
    if (!out_state) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *out_state = s_target;
    xSemaphoreGive(s_lock);
}

const char *lighting_engine_scene_to_str(lumina_scene_t scene)
{
    switch (scene) {
    case LUMINA_SCENE_NORMAL:     return "Normal";
    case LUMINA_SCENE_WARM_NIGHT: return "Warm Night";
    case LUMINA_SCENE_READING:    return "Reading";
    case LUMINA_SCENE_RELAX:      return "Relax";
    case LUMINA_SCENE_RAINBOW:    return "Rainbow";
    case LUMINA_SCENE_NIGHT_PATH: return "Night Path";
    default:                      return "Normal";
    }
}
