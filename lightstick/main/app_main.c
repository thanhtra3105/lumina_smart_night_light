#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_ota_ops.h"
#include "esp_rmaker_common_events.h"
#include "esp_system.h"
#include "iot_button.h"
#include "app_reset.h"
#include "sdkconfig.h"

#include "app_priv.h"
#include "app_storage.h"
#include "app_wifi.h"
#include "audio_i2s.h"
#include "battery_adc.h"
#include "ble_proximity.h"
#include "event_broadcast.h"
#include "insights_adapter.h"
#include "led_strip_driver.h"
#include "mode_manager.h"
#include "mpu6050_shake.h"
#include "rainmaker_adapter.h"
#include "settings_store.h"

static const char *TAG = "lightstick_main";
static volatile bool s_wifi_got_ip = false;
static volatile bool s_rmaker_mqtt_connected = false;
static bool s_insights_wifi_notified = false;
static bool s_ble_started = false;

static void on_got_ip(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    s_wifi_got_ip = true;
}

static void on_rmaker_common_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (id == RMAKER_MQTT_EVENT_CONNECTED) {
        s_rmaker_mqtt_connected = true;
        ESP_LOGI(TAG, "RainMaker MQTT connected");
    }
}

static void allow_ble_proximity_once(void)
{
    if (s_ble_started) return;
    s_ble_started = true;

    ble_proximity_allow_init();

    ls_settings_t cfg;
    mode_manager_get_settings(&cfg);
    if (cfg.power && cfg.control_mode == LS_MODE_PROXIMITY && cfg.proximity_enabled) {
        ble_proximity_set_active(true, cfg.proximity_threshold);
    }
}

#define WIFI_RESET_BUTTON_TIMEOUT    3
#define FACTORY_RESET_BUTTON_TIMEOUT 10

static void btn_mode_single_click_cb(void *arg, void *data)
{
    mpu6050_reset_inactivity();
    if (mode_manager_is_sleeping()) {
        mode_manager_set_sleeping(false);
        ESP_LOGI(TAG, "Woke up from Auto Light Sleep via GPIO%d", CONFIG_LIGHTSTICK_BUTTON_GPIO);
        return;
    }
    mode_manager_cycle_mode();
}

static void btn_action_single_click_cb(void *arg, void *data)
{
    mpu6050_reset_inactivity();
    if (mode_manager_is_sleeping()) {
        mode_manager_set_sleeping(false);
        return;
    }
    mode_manager_on_action_button();
}

static void btn_action_double_click_cb(void *arg, void *data)
{
    mpu6050_reset_inactivity();
    if (mode_manager_is_sleeping()) {
        mode_manager_set_sleeping(false);
        return;
    }
    mode_manager_set_power(!mode_manager_get_power());
}

static void init_buttons(void)
{
    /* GPIO9: Mode cycle + Wi-Fi/Factory reset */
    button_handle_t mode_btn = app_reset_button_create(CONFIG_LIGHTSTICK_BUTTON_GPIO, 0);
    if (mode_btn) {
        iot_button_register_cb(mode_btn, BUTTON_SINGLE_CLICK, NULL, btn_mode_single_click_cb, NULL);
        app_reset_button_register(mode_btn, WIFI_RESET_BUTTON_TIMEOUT, FACTORY_RESET_BUTTON_TIMEOUT);
        ESP_LOGI(TAG, "Mode button GPIO%d ready (1x: cycle mode, 3s: Wi-Fi reset, 10s: factory)",
                 CONFIG_LIGHTSTICK_BUTTON_GPIO);
    }

    /* GPIO10: Mode Action button (1x: preset color / action, 2x: Power toggle) */
    button_handle_t action_btn = app_reset_button_create(CONFIG_LIGHTSTICK_ACTION_BUTTON_GPIO, 0);
    if (action_btn) {
        iot_button_register_cb(action_btn, BUTTON_SINGLE_CLICK, NULL, btn_action_single_click_cb, NULL);
        iot_button_register_cb(action_btn, BUTTON_DOUBLE_CLICK, NULL, btn_action_double_click_cb, NULL);
        ESP_LOGI(TAG, "Action button GPIO%d ready (1x: preset color/action, 2x: Power)",
                 CONFIG_LIGHTSTICK_ACTION_BUTTON_GPIO);
    }
}

static void validate_ota_image(void)
{
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t ota_state;
    if (esp_ota_get_state_partition(running, &ota_state) == ESP_OK) {
        if (ota_state == ESP_OTA_IMG_PENDING_VERIFY) {
            ESP_LOGI(TAG, "OTA image pending verify -> marking valid");
            esp_ota_mark_app_valid_cancel_rollback();
        }
    }
}

void app_main(void)
{
    /* Reduce verbose component logs to lower CPU/UART overhead */
    esp_log_level_set("NimBLE", ESP_LOG_WARN);
    esp_log_level_set("wifi", ESP_LOG_WARN);
    esp_log_level_set("heap_metrics", ESP_LOG_WARN);
    esp_log_level_set("wifi_metrics", ESP_LOG_WARN);

    ESP_LOGI(TAG, "=== Smart Lightstick ESP32-C3 MVP Starting ===");

    app_storage_init();
    ESP_ERROR_CHECK(app_pm_init());
    ESP_ERROR_CHECK(led_strip_driver_init());
    ESP_ERROR_CHECK(mode_manager_init());
    battery_adc_init();
    audio_i2s_init();
    mpu6050_shake_init();
    init_buttons();

    app_wifi_init();
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &on_got_ip, NULL);
    esp_event_handler_register(RMAKER_COMMON_EVENT, RMAKER_MQTT_EVENT_CONNECTED, &on_rmaker_common_event, NULL);
    ESP_ERROR_CHECK(rainmaker_adapter_init_and_start());

    esp_err_t wifi_err = app_wifi_start(POP_TYPE_RANDOM);
    if (wifi_err != ESP_OK) {
        ESP_LOGW(TAG, "Wi-Fi not connected (%s); offline modes (Manual/Proximity) remain active",
                 esp_err_to_name(wifi_err));
        allow_ble_proximity_once();
    } else {
        /* Wait for RainMaker MQTT + Node Association to finish cleanly before
         * allowing on-demand NimBLE Proximity (prevents BLE/RAM conflict during TLS) */
        ESP_LOGI(TAG, "Wi-Fi connected; waiting for RainMaker MQTT association...");
        for (int wait = 0; wait < 20 && !s_rmaker_mqtt_connected; wait++) {
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
        insights_adapter_on_wifi_ready();
        s_insights_wifi_notified = true;
        event_broadcast_start();
        allow_ble_proximity_once();
    }

    validate_ota_image();

    uint32_t loop_cnt = 0;
    int last_reported_batt = -1;
    while (1) {
        if (s_wifi_got_ip && !s_insights_wifi_notified) {
            insights_adapter_on_wifi_ready();
            event_broadcast_start();
            s_insights_wifi_notified = true;
        }
        char active_hex[8];
        mode_manager_get_active_color_hex(active_hex, sizeof(active_hex));
        const char *mode_str = mode_manager_mode_to_str(mode_manager_get_mode());
        uint8_t batt_pct = battery_adc_get_pct();

        // ESP_LOGI(TAG, "Status: mode=%s color=%s batt=%dmV (%u%%) free_heap=%lu min_heap=%lu",
        //          mode_str, active_hex, battery_adc_get_mv(), batt_pct,
        //          (unsigned long)esp_get_free_heap_size(),
        //          (unsigned long)esp_get_minimum_free_heap_size());

        int diff_batt = (int)batt_pct - last_reported_batt;
        if (diff_batt < 0) diff_batt = -diff_batt;
        if (s_rmaker_mqtt_connected &&
            (last_reported_batt < 0 || diff_batt >= 2 || (loop_cnt % 6 == 0))) {
            rainmaker_adapter_update_battery(batt_pct);
            last_reported_batt = (int)batt_pct;
        }

        /* Report to ESP Insights every 60s to avoid exhausting RainMaker MQTT budget */
        if (s_rmaker_mqtt_connected && (loop_cnt % 6 == 0)) {
            insights_adapter_report_periodic(mode_str, active_hex);
        }
        loop_cnt++;
        vTaskDelay(pdMS_TO_TICKS(10000));
    }
}
