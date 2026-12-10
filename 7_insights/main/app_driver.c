/*
   This example code is in the Public Domain (or CC0 licensed, at your option.)

   Unless required by applicable law or agreed to in writing, this
   software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
   CONDITIONS OF ANY KIND, either express or implied.
*/

#include <stdio.h>
#include "esp_log.h"
#include "sdkconfig.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "iot_button.h"
#include <app_reset.h>

#include <esp_rmaker_core.h>
#include <esp_rmaker_standard_types.h>
#include <esp_rmaker_standard_params.h>
#include <esp_rmaker_utils.h>

#include <led_indicator.h>
#include <led_indicator_strips.h>
#include <led_convert.h>
#include "esp_diagnostics_variables.h"
#include "esp_insights.h"

#include DEVELOPMENT_BOARD
#include "app_priv.h"

extern esp_rmaker_device_t *light_device;

#ifndef WS2812_LED_GPIO
#define WS2812_LED_GPIO       8   
#endif
#ifndef WS2812_LED_COUNT
#define WS2812_LED_COUNT      8 
#endif

#ifndef DEFAULT_SATURATION
#define DEFAULT_SATURATION    100
#endif
#ifndef DEFAULT_POWER
#define DEFAULT_POWER         true
#endif

#define WIFI_RESET_BUTTON_TIMEOUT       3
#define FACTORY_RESET_BUTTON_TIMEOUT    10
#define REBOOT_DELAY                    2

static const char *TAG = "app_driver";

static uint16_t g_hue = DEFAULT_HUE;
static uint16_t g_saturation = DEFAULT_SATURATION;
static uint16_t g_value = DEFAULT_BRIGHTNESS;
static bool g_power = DEFAULT_POWER;

static led_indicator_handle_t g_led_indicator = NULL;

static esp_err_t app_light_apply_hsv(uint32_t hue, uint32_t saturation, uint32_t brightness)
{
    uint16_t hue_359 = hue % 360;
    uint16_t sat_255 = (saturation * 255) / 100;
    uint16_t val_255 = (brightness * 255) / 100;

    for (uint16_t i = 0; i < WS2812_LED_COUNT; i++) {
        uint16_t led_hue = (hue_359 + (360U * i) / WS2812_LED_COUNT) % 360;
        esp_err_t err = led_indicator_set_hsv(g_led_indicator, SET_IHSV(i, led_hue, sat_255, val_255));
        if (err != ESP_OK) return err;
    }
    return ESP_OK;
}

esp_err_t app_light_set_led(uint32_t hue, uint32_t saturation, uint32_t brightness)
{
    if (!g_power) {
        g_power = true;
        app_pm_lock_acquire();
        if (light_device) {
            esp_rmaker_param_update_and_report(
                    esp_rmaker_device_get_param_by_type(light_device, ESP_RMAKER_PARAM_POWER),
                    esp_rmaker_bool(g_power));
        }
    }
    if (!g_led_indicator) return ESP_ERR_INVALID_STATE;
    
    return app_light_apply_hsv(hue, saturation, brightness);
}

esp_err_t app_light_set_power(bool power)
{
    g_power = power;
    if (power) {
        // PM Lock: Tang xung hoac giu xung cao khi bat den
        app_pm_lock_acquire();
    } else {
        // PM Release: Cho phep chip ha xung / light sleep khi tat den de tiet kiem dien
        app_pm_lock_release();
    }
#if CONFIG_DIAG_ENABLE_VARIABLES
    esp_diag_variable_add_str("light_power", power ? "ON" : "OFF");
    esp_insights_send_data();
#endif
    if (!g_led_indicator) return ESP_ERR_INVALID_STATE;
    
    return app_light_apply_hsv(g_hue, g_saturation, power ? g_value : 0);
}

esp_err_t app_light_init(void)
{
    led_indicator_strips_config_t strips_config = {
        .led_strip_cfg = {
            .strip_gpio_num = WS2812_LED_GPIO,
            .max_leds = WS2812_LED_COUNT,
            .led_model = LED_MODEL_WS2812, 
            .flags.invert_out = false,
        },
        .led_strip_driver = LED_STRIP_RMT,
        .led_strip_rmt_cfg = {
            .clk_src = RMT_CLK_SRC_DEFAULT,
            .resolution_hz = 10 * 1000 * 1000, 
            .flags.with_dma = false,
        },
    };

    led_indicator_config_t config = {
        .blink_lists = NULL,
        .blink_list_num = 0,
    };

    esp_err_t err = led_indicator_new_strips_device(&config, &strips_config, &g_led_indicator);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create led indicator device: %s", esp_err_to_name(err));
        return err;
    }

    if (g_power) {
        app_pm_lock_acquire();
    }

    return app_light_apply_hsv(g_hue, g_saturation, g_power ? g_value : 0);
}

esp_err_t app_light_set_brightness(uint16_t brightness)
{
    g_value = brightness;
#if CONFIG_DIAG_ENABLE_VARIABLES
    esp_diag_variable_add_uint("brightness", brightness);
    esp_insights_send_data();
#endif
    return app_light_set_led(g_hue, g_saturation, g_value);
}

esp_err_t app_light_set_hue(uint16_t hue)
{
    g_hue = hue;
    return app_light_set_led(g_hue, g_saturation, g_value);
}

esp_err_t app_light_set_saturation(uint16_t saturation)
{
    g_saturation = saturation;
    return app_light_set_led(g_hue, g_saturation, g_value);
}

esp_err_t app_light_set(uint32_t hue, uint32_t saturation, uint32_t brightness)
{
    g_hue = hue;
    g_saturation = saturation;
    g_value = brightness;
    return app_light_set_led(hue, saturation, brightness);
}

static void push_btn_cb(void *arg, void *data)
{
    ESP_LOGI(TAG, "Push button clicked! Toggling light: %s -> %s", g_power ? "ON" : "OFF", !g_power ? "ON" : "OFF");
    app_light_set_power(!g_power);
    ESP_LOGW("ALERT", "User pressed button, light is now %s", g_power ? "ON" : "OFF");
    // Dong bo trang thai len Cloud RainMaker
    if (light_device) {
        esp_rmaker_param_update_and_report(
                esp_rmaker_device_get_param_by_type(light_device, ESP_RMAKER_PARAM_POWER),
                esp_rmaker_bool(g_power));
    }
}

void app_driver_init(void)
{
    app_light_init();
    
    /* Cau hinh nut nhan GPIO 9 va dang ky Wi-Fi reset / Factory reset */
    button_handle_t btn_handle = app_reset_button_create(LIGHT_BUTTON_GPIO, LIGHT_BUTTON_ACTIVE_LEVEL);
    if (btn_handle) {
        iot_button_register_cb(btn_handle, BUTTON_SINGLE_CLICK, NULL, push_btn_cb, NULL);
        app_reset_button_register(btn_handle, WIFI_RESET_BUTTON_TIMEOUT, FACTORY_RESET_BUTTON_TIMEOUT);
    }
}

int IRAM_ATTR app_driver_set_state(bool state)
{
    app_light_set_power(state);
    return ESP_OK;
}

bool app_driver_get_state(void)
{
    return g_power;
}
