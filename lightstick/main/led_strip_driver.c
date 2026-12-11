#include "led_strip_driver.h"

#include <math.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "esp_log.h"
#include "led_strip.h"
#include "sdkconfig.h"

static const char *TAG = "led_driver";

static led_strip_handle_t s_strip = NULL;
static SemaphoreHandle_t s_state_mutex = NULL;
static float s_music_flash = 0.0f;
static uint16_t s_music_hue_base = 0;
static led_render_state_t s_state = {
    .power = true,
    .hue = 180,
    .saturation = 100,
    .brightness = 25,
    .pattern = LED_PATTERN_SOLID,
    .audio_level = 0,
};

void ls_hsv_to_rgb(uint16_t h, uint8_t s, uint8_t v, uint8_t *r, uint8_t *g, uint8_t *b)
{
    h %= 360;
    if (s > 100) s = 100;
    if (v > 100) v = 100;

    uint32_t rgb_max = (uint32_t)v * 255 / 100;
    uint32_t rgb_min = rgb_max * (100 - s) / 100;
    uint32_t i = h / 60;
    uint32_t diff = h % 60;
    uint32_t rgb_adj = (rgb_max - rgb_min) * diff / 60;

    switch (i) {
    case 0:
        *r = rgb_max;
        *g = rgb_min + rgb_adj;
        *b = rgb_min;
        break;
    case 1:
        *r = rgb_max - rgb_adj;
        *g = rgb_max;
        *b = rgb_min;
        break;
    case 2:
        *r = rgb_min;
        *g = rgb_max;
        *b = rgb_min + rgb_adj;
        break;
    case 3:
        *r = rgb_min;
        *g = rgb_max - rgb_adj;
        *b = rgb_max;
        break;
    case 4:
        *r = rgb_min + rgb_adj;
        *g = rgb_min;
        *b = rgb_max;
        break;
    default:
        *r = rgb_max;
        *g = rgb_min;
        *b = rgb_max - rgb_adj;
        break;
    }
}

void ls_rgb_to_hsv(uint8_t r, uint8_t g, uint8_t b, uint16_t *h, uint8_t *s, uint8_t *v)
{
    uint8_t max_c = r > g ? (r > b ? r : b) : (g > b ? g : b);
    uint8_t min_c = r < g ? (r < b ? r : b) : (g < b ? g : b);
    uint8_t delta = max_c - min_c;

    *v = (uint8_t)((uint32_t)max_c * 100 / 255);
    if (max_c == 0 || delta == 0) {
        *s = 0;
        *h = 0;
        return;
    }
    *s = (uint8_t)((uint32_t)delta * 100 / max_c);

    int hue = 0;
    if (max_c == r) {
        hue = 60 * ((int)g - (int)b) / (int)delta;
    } else if (max_c == g) {
        hue = 120 + 60 * ((int)b - (int)r) / (int)delta;
    } else {
        hue = 240 + 60 * ((int)r - (int)g) / (int)delta;
    }
    if (hue < 0) hue += 360;
    *h = (uint16_t)(hue % 360);
}

void ls_hsv_to_hex(uint16_t h, uint8_t s, uint8_t v, char *buf, size_t len)
{
    uint8_t r, g, b;
    ls_hsv_to_rgb(h, s, v > 0 ? v : 100, &r, &g, &b);
    snprintf(buf, len, "#%02X%02X%02X", r, g, b);
}

bool ls_hex_to_hsv(const char *hex, uint16_t *h, uint8_t *s, uint8_t *v)
{
    if (!hex) return false;
    if (hex[0] == '#') hex++;
    if (strlen(hex) != 6) return false;
    char *endptr = NULL;
    uint32_t val = strtoul(hex, &endptr, 16);
    if (endptr == hex || *endptr != '\0') return false;
    uint8_t r = (val >> 16) & 0xFF;
    uint8_t g = (val >> 8) & 0xFF;
    uint8_t b = val & 0xFF;
    ls_rgb_to_hsv(r, g, b, h, s, v);
    return true;
}

static uint8_t apply_brightness_cap(uint8_t brightness)
{
    if (brightness > 100) brightness = 100;
    return (uint8_t)(((uint32_t)brightness * CONFIG_LIGHTSTICK_MAX_BRIGHTNESS_PCT) / 100);
}

static void render_frame(const led_render_state_t *st, uint32_t tick)
{
    if (!s_strip) return;

    if (!st->power || st->brightness == 0) {
        led_strip_clear(s_strip);
        return;
    }

    uint8_t capped_v = apply_brightness_cap(st->brightness);
    uint8_t r = 0, g = 0, b = 0;

    uint16_t active_hue = st->hue;
    uint8_t active_sat = st->saturation;
    uint32_t anim_ms = tick * 33U;

    bool is_event_pattern = (st->pattern == LED_PATTERN_SOLID || st->pattern == LED_PATTERN_BREATHE ||
                             st->pattern == LED_PATTERN_RAINBOW || st->pattern == LED_PATTERN_PULSE);
    if (is_event_pattern && st->sequence_start_ms > 0) {
        struct timeval tv;
        gettimeofday(&tv, NULL);
        if (tv.tv_sec > 1700000000L) {
            int64_t now_epoch_ms = (int64_t)tv.tv_sec * 1000LL + (tv.tv_usec / 1000LL);
            int64_t elapsed_ms = now_epoch_ms - st->sequence_start_ms;
            if (elapsed_ms < 0) elapsed_ms = 0;
            anim_ms = (uint32_t)(elapsed_ms % 86400000LL);
        }
    }

    if (st->sequence_count > 1 && st->sequence_interval_ms >= 200 && is_event_pattern) {
        uint32_t idx = (anim_ms / st->sequence_interval_ms) % st->sequence_count;
        active_hue = st->sequence_colors[idx].h;
        active_sat = st->sequence_colors[idx].s;
    }

    switch (st->pattern) {
    case LED_PATTERN_SOLID:
        ls_hsv_to_rgb(active_hue, active_sat, capped_v, &r, &g, &b);
        for (int i = 0; i < CONFIG_LIGHTSTICK_LED_COUNT; i++) {
            led_strip_set_pixel(s_strip, i, r, g, b);
        }
        break;

    case LED_PATTERN_BREATHE: {
        float phase = (anim_ms % 2640U) / 2640.0f;
        float wave = 0.25f + 0.75f * (0.5f - 0.5f * cosf(phase * 2.0f * (float)M_PI));
        uint8_t v = (uint8_t)(capped_v * wave);
        ls_hsv_to_rgb(active_hue, active_sat, v, &r, &g, &b);
        for (int i = 0; i < CONFIG_LIGHTSTICK_LED_COUNT; i++) {
            led_strip_set_pixel(s_strip, i, r, g, b);
        }
        break;
    }

    case LED_PATTERN_RAINBOW: {
        uint16_t base_hue = (uint16_t)((anim_ms / 8U) % 360U);
        for (int i = 0; i < CONFIG_LIGHTSTICK_LED_COUNT; i++) {
            uint16_t led_h = (base_hue + (360 * i) / CONFIG_LIGHTSTICK_LED_COUNT) % 360;
            ls_hsv_to_rgb(led_h, active_sat, capped_v, &r, &g, &b);
            led_strip_set_pixel(s_strip, i, r, g, b);
        }
        break;
    }

    case LED_PATTERN_PULSE: {
        uint32_t step = (anim_ms / 33U) % 30U;
        uint8_t v = (step < 6) ? capped_v : (uint8_t)(capped_v * 0.15f);
        ls_hsv_to_rgb(active_hue, active_sat, v, &r, &g, &b);
        for (int i = 0; i < CONFIG_LIGHTSTICK_LED_COUNT; i++) {
            led_strip_set_pixel(s_strip, i, r, g, b);
        }
        break;
    }

    case LED_PATTERN_PROXIMITY_SEARCH: {
        /* Gentle scanner chase while waiting for peer */
        int active_idx = (tick / 3) % CONFIG_LIGHTSTICK_LED_COUNT;
        for (int i = 0; i < CONFIG_LIGHTSTICK_LED_COUNT; i++) {
            uint8_t v = (i == active_idx) ? capped_v : (uint8_t)(capped_v / 6);
            ls_hsv_to_rgb(st->hue, st->saturation, v, &r, &g, &b);
            led_strip_set_pixel(s_strip, i, r, g, b);
        }
        break;
    }

    case LED_PATTERN_PROXIMITY_PAIRED: {
        float phase = (tick % 40) / 40.0f;
        float wave = 0.6f + 0.4f * sinf(phase * 2.0f * (float)M_PI);
        uint8_t v = (uint8_t)(capped_v * wave);
        ls_hsv_to_rgb(st->hue, st->saturation, v, &r, &g, &b);
        for (int i = 0; i < CONFIG_LIGHTSTICK_LED_COUNT; i++) {
            led_strip_set_pixel(s_strip, i, r, g, b);
        }
        break;
    }

    case LED_PATTERN_MUSIC_SYNC: {
        float lit = (st->audio_level / 100.0f) * (float)CONFIG_LIGHTSTICK_LED_COUNT;
        uint8_t sat = (uint8_t)(100.0f - s_music_flash * 58.0f);
        if (sat > 100) sat = 100;

        for (int i = 0; i < CONFIG_LIGHTSTICK_LED_COUNT; i++) {
            float b_frac = lit - (float)i;
            if (b_frac <= 0.01f) {
                led_strip_set_pixel(s_strip, i, 0, 0, 0);
            } else {
                if (b_frac > 1.0f) b_frac = 1.0f;
                /* Smooth perceptual gamma curve */
                float gamma_b = b_frac * b_frac;
                uint8_t v_led = (uint8_t)((float)capped_v * gamma_b);
                uint16_t led_h = (s_music_hue_base + (uint16_t)(i * (180 / CONFIG_LIGHTSTICK_LED_COUNT))) % 360;
                ls_hsv_to_rgb(led_h, sat, v_led, &r, &g, &b);
                led_strip_set_pixel(s_strip, i, r, g, b);
            }
        }
        s_music_flash *= 0.80f;
        s_music_hue_base = (s_music_hue_base + 1) % 360;
        break;
    }
    }

    led_strip_refresh(s_strip);
}

static void led_render_task(void *arg)
{
    uint32_t tick = 0;
    led_render_state_t local_state;
    while (1) {
        if (xSemaphoreTake(s_state_mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
            local_state = s_state;
            xSemaphoreGive(s_state_mutex);
            render_frame(&local_state, tick++);
        }
        vTaskDelay(pdMS_TO_TICKS(33)); /* ~30 FPS to avoid starving Wi-Fi/BLE coexistence */
    }
}

esp_err_t led_strip_driver_init(void)
{
    s_state_mutex = xSemaphoreCreateMutex();
    if (!s_state_mutex) return ESP_ERR_NO_MEM;

    led_strip_config_t strip_config = {
        .strip_gpio_num = CONFIG_LIGHTSTICK_LED_GPIO,
        .max_leds = CONFIG_LIGHTSTICK_LED_COUNT,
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

    led_strip_clear(s_strip);
    xTaskCreate(led_render_task, "led_render", 3072, NULL, 4, NULL);
    ESP_LOGI(TAG, "WS2812 initialized on GPIO%d (%d LEDs, max cap %d%%)",
             CONFIG_LIGHTSTICK_LED_GPIO, CONFIG_LIGHTSTICK_LED_COUNT, CONFIG_LIGHTSTICK_MAX_BRIGHTNESS_PCT);
    return ESP_OK;
}

void led_strip_driver_set_state(const led_render_state_t *state)
{
    if (!state || !s_state_mutex) return;
    if (xSemaphoreTake(s_state_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        uint8_t prev_audio = s_state.audio_level;
        s_state = *state;
        if (state->pattern == LED_PATTERN_MUSIC_SYNC && state->audio_level == 0) {
            s_state.audio_level = prev_audio;
        }
        xSemaphoreGive(s_state_mutex);
    }
}

void led_strip_driver_set_audio_level(uint8_t level, bool beat)
{
    if (!s_state_mutex) return;
    if (xSemaphoreTake(s_state_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        s_state.audio_level = level;
        if (beat) {
            s_music_flash = 0.80f;
            s_music_hue_base = (s_music_hue_base + 22) % 360;
        }
        xSemaphoreGive(s_state_mutex);
    }
}
