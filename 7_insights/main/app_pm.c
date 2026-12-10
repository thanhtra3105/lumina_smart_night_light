/*
   This example code is in the Public Domain (or CC0 licensed, at your option.)

   Unless required by applicable law or agreed to in writing, this
   software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
   CONDITIONS OF ANY KIND, either express or implied.
*/

#include "esp_idf_version.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "sdkconfig.h"
#include <stdio.h>

#include "esp_private/esp_clk.h"
#include "esp_diagnostics_variables.h"
#include "esp_insights.h"

#include "app_priv.h"

#if CONFIG_PM_ENABLE

#define LIGHT_EXAMPLE_MAX_CPU_FREQ_MHZ (80)
#define LIGHT_EXAMPLE_MIN_CPU_FREQ_MHZ (10)

static const char *TAG = "app-pm";
static bool g_pm_lock_acquired = false;
static esp_pm_lock_handle_t g_pm_apb_lock = NULL;

esp_err_t app_pm_init(void) {
#if CONFIG_PM_ENABLE
  // Configure dynamic frequency scaling:
  // maximum and minimum frequencies are set in sdkconfig,
  // automatic light sleep is enabled if tickless idle support is enabled.
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 0, 0)
  esp_pm_config_t pm_config = {
#elif CONFIG_IDF_TARGET_ESP32
  esp_pm_config_esp32_t pm_config = {
#elif CONFIG_IDF_TARGET_ESP32S2
  esp_pm_config_esp32s2_t pm_config = {
#elif CONFIG_IDF_TARGET_ESP32C3
  esp_pm_config_esp32c3_t pm_config = {
#else
  esp_pm_config_t pm_config = {
#endif
    .max_freq_mhz = LIGHT_EXAMPLE_MAX_CPU_FREQ_MHZ,
    .min_freq_mhz = LIGHT_EXAMPLE_MIN_CPU_FREQ_MHZ,
#if CONFIG_FREERTOS_USE_TICKLESS_IDLE
    .light_sleep_enable = true
#endif
  };
  ESP_ERROR_CHECK(esp_pm_configure(&pm_config));
#endif // CONFIG_PM_ENABLE

  if (g_pm_apb_lock == NULL) {
    if (esp_pm_lock_create(ESP_PM_APB_FREQ_MAX, 0, "l_apb", &g_pm_apb_lock) !=
        ESP_OK) {
      ESP_LOGE(TAG, "esp pm lock l_apb create failed");
    }
  }

  return ESP_OK;
}

bool app_pm_is_lock_acquired(void) {
  return g_pm_lock_acquired;
}

void app_pm_report_insights(void) {
#if CONFIG_DIAG_ENABLE_VARIABLES
  uint32_t cpu_mhz = (uint32_t)(esp_clk_cpu_freq() / 1000000);
  uint32_t apb_mhz = (uint32_t)(esp_clk_apb_freq() / 1000000);
  bool locked = g_pm_lock_acquired;

  esp_diag_variable_add_str("pm_mode", locked ? "ACTIVE (Max 80MHz)" : "LOW POWER (DFS 10MHz)");
  esp_diag_variable_add_str("apb_lock", locked ? "LOCKED (Hold 80MHz)" : "UNLOCKED (Allow Sleep)");
  esp_diag_variable_add_uint("cpu_freq_mhz", cpu_mhz);
  esp_diag_variable_add_uint("apb_freq_mhz", apb_mhz);

  esp_insights_send_data();
#endif
}

esp_err_t app_pm_lock_acquire(void) {
  if (g_pm_apb_lock && !g_pm_lock_acquired) {
    ESP_ERROR_CHECK(esp_pm_lock_acquire(g_pm_apb_lock));
    ESP_LOGI(TAG, "APB lock acquired (Power ON -> Hold 80MHz)");
    g_pm_lock_acquired = true;
    app_pm_report_insights();
  } else {
    ESP_LOGI(TAG, "already acquire");
  }
  return ESP_OK;
}

esp_err_t app_pm_lock_release(void) {
  if (g_pm_apb_lock && g_pm_lock_acquired) {
    ESP_ERROR_CHECK(esp_pm_lock_release(g_pm_apb_lock));
    ESP_LOGI(TAG, "APB lock released (Power OFF -> Allow Sleep)");
    g_pm_lock_acquired = false;
    app_pm_report_insights();
  } else {
    ESP_LOGI(TAG, "already release");
  }

  return ESP_OK;
}

#else

esp_err_t app_pm_init(void) { return ESP_OK; }
bool app_pm_is_lock_acquired(void) { return false; }
void app_pm_report_insights(void) {}
esp_err_t app_pm_lock_acquire(void) { return ESP_OK; }
esp_err_t app_pm_lock_release(void) { return ESP_OK; }

#endif // CONFIG_PM_ENABLE
