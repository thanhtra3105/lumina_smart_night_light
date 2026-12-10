/* ESP32-C3 Light Example

   This example code is in the Public Domain (or CC0 licensed, at your option.)

   Unless required by applicable law or agreed to in writing, this
   software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
   CONDITIONS OF ANY KIND, either express or implied.
*/

#include "sdkconfig.h"
#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"

#include "esp_event.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "nvs_flash.h"

#include "lwip/err.h"
#include "lwip/sockets.h"
#include "lwip/sys.h"

#include "esp_rmaker_core.h"
#include "esp_rmaker_ota.h"
#include "esp_rmaker_schedule.h"
#include "esp_rmaker_standard_devices.h"
#include "esp_rmaker_standard_params.h"

#include "app_insights.h"
#include "app_priv.h"
#include "app_storage.h"
#include "app_wifi.h"
#include "esp_diagnostics.h"
#include "esp_diagnostics_network_variables.h"
#include "esp_diagnostics_variables.h"
#include "esp_insights.h"

static const char *TAG = "rainmaker_insight";

esp_rmaker_device_t *light_device;

/* Callback to handle commands received from the RainMaker cloud */
static esp_err_t write_cb(const esp_rmaker_device_t *device,
                          const esp_rmaker_param_t *param,
                          const esp_rmaker_param_val_t val, void *priv_data,
                          esp_rmaker_write_ctx_t *ctx) {
  if (ctx) {
    ESP_LOGI(TAG, "Received write request via : %s",
             esp_rmaker_device_cb_src_to_str(ctx->src));
  }
  const char *device_name = esp_rmaker_device_get_name(device);
  const char *param_name = esp_rmaker_param_get_name(param);
  if (strcmp(param_name, ESP_RMAKER_DEF_POWER_NAME) == 0) {
    ESP_LOGI(TAG, "Received value = %s for %s - %s",
             val.val.b ? "true" : "false", device_name, param_name);
    app_light_set_power(val.val.b);
  } else if (strcmp(param_name, ESP_RMAKER_DEF_BRIGHTNESS_NAME) == 0) {
    ESP_LOGI(TAG, "Received value = %d for %s - %s", val.val.i, device_name,
             param_name);
    app_light_set_brightness(val.val.i);
    if (val.val.i >= 95) {
      ESP_LOGW("ALERT", "User set brightness to MAX");
      esp_insights_send_data();
    }
  } else if (strcmp(param_name, ESP_RMAKER_DEF_HUE_NAME) == 0) {
    ESP_LOGI(TAG, "Received value = %d for %s - %s", val.val.i, device_name,
             param_name);
    app_light_set_hue(val.val.i);
  } else if (strcmp(param_name, ESP_RMAKER_DEF_SATURATION_NAME) == 0) {
    ESP_LOGI(TAG, "Received value = %d for %s - %s", val.val.i, device_name,
             param_name);
    app_light_set_saturation(val.val.i);
  } else {
    /* Silently ignoring invalid params */
    return ESP_OK;
  }
  esp_rmaker_param_update_and_report(param, val);
  return ESP_OK;
}

void app_main(void) {
  int i = 0;
  esp_err_t err = ESP_OK;
  ESP_LOGI(TAG, "Starting ESP Insights Light Example");

  /**
   * @brief NVS Flash initialization
   */
  ESP_LOGI(TAG, "NVS Flash initialization");
  app_storage_init();

  /**
   * @brief Power Manager initialization
   */
  app_pm_init();

  /**
   * @brief Application driver initialization
   */
  ESP_LOGI(TAG, "Application driver initialization");
  app_driver_init();

  /**
   * @brief Initialize Wi-Fi. Note that, this should be called before
   * esp_rmaker_init()
   */
  app_wifi_init();

  /**
   * @brief Initialize the ESP RainMaker Agent.
   * Note that this should be called after app_wifi_init() but before
   * app_wifi_start()
   * */
  esp_rmaker_config_t rainmaker_cfg = {
      .enable_time_sync = true,
  };
  esp_rmaker_node_t *node =
      esp_rmaker_node_init(&rainmaker_cfg, "ESP RainMaker Device", "Lightbulb");
  if (!node) {
    ESP_LOGE(TAG, "Could not initialise node. Aborting!!!");
    vTaskDelay(pdMS_TO_TICKS(5000));
    abort();
  }

  /* Create a device and add the relevant parameters to it */
  light_device =
      esp_rmaker_lightbulb_device_create("Light", NULL, DEFAULT_POWER);
  esp_rmaker_device_add_cb(light_device, write_cb, NULL);

  esp_rmaker_device_add_param(
      light_device, esp_rmaker_brightness_param_create(
                        ESP_RMAKER_DEF_BRIGHTNESS_NAME, DEFAULT_BRIGHTNESS));
  esp_rmaker_device_add_param(
      light_device,
      esp_rmaker_hue_param_create(ESP_RMAKER_DEF_HUE_NAME, DEFAULT_HUE));
  esp_rmaker_device_add_param(
      light_device, esp_rmaker_saturation_param_create(
                        ESP_RMAKER_DEF_SATURATION_NAME, DEFAULT_SATURATION));

  esp_rmaker_node_add_device(node, light_device);

  /* Enable OTA with default RainMaker AWS S3 certificate */
  esp_rmaker_ota_config_t ota_config = {
      .server_cert = ESP_RMAKER_OTA_DEFAULT_SERVER_CERT,
  };
  esp_rmaker_ota_enable(&ota_config, OTA_USING_TOPICS);

  /* Enable timezone service which will be require for setting appropriate
   * timezone from the phone apps for scheduling to work correctly. For more
   * information on the various ways of setting timezone, please check
   * https://rainmaker.espressif.com/docs/time-service.html.
   */
  esp_rmaker_timezone_service_enable();

  /* Enable scheduling. */
  esp_rmaker_schedule_enable();

  /* Enable Insights. Requires CONFIG_ESP_INSIGHTS_ENABLED=y */
  app_insights_enable();

  /* Bật ghi nhận cả Error, Warning và Event cho ESP Insights */
  esp_diag_log_hook_enable(ESP_DIAG_LOG_TYPE_ERROR | ESP_DIAG_LOG_TYPE_WARNING |
                           ESP_DIAG_LOG_TYPE_EVENT);

  /* Đăng ký Custom Variables cho trạng thái đèn để hiển thị lên ESP Insights */
#if CONFIG_DIAG_ENABLE_VARIABLES
  esp_diag_variable_register("light", "light_power", "Light Power",
                             "Light.Device", ESP_DIAG_DATA_TYPE_STR);
  esp_diag_variable_register("light", "brightness", "Brightness",
                             "Light.Device", ESP_DIAG_DATA_TYPE_UINT);

  /* Đăng ký Custom Variables cho giám sát năng lượng & xung nhịp */
  esp_diag_variable_register("power", "pm_mode", "Power Mode",
                             "Power.Management", ESP_DIAG_DATA_TYPE_STR);
  esp_diag_variable_register("power", "apb_lock", "APB Lock State",
                             "Power.Management", ESP_DIAG_DATA_TYPE_STR);
  esp_diag_variable_register("power", "cpu_freq_mhz", "CPU Frequency",
                             "Power.Management", ESP_DIAG_DATA_TYPE_UINT);
  esp_diag_variable_add_unit("cpu_freq_mhz", "MHz");
  esp_diag_variable_register("power", "apb_freq_mhz", "APB Frequency",
                             "Power.Management", ESP_DIAG_DATA_TYPE_UINT);
  esp_diag_variable_add_unit("apb_freq_mhz", "MHz");
#endif

  /* Start the ESP RainMaker Agent */
  esp_rmaker_start();

  /* Start the Wi-Fi.
   * If the node is provisioned, it will start connection attempts,
   * else, it will start Wi-Fi provisioning. The function will return
   * after a connection has been successfully established
   */
  err = app_wifi_start(POP_TYPE_RANDOM);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Could not start Wifi. Aborting!!!");
    vTaskDelay(pdMS_TO_TICKS(5000));
    abort();
  }

  /* Đợi SNTP đồng bộ giờ chuẩn, sau đó cập nhật lại các biến mạng (IP, SSID,
   * Gateway) và trạng thái ban đầu của đèn với mốc thời gian thực hiện tại */
  vTaskDelay(pdMS_TO_TICKS(4000));
#if CONFIG_DIAG_ENABLE_NETWORK_VARIABLES
  esp_diag_network_variables_deinit();
  esp_diag_network_variables_init();
#endif
#if CONFIG_DIAG_ENABLE_VARIABLES
  esp_diag_variable_add_str("light_power",
                            app_driver_get_state() ? "ON" : "OFF");
  esp_diag_variable_add_uint("brightness", 25);
  app_pm_report_insights();
#endif
  // esp_insights_send_data();
  ESP_LOGE("test", "boot error test");
  ESP_LOGW("test", "boot warn test");
  esp_insights_send_data();
  while (1) {
    ESP_LOGI(TAG, "[%02d] Hello world!", i++);
    app_pm_report_insights();
    if (i % 10 == 0) {
      ESP_LOGE(TAG, "[%02d] Test Insight Error Log", i);
      ESP_DIAG_EVENT("test", "event test %d", i);
      // app_pm_report_insights();
    }
    if(i == 30)
    {
      abort();
    }

#if CONFIG_PM_PROFILING
    esp_pm_dump_locks(stdout);
#endif
    vTaskDelay(pdMS_TO_TICKS(5000));
  }
}
