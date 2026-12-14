#include "settings_store.h"

#include <string.h>
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

static const char *TAG = "settings_store";
static const char *NVS_NAMESPACE = "lightstick";
static const char *NVS_KEY_CFG = "cfg_v1";

void settings_store_get_defaults(ls_settings_t *out)
{
    memset(out, 0, sizeof(*out));
    out->control_mode = LS_MODE_MANUAL;
    out->power = true;
    out->brightness = 25;

    out->personal_color = (ls_hsv_t){ .h = 180, .s = 100, .v = 100 };
    out->manual_effect = LS_MANUAL_STATIC;

    out->event_color = (ls_hsv_t){ .h = 280, .s = 100, .v = 100 };
    out->event_colors[0] = out->event_color;
    out->event_color_count = 1;
    out->event_interval_ms = 2000;
    out->event_scene = LS_SCENE_SOLID;
    out->event_rev = 0;

    out->proximity_enabled = true;
    out->proximity_threshold = CONFIG_LIGHTSTICK_PROXIMITY_DEFAULT_RSSI;

    out->shake_enabled = true;
}

esp_err_t settings_store_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS partition truncated/new version, erasing...");
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    return err;
}

esp_err_t settings_store_load(ls_settings_t *out)
{
    if (!out) return ESP_ERR_INVALID_ARG;
    settings_store_get_defaults(out);

    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        ESP_LOGI(TAG, "No saved settings yet, using defaults");
        return ESP_OK;
    }

    size_t required_size = sizeof(ls_settings_t);
    ls_settings_t tmp;
    err = nvs_get_blob(handle, NVS_KEY_CFG, &tmp, &required_size);
    nvs_close(handle);

    if (err == ESP_OK && required_size == sizeof(ls_settings_t)) {
        *out = tmp;
        ESP_LOGI(TAG, "Loaded settings: mode=%d power=%d bright=%d",
                 out->control_mode, out->power, out->brightness);
    } else {
        ESP_LOGW(TAG, "Settings load fallback to defaults (%s)", esp_err_to_name(err));
    }
    return ESP_OK;
}

esp_err_t settings_store_save(const ls_settings_t *in)
{
    if (!in) return ESP_ERR_INVALID_ARG;
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;

    err = nvs_set_blob(handle, NVS_KEY_CFG, in, sizeof(ls_settings_t));
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return err;
}
