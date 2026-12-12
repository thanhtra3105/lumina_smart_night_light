#include "esp_idf_version.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_sleep.h"
#include "esp_wifi.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include <stdio.h>

#include "esp_private/esp_clk.h"
#include "esp_diagnostics_variables.h"
#include "esp_insights.h"

#include "app_priv.h"
#include "mode_manager.h"

#if CONFIG_PM_ENABLE

#define LS_MAX_CPU_FREQ_MHZ (80)
#define LS_MIN_CPU_FREQ_MHZ (10)

static const char *TAG = "app_pm";
static bool g_pm_lock_acquired = false;
static esp_pm_lock_handle_t g_pm_apb_lock = NULL;

esp_err_t app_pm_init(void)
{
    esp_pm_config_t pm_config = {
        .max_freq_mhz = LS_MAX_CPU_FREQ_MHZ,
        .min_freq_mhz = LS_MIN_CPU_FREQ_MHZ,
#if CONFIG_FREERTOS_USE_TICKLESS_IDLE
        .light_sleep_enable = true
#endif
    };
    esp_err_t err = esp_pm_configure(&pm_config);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "esp_pm_configure failed: %s", esp_err_to_name(err));
    }

    if (g_pm_apb_lock == NULL) {
        if (esp_pm_lock_create(ESP_PM_APB_FREQ_MAX, 0, "ls_apb", &g_pm_apb_lock) != ESP_OK) {
            ESP_LOGE(TAG, "esp_pm_lock_create failed");
        }
    }
    return ESP_OK;
}

bool app_pm_is_lock_acquired(void)
{
    return g_pm_lock_acquired;
}

void app_pm_report_insights(void)
{
#if CONFIG_DIAG_ENABLE_VARIABLES
    uint32_t cpu_mhz = (uint32_t)(esp_clk_cpu_freq() / 1000000);
    uint32_t apb_mhz = (uint32_t)(esp_clk_apb_freq() / 1000000);
    bool locked = g_pm_lock_acquired;

    esp_diag_variable_add_str("pm_mode", locked ? "ACTIVE (80MHz)" : "LOW_POWER (DFS)");
    esp_diag_variable_add_uint("cpu_freq_mhz", cpu_mhz);
    esp_diag_variable_add_uint("apb_freq_mhz", apb_mhz);
#endif
}

esp_err_t app_pm_lock_acquire(void)
{
    if (g_pm_apb_lock && !g_pm_lock_acquired) {
        ESP_ERROR_CHECK(esp_pm_lock_acquire(g_pm_apb_lock));
        g_pm_lock_acquired = true;
        ESP_LOGD(TAG, "APB lock acquired");
    }
    return ESP_OK;
}

esp_err_t app_pm_lock_release(void)
{
    if (g_pm_apb_lock && g_pm_lock_acquired) {
        ESP_ERROR_CHECK(esp_pm_lock_release(g_pm_apb_lock));
        g_pm_lock_acquired = false;
        ESP_LOGD(TAG, "APB lock released");
    }
    return ESP_OK;
}

void app_pm_enter_light_sleep(void)
{
    ESP_LOGI(TAG, "Entering Light Sleep (LED off, press GPIO%d to wake)...",
             CONFIG_LIGHTSTICK_BUTTON_GPIO);

    mode_manager_set_sleeping(true);
    vTaskDelay(pdMS_TO_TICKS(120));

    bool wifi_was_started = (esp_wifi_stop() == ESP_OK);

    gpio_wakeup_enable((gpio_num_t)CONFIG_LIGHTSTICK_BUTTON_GPIO, GPIO_INTR_LOW_LEVEL);
    esp_sleep_enable_gpio_wakeup();

    esp_light_sleep_start();

    gpio_wakeup_disable((gpio_num_t)CONFIG_LIGHTSTICK_BUTTON_GPIO);
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);

    /* Wait for button release so wakeup press does not trigger a mode change */
    while (gpio_get_level((gpio_num_t)CONFIG_LIGHTSTICK_BUTTON_GPIO) == 0) {
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    vTaskDelay(pdMS_TO_TICKS(150));

    if (wifi_was_started) {
        esp_wifi_start();
    }
    mode_manager_set_sleeping(false);
    ESP_LOGI(TAG, "Woke up from Light Sleep!");
}

#else

esp_err_t app_pm_init(void) { return ESP_OK; }
bool app_pm_is_lock_acquired(void) { return false; }
void app_pm_report_insights(void) {}
esp_err_t app_pm_lock_acquire(void) { return ESP_OK; }
esp_err_t app_pm_lock_release(void) { return ESP_OK; }
void app_pm_enter_light_sleep(void) {}

#endif
