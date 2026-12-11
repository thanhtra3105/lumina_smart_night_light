#include "insights_adapter.h"

#include "esp_log.h"
#include "esp_system.h"
#include "sdkconfig.h"

#include "app_insights.h"
#include "esp_diagnostics.h"
#include "esp_diagnostics_network_variables.h"
#include "esp_diagnostics_variables.h"
#include "esp_insights.h"

#include "app_priv.h"

static const char *TAG = "insights_adp";

static uint32_t s_ble_pair_ok = 0;
static uint32_t s_ble_pair_fail = 0;

void insights_adapter_init(void)
{
    app_insights_enable();
    esp_diag_log_hook_enable(ESP_DIAG_LOG_TYPE_ERROR | ESP_DIAG_LOG_TYPE_WARNING | ESP_DIAG_LOG_TYPE_EVENT);

#if CONFIG_DIAG_ENABLE_VARIABLES
    esp_diag_variable_register("lightstick", "control_mode", "Control Mode", "Lightstick", ESP_DIAG_DATA_TYPE_STR);
    esp_diag_variable_register("lightstick", "active_color", "Active Color", "Lightstick", ESP_DIAG_DATA_TYPE_STR);
    esp_diag_variable_register("lightstick", "min_heap", "Min Free Heap", "Lightstick", ESP_DIAG_DATA_TYPE_UINT);
    esp_diag_variable_add_unit("min_heap", "bytes");

    esp_diag_variable_register("ble", "ble_pair_ok", "BLE Pair Success", "BLE.Proximity", ESP_DIAG_DATA_TYPE_UINT);
    esp_diag_variable_register("ble", "ble_pair_fail", "BLE Pair Timeout/Fail", "BLE.Proximity", ESP_DIAG_DATA_TYPE_UINT);
    esp_diag_variable_register("ble", "ble_last_rssi", "BLE Last RSSI", "BLE.Proximity", ESP_DIAG_DATA_TYPE_INT);
    esp_diag_variable_add_unit("ble_last_rssi", "dBm");

    esp_diag_variable_register("power", "pm_mode", "Power Mode", "Power.Management", ESP_DIAG_DATA_TYPE_STR);
    esp_diag_variable_register("power", "cpu_freq_mhz", "CPU Frequency", "Power.Management", ESP_DIAG_DATA_TYPE_UINT);
    esp_diag_variable_add_unit("cpu_freq_mhz", "MHz");
    esp_diag_variable_register("power", "apb_freq_mhz", "APB Frequency", "Power.Management", ESP_DIAG_DATA_TYPE_UINT);
    esp_diag_variable_add_unit("apb_freq_mhz", "MHz");
#endif
    ESP_LOGI(TAG, "ESP Insights adapter initialized");
}

void insights_adapter_on_wifi_ready(void)
{
#if CONFIG_DIAG_ENABLE_NETWORK_VARIABLES
    esp_diag_network_variables_deinit();
    esp_diag_network_variables_init();
#endif
    ESP_DIAG_EVENT("lightstick", "Boot complete, Wi-Fi connected, free heap=%lu",
                   (unsigned long)esp_get_free_heap_size());
    esp_insights_send_data();
}

void insights_adapter_report_periodic(const char *mode_str, const char *active_color_hex)
{
#if CONFIG_DIAG_ENABLE_VARIABLES
    if (mode_str) esp_diag_variable_add_str("control_mode", mode_str);
    if (active_color_hex) esp_diag_variable_add_str("active_color", active_color_hex);
    esp_diag_variable_add_uint("min_heap", (uint32_t)esp_get_minimum_free_heap_size());
    app_pm_report_insights();
    esp_insights_send_data();
#endif
}

void insights_adapter_log_mode_change(const char *new_mode)
{
    ESP_DIAG_EVENT("lightstick", "Mode changed to %s", new_mode ? new_mode : "UNKNOWN");
#if CONFIG_DIAG_ENABLE_VARIABLES
    if (new_mode) esp_diag_variable_add_str("control_mode", new_mode);
#endif
}

void insights_adapter_log_event_ignored(const char *current_mode)
{
    ESP_LOGW(TAG, "Event update cached while in %s mode (not applied to LED)",
             current_mode ? current_mode : "UNKNOWN");
    ESP_DIAG_EVENT("lightstick", "Event cached/ignored in mode=%s",
                   current_mode ? current_mode : "UNKNOWN");
}

void insights_adapter_log_ble_pair_result(bool success, int8_t rssi_dbm, uint32_t peer_id)
{
    if (success) {
        s_ble_pair_ok++;
        ESP_DIAG_EVENT("ble", "Paired with peer 0x%08lX at RSSI=%d dBm",
                       (unsigned long)peer_id, (int)rssi_dbm);
    } else {
        s_ble_pair_fail++;
        ESP_LOGW(TAG, "BLE pairing timeout/failed with peer 0x%08lX (RSSI=%d dBm)",
                 (unsigned long)peer_id, (int)rssi_dbm);
        ESP_DIAG_EVENT("ble", "Pair timeout/fail peer=0x%08lX rssi=%d",
                       (unsigned long)peer_id, (int)rssi_dbm);
    }
#if CONFIG_DIAG_ENABLE_VARIABLES
    esp_diag_variable_add_uint("ble_pair_ok", s_ble_pair_ok);
    esp_diag_variable_add_uint("ble_pair_fail", s_ble_pair_fail);
    esp_diag_variable_add_int("ble_last_rssi", (int)rssi_dbm);
#endif
}
