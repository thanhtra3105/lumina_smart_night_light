#include "rainmaker_adapter.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "esp_log.h"

#include "esp_rmaker_core.h"
#include "esp_rmaker_ota.h"
#include "esp_rmaker_scenes.h"
#include "esp_rmaker_schedule.h"
#include "esp_rmaker_standard_devices.h"
#include "esp_rmaker_standard_params.h"
#include "esp_rmaker_standard_types.h"

#include "app_priv.h"
#include "battery_adc.h"
#include "insights_adapter.h"
#include "mode_manager.h"

static const char *TAG = "rmaker_adp";

#define PARAM_CONTROL_MODE     "control_mode"
#define PARAM_EVENT_SCENE      "event_scene"
#define PARAM_EVENT_COLOR      "event_color"
#define PARAM_EVENT_REV        "event_rev"
#define PARAM_PERSONAL_COLOR   "personal_color"
#define PARAM_MANUAL_EFFECT    "manual_effect"
#define PARAM_PROX_ENABLED     "proximity_enabled"
#define PARAM_PROX_THRESHOLD   "proximity_threshold"
#define PARAM_ACTIVE_COLOR     "active_color"
#define PARAM_BATTERY_LEVEL    "battery_level"
#define PARAM_SHAKE_ENABLED    "shake_enabled"

static esp_rmaker_device_t *s_device = NULL;
static bool s_in_write_cb = false;

static esp_err_t write_cb(const esp_rmaker_device_t *device,
                          const esp_rmaker_param_t *param,
                          const esp_rmaker_param_val_t val,
                          void *priv_data,
                          esp_rmaker_write_ctx_t *ctx)
{
    if (ctx) {
        ESP_LOGI(TAG, "Write via %s: %s",
                 esp_rmaker_device_cb_src_to_str(ctx->src),
                 esp_rmaker_param_get_name(param));
    }

    s_in_write_cb = true;
    const char *pname = esp_rmaker_param_get_name(param);
    if (strcmp(pname, ESP_RMAKER_DEF_POWER_NAME) == 0) {
        mode_manager_set_power(val.val.b);
    } else if (strcmp(pname, ESP_RMAKER_DEF_BRIGHTNESS_NAME) == 0) {
        mode_manager_set_brightness((uint8_t)val.val.i);
    } else if (strcmp(pname, ESP_RMAKER_DEF_HUE_NAME) == 0) {
        mode_manager_set_personal_hue((uint16_t)val.val.i);
    } else if (strcmp(pname, ESP_RMAKER_DEF_SATURATION_NAME) == 0) {
        mode_manager_set_personal_sat((uint8_t)val.val.i);
    } else if (strcmp(pname, PARAM_PERSONAL_COLOR) == 0 && val.val.s) {
        mode_manager_set_personal_color_hex(val.val.s);
    } else if (strcmp(pname, PARAM_CONTROL_MODE) == 0 && val.val.s) {
        ls_mode_t m;
        if (mode_manager_str_to_mode(val.val.s, &m)) {
            mode_manager_set_mode(m);
        } else {
            s_in_write_cb = false;
            ESP_LOGW(TAG, "Invalid control_mode: %s", val.val.s);
            return ESP_ERR_INVALID_ARG;
        }
    } else if (strcmp(pname, PARAM_EVENT_COLOR) == 0 && val.val.s) {
        mode_manager_set_event_color_hex(val.val.s);
    } else if (strcmp(pname, PARAM_EVENT_SCENE) == 0) {
        mode_manager_set_event_scene((ls_event_scene_t)val.val.i);
    } else if (strcmp(pname, PARAM_EVENT_REV) == 0) {
        mode_manager_set_event_rev((uint32_t)val.val.i);
    } else if (strcmp(pname, PARAM_MANUAL_EFFECT) == 0 && val.val.s) {
        if (strcasecmp(val.val.s, "MUSIC") == 0) {
            mode_manager_set_manual_effect(LS_MANUAL_MUSIC);
        } else {
            mode_manager_set_manual_effect(LS_MANUAL_STATIC);
        }
    } else if (strcmp(pname, PARAM_PROX_ENABLED) == 0) {
        mode_manager_set_proximity_enabled(val.val.b);
    } else if (strcmp(pname, PARAM_PROX_THRESHOLD) == 0) {
        mode_manager_set_proximity_threshold((int8_t)val.val.i);
    } else if (strcmp(pname, PARAM_SHAKE_ENABLED) == 0) {
        mode_manager_set_shake_enabled(val.val.b);
    } else {
        s_in_write_cb = false;
        return ESP_OK;
    }

    s_in_write_cb = false;
    esp_rmaker_param_update_and_report(param, val);
    return ESP_OK;
}

esp_err_t rainmaker_adapter_init_and_start(void)
{
    ls_settings_t cfg;
    mode_manager_get_settings(&cfg);

    esp_rmaker_config_t rainmaker_cfg = {
        .enable_time_sync = true,
    };
    esp_rmaker_node_t *node = esp_rmaker_node_init(&rainmaker_cfg, "Smart Lightstick", "Lightbulb");
    if (!node) {
        ESP_LOGE(TAG, "esp_rmaker_node_init failed");
        return ESP_FAIL;
    }

    s_device = esp_rmaker_lightbulb_device_create("Lightstick", NULL, cfg.power);
    esp_rmaker_device_add_cb(s_device, write_cb, NULL);

    /* Standard RainMaker Lightbulb parameters */
    esp_rmaker_device_add_param(s_device,
        esp_rmaker_brightness_param_create(ESP_RMAKER_DEF_BRIGHTNESS_NAME, cfg.brightness));
    esp_rmaker_device_add_param(s_device,
        esp_rmaker_hue_param_create(ESP_RMAKER_DEF_HUE_NAME, cfg.personal_color.h));
    esp_rmaker_device_add_param(s_device,
        esp_rmaker_saturation_param_create(ESP_RMAKER_DEF_SATURATION_NAME, cfg.personal_color.s));

    /* Custom Lightstick MVP parameters */
    const char *mode_str = mode_manager_mode_to_str(cfg.control_mode);
    esp_rmaker_param_t *p_mode = esp_rmaker_param_create(
        PARAM_CONTROL_MODE, NULL, esp_rmaker_str(mode_str), PROP_FLAG_READ | PROP_FLAG_WRITE);
    static const char *valid_modes[] = { "EVENT", "PROXIMITY", "MANUAL", "MUSIC" };
    esp_rmaker_param_add_valid_str_list(p_mode, valid_modes, 4);
    esp_rmaker_param_add_ui_type(p_mode, ESP_RMAKER_UI_DROPDOWN);
    esp_rmaker_device_add_param(s_device, p_mode);

    char personal_hex[8], event_hex[8], active_hex[8];
    ls_hsv_to_hex(cfg.personal_color.h, cfg.personal_color.s, 100, personal_hex, sizeof(personal_hex));
    ls_hsv_to_hex(cfg.event_color.h, cfg.event_color.s, 100, event_hex, sizeof(event_hex));
    mode_manager_get_active_color_hex(active_hex, sizeof(active_hex));

    esp_rmaker_param_t *p_pcolor = esp_rmaker_param_create(
        PARAM_PERSONAL_COLOR, NULL, esp_rmaker_str(personal_hex), PROP_FLAG_READ | PROP_FLAG_WRITE);
    esp_rmaker_param_add_ui_type(p_pcolor, ESP_RMAKER_UI_TEXT);
    esp_rmaker_device_add_param(s_device, p_pcolor);

    esp_rmaker_param_t *p_ecolor = esp_rmaker_param_create(
        PARAM_EVENT_COLOR, NULL, esp_rmaker_str(event_hex), PROP_FLAG_READ | PROP_FLAG_WRITE);
    esp_rmaker_param_add_ui_type(p_ecolor, ESP_RMAKER_UI_TEXT);
    esp_rmaker_device_add_param(s_device, p_ecolor);

    esp_rmaker_param_t *p_scene = esp_rmaker_param_create(
        PARAM_EVENT_SCENE, NULL, esp_rmaker_int(cfg.event_scene), PROP_FLAG_READ | PROP_FLAG_WRITE);
    esp_rmaker_param_add_bounds(p_scene, esp_rmaker_int(0), esp_rmaker_int(LS_SCENE_MAX - 1), esp_rmaker_int(1));
    esp_rmaker_param_add_ui_type(p_scene, ESP_RMAKER_UI_SLIDER);
    esp_rmaker_device_add_param(s_device, p_scene);

    esp_rmaker_device_add_param(s_device, esp_rmaker_param_create(
        PARAM_EVENT_REV, NULL, esp_rmaker_int((int)cfg.event_rev), PROP_FLAG_READ | PROP_FLAG_WRITE));

    const char *eff_str = (cfg.manual_effect == LS_MANUAL_MUSIC) ? "MUSIC" : "STATIC";
    esp_rmaker_param_t *p_eff = esp_rmaker_param_create(
        PARAM_MANUAL_EFFECT, NULL, esp_rmaker_str(eff_str), PROP_FLAG_READ | PROP_FLAG_WRITE);
    static const char *valid_effects[] = { "STATIC", "MUSIC" };
    esp_rmaker_param_add_valid_str_list(p_eff, valid_effects, 2);
    esp_rmaker_param_add_ui_type(p_eff, ESP_RMAKER_UI_DROPDOWN);
    esp_rmaker_device_add_param(s_device, p_eff);

    esp_rmaker_param_t *p_prox_en = esp_rmaker_param_create(
        PARAM_PROX_ENABLED, NULL, esp_rmaker_bool(cfg.proximity_enabled), PROP_FLAG_READ | PROP_FLAG_WRITE);
    esp_rmaker_param_add_ui_type(p_prox_en, ESP_RMAKER_UI_TOGGLE);
    esp_rmaker_device_add_param(s_device, p_prox_en);

    esp_rmaker_param_t *p_shake_en = esp_rmaker_param_create(
        PARAM_SHAKE_ENABLED, NULL, esp_rmaker_bool(cfg.shake_enabled), PROP_FLAG_READ | PROP_FLAG_WRITE);
    esp_rmaker_param_add_ui_type(p_shake_en, ESP_RMAKER_UI_TOGGLE);
    esp_rmaker_device_add_param(s_device, p_shake_en);

    esp_rmaker_param_t *p_thresh = esp_rmaker_param_create(
        PARAM_PROX_THRESHOLD, NULL, esp_rmaker_int(cfg.proximity_threshold), PROP_FLAG_READ | PROP_FLAG_WRITE);
    esp_rmaker_param_add_bounds(p_thresh, esp_rmaker_int(-95), esp_rmaker_int(-30), esp_rmaker_int(1));
    esp_rmaker_param_add_ui_type(p_thresh, ESP_RMAKER_UI_SLIDER);
    esp_rmaker_device_add_param(s_device, p_thresh);

    esp_rmaker_param_t *p_active = esp_rmaker_param_create(
        PARAM_ACTIVE_COLOR, NULL, esp_rmaker_str(active_hex), PROP_FLAG_READ);
    esp_rmaker_param_add_ui_type(p_active, ESP_RMAKER_UI_TEXT);
    esp_rmaker_device_add_param(s_device, p_active);

    esp_rmaker_param_t *p_batt = esp_rmaker_param_create(
        PARAM_BATTERY_LEVEL, NULL, esp_rmaker_int(battery_adc_get_pct()), PROP_FLAG_READ);
    esp_rmaker_param_add_bounds(p_batt, esp_rmaker_int(0), esp_rmaker_int(100), esp_rmaker_int(1));
    esp_rmaker_param_add_ui_type(p_batt, ESP_RMAKER_UI_TEXT);
    esp_rmaker_device_add_param(s_device, p_batt);

    esp_rmaker_node_add_device(node, s_device);

    /* OTA, Timezone, Schedule, Scenes, Insights */
    esp_rmaker_ota_config_t ota_config = {
        .server_cert = ESP_RMAKER_OTA_DEFAULT_SERVER_CERT,
    };
    esp_rmaker_ota_enable(&ota_config, OTA_USING_TOPICS);
    esp_rmaker_timezone_service_enable();
    esp_rmaker_schedule_enable();
    esp_rmaker_scenes_enable();

    insights_adapter_init();

    return esp_rmaker_start();
}

void rainmaker_adapter_sync_status(void)
{
    if (!s_device || s_in_write_cb) return;

    ls_settings_t cfg;
    mode_manager_get_settings(&cfg);

    char active_hex[8], personal_hex[8];
    mode_manager_get_active_color_hex(active_hex, sizeof(active_hex));
    ls_hsv_to_hex(cfg.personal_color.h, cfg.personal_color.s, 100, personal_hex, sizeof(personal_hex));

    esp_rmaker_param_t *p_power = esp_rmaker_device_get_param_by_name(s_device, ESP_RMAKER_DEF_POWER_NAME);
    if (p_power) esp_rmaker_param_update(p_power, esp_rmaker_bool(cfg.power));

    esp_rmaker_param_t *p_mode = esp_rmaker_device_get_param_by_name(s_device, PARAM_CONTROL_MODE);
    if (p_mode) esp_rmaker_param_update(p_mode, esp_rmaker_str(mode_manager_mode_to_str(cfg.control_mode)));

    esp_rmaker_param_t *p_pcolor = esp_rmaker_device_get_param_by_name(s_device, PARAM_PERSONAL_COLOR);
    if (p_pcolor) esp_rmaker_param_update(p_pcolor, esp_rmaker_str(personal_hex));

    esp_rmaker_param_t *p_hue = esp_rmaker_device_get_param_by_name(s_device, ESP_RMAKER_DEF_HUE_NAME);
    if (p_hue) esp_rmaker_param_update(p_hue, esp_rmaker_int(cfg.personal_color.h));

    esp_rmaker_param_t *p_sat = esp_rmaker_device_get_param_by_name(s_device, ESP_RMAKER_DEF_SATURATION_NAME);
    if (p_sat) esp_rmaker_param_update(p_sat, esp_rmaker_int(cfg.personal_color.s));

    esp_rmaker_param_t *p_active = esp_rmaker_device_get_param_by_name(s_device, PARAM_ACTIVE_COLOR);
    if (p_active) esp_rmaker_param_update(p_active, esp_rmaker_str(active_hex));

    esp_rmaker_param_t *p_batt = esp_rmaker_device_get_param_by_name(s_device, PARAM_BATTERY_LEVEL);
    if (p_batt) esp_rmaker_param_update(p_batt, esp_rmaker_int(battery_adc_get_pct()));

    esp_rmaker_param_t *p_shake = esp_rmaker_device_get_param_by_name(s_device, PARAM_SHAKE_ENABLED);
    if (p_shake) esp_rmaker_param_update(p_shake, esp_rmaker_bool(cfg.shake_enabled));

    esp_rmaker_report_updated_params();
}

void rainmaker_adapter_update_battery(uint8_t pct)
{
    if (!s_device) return;
    esp_rmaker_param_t *p_batt = esp_rmaker_device_get_param_by_name(s_device, PARAM_BATTERY_LEVEL);
    if (p_batt) {
        esp_rmaker_param_update_and_report(p_batt, esp_rmaker_int(pct));
    }
}
