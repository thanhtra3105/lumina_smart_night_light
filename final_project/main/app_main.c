/* LUMINA - Smart Adaptive Night Light Firmware (ESP32-C3 / ESP-IDF / ESP RainMaker)
 *
 * Integrates:
 *  - Multi-color WS2812B LED strip (HSV, CCT, Gamma 2.2, Scenes, Sleep Fade, Sunrise)
 *  - HLK-LD2401 24GHz Radar (UART1 256000 + GPIO3 OUT) + BH1750 Lux + SSD1306 OLED
 *  - Safe Sleep FSM (PRE_SLEEP, SLEEP_ARMED, NIGHT_EXIT, RETURN_TO_BED, SUNRISE, ALARM)
 *  - Intelligent Sunrise Alarm + PWM Buzzer + Snooze/Stop
 *  - Lightweight Adaptive Habit Learning
 *  - ESP RainMaker (BLE/SoftAP Provisioning, Local Control, Cloud, OTA, Schedule, Insights)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_diagnostics.h"
#include "esp_diagnostics_network_variables.h"
#include "esp_diagnostics_variables.h"
#include "esp_event.h"
#include "esp_insights.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_wifi.h"

#include "esp_rmaker_core.h"
#include "esp_rmaker_ota.h"
#include "esp_rmaker_schedule.h"
#include "esp_rmaker_standard_devices.h"
#include "esp_rmaker_standard_params.h"
#include "esp_rmaker_standard_types.h"

#include "app_insights.h"
#include "app_reset.h"
#include "app_storage.h"
#include "app_wifi.h"
#include "iot_button.h"

#include "alarm_service.h"
#include "board_lumina.h"
#include "habit_learning.h"
#include "lighting_engine.h"
#include "persistence.h"
#include "sensor_service.h"
#include "sleep_fsm.h"

static const char *TAG = "lumina_main";

static esp_rmaker_device_t *s_light_dev = NULL;
static esp_rmaker_device_t *s_ctrl_dev = NULL;
static lumina_persist_cfg_t s_cfg;
static bool s_wifi_connected = false;

static void sync_cfg_and_save(void)
{
    lighting_engine_get_state(&s_cfg.light);
    alarm_service_get_config(&s_cfg.alarm);
    persistence_schedule_save(&s_cfg);
}

static void report_light_power_to_rmaker(bool power)
{
    if (!s_light_dev) return;
    esp_rmaker_param_t *p = esp_rmaker_device_get_param_by_type(s_light_dev, ESP_RMAKER_PARAM_POWER);
    if (p) {
        esp_rmaker_param_update_and_report(p, esp_rmaker_bool(power));
    }
}

static void fsm_state_change_cb(lumina_fsm_state_t new_state)
{
    if (s_ctrl_dev) {
        esp_rmaker_param_t *p = esp_rmaker_device_get_param_by_name(s_ctrl_dev, "CurrentMode");
        if (p) {
            esp_rmaker_param_update_and_report(p, esp_rmaker_str(sleep_fsm_state_to_str(new_state)));
        }
    }
    if (new_state == LUMINA_MODE_SLEEP_ARMED) {
        report_light_power_to_rmaker(false);
    }
}

static esp_err_t light_write_cb(const esp_rmaker_device_t *device,
                                const esp_rmaker_param_t *param,
                                const esp_rmaker_param_val_t val,
                                void *priv_data,
                                esp_rmaker_write_ctx_t *ctx)
{
    const char *param_name = esp_rmaker_param_get_name(param);
    if (ctx) {
        ESP_LOGI(TAG, "Light write [%s] via %s", param_name, esp_rmaker_device_cb_src_to_str(ctx->src));
    }

    sleep_fsm_notify_manual_override();

    if (strcmp(param_name, ESP_RMAKER_DEF_POWER_NAME) == 0) {
        lighting_engine_set_power(val.val.b, 300);
#if CONFIG_DIAG_ENABLE_VARIABLES
        esp_diag_variable_add_str("light_power", val.val.b ? "ON" : "OFF");
#endif
    } else if (strcmp(param_name, ESP_RMAKER_DEF_BRIGHTNESS_NAME) == 0) {
        lighting_engine_set_brightness((uint8_t)val.val.i, 200);
#if CONFIG_DIAG_ENABLE_VARIABLES
        esp_diag_variable_add_uint("brightness", (uint32_t)val.val.i);
#endif
    } else if (strcmp(param_name, ESP_RMAKER_DEF_HUE_NAME) == 0) {
        lumina_light_state_t st;
        lighting_engine_get_state(&st);
        lighting_engine_set_hsv((uint16_t)val.val.i, st.saturation, st.brightness, 200);
    } else if (strcmp(param_name, ESP_RMAKER_DEF_SATURATION_NAME) == 0) {
        lumina_light_state_t st;
        lighting_engine_get_state(&st);
        lighting_engine_set_hsv(st.hue, (uint8_t)val.val.i, st.brightness, 200);
    } else if (strcmp(param_name, ESP_RMAKER_DEF_CCT_NAME) == 0) {
        lighting_engine_set_cct((uint16_t)val.val.i, 250);
    } else if (strcmp(param_name, "Scene") == 0) {
        lighting_engine_set_scene_by_name(val.val.s, 400);
    } else {
        return ESP_OK;
    }

    esp_rmaker_param_update_and_report(param, val);
    sync_cfg_and_save();
    return ESP_OK;
}

static esp_err_t ctrl_write_cb(const esp_rmaker_device_t *device,
                               const esp_rmaker_param_t *param,
                               const esp_rmaker_param_val_t val,
                               void *priv_data,
                               esp_rmaker_write_ctx_t *ctx)
{
    const char *param_name = esp_rmaker_param_get_name(param);
    ESP_LOGI(TAG, "Control write [%s]", param_name);

    if (strcmp(param_name, "PathPower") == 0) {
        lighting_engine_set_path(val.val.b, s_cfg.fsm.path_brightness, 300);
    } else if (strcmp(param_name, "PathBrightness") == 0) {
        s_cfg.fsm.path_brightness = (uint8_t)val.val.i;
        sleep_fsm_update_config(&s_cfg.fsm);
        lumina_light_state_t st;
        lighting_engine_get_state(&st);
        lighting_engine_set_path(st.path_power, s_cfg.fsm.path_brightness, 200);
    } else if (strcmp(param_name, "SleepNow") == 0) {
        if (val.val.b) {
            habit_learning_record_sleep_now();
            sleep_fsm_trigger_sleep_now();
        } else {
            sleep_fsm_cancel_sleep();
        }
    } else if (strcmp(param_name, "AutoMode") == 0) {
        s_cfg.fsm.auto_mode = val.val.b;
        sleep_fsm_update_config(&s_cfg.fsm);
    } else if (strcmp(param_name, "SleepFadeMin") == 0) {
        s_cfg.fsm.sleep_fade_min = (uint8_t)val.val.i;
        sleep_fsm_update_config(&s_cfg.fsm);
    } else if (strcmp(param_name, "AlarmEnabled") == 0) {
        s_cfg.alarm.enabled = val.val.b;
        alarm_service_set_config(&s_cfg.alarm);
    } else if (strcmp(param_name, "AlarmTime") == 0 && val.val.s) {
        int hh = 6, mm = 30;
        if (sscanf(val.val.s, "%d:%d", &hh, &mm) == 2 &&
            hh >= 0 && hh <= 23 && mm >= 0 && mm <= 59) {
            s_cfg.alarm.hour = (uint8_t)hh;
            s_cfg.alarm.minute = (uint8_t)mm;
            alarm_service_set_config(&s_cfg.alarm);
        }
    } else if (strcmp(param_name, "SunriseDuration") == 0) {
        s_cfg.alarm.sunrise_duration_min = (uint8_t)val.val.i;
        alarm_service_set_config(&s_cfg.alarm);
    } else if (strcmp(param_name, "StopAlarm") == 0 && val.val.b) {
        alarm_service_stop();
    } else if (strcmp(param_name, "Snooze") == 0 && val.val.b) {
        alarm_service_snooze();
    } else if (strcmp(param_name, "AcceptSuggestion") == 0 && val.val.b) {
        habit_learning_accept_suggestion();
    } else {
        return ESP_OK;
    }

    esp_rmaker_param_update_and_report(param, val);
    sync_cfg_and_save();
    return ESP_OK;
}

static void boot_btn_single_click_cb(void *arg, void *data)
{
    if (alarm_service_is_ringing()) {
        alarm_service_stop();
        return;
    }
    sleep_fsm_notify_manual_override();
    lumina_light_state_t st;
    lighting_engine_get_state(&st);
    bool next_power = !st.power;
    lighting_engine_set_power(next_power, 300);
    report_light_power_to_rmaker(next_power);
    sync_cfg_and_save();
}

static void boot_btn_double_click_cb(void *arg, void *data)
{
    lumina_fsm_state_t fsm = sleep_fsm_get_state();
    if (fsm == LUMINA_MODE_PRE_SLEEP || fsm == LUMINA_MODE_SLEEP_ARMED) {
        sleep_fsm_cancel_sleep();
    } else {
        habit_learning_record_sleep_now();
        sleep_fsm_trigger_sleep_now();
    }
}

static void stop_btn_click_cb(void *arg, void *data)
{
    if (alarm_service_is_ringing()) {
        alarm_service_snooze();
    }
}

static void init_buttons(void)
{
    button_handle_t boot_btn = app_reset_button_create(LUMINA_BTN_BOOT_GPIO, 0);
    if (boot_btn) {
        iot_button_register_cb(boot_btn, BUTTON_SINGLE_CLICK, NULL, boot_btn_single_click_cb, NULL);
        iot_button_register_cb(boot_btn, BUTTON_DOUBLE_CLICK, NULL, boot_btn_double_click_cb, NULL);
        app_reset_button_register(boot_btn, 3, 10);
    }

    button_handle_t stop_btn = app_reset_button_create(LUMINA_BTN_STOP_GPIO, 0);
    if (stop_btn) {
        iot_button_register_cb(stop_btn, BUTTON_SINGLE_CLICK, NULL, stop_btn_click_cb, NULL);
    }
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
    if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        s_wifi_connected = true;
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        s_wifi_connected = false;
    }
}

static void register_rainmaker_devices(esp_rmaker_node_t *node)
{
    /* Device 1: Standard Lightbulb + CCT + Scene */
    s_light_dev = esp_rmaker_lightbulb_device_create("LUMINA Light", NULL, s_cfg.light.power);
    esp_rmaker_device_add_cb(s_light_dev, light_write_cb, NULL);

    esp_rmaker_device_add_param(s_light_dev,
        esp_rmaker_brightness_param_create(ESP_RMAKER_DEF_BRIGHTNESS_NAME, s_cfg.light.brightness));
    esp_rmaker_device_add_param(s_light_dev,
        esp_rmaker_hue_param_create(ESP_RMAKER_DEF_HUE_NAME, s_cfg.light.hue));
    esp_rmaker_device_add_param(s_light_dev,
        esp_rmaker_saturation_param_create(ESP_RMAKER_DEF_SATURATION_NAME, s_cfg.light.saturation));
    esp_rmaker_device_add_param(s_light_dev,
        esp_rmaker_cct_param_create(ESP_RMAKER_DEF_CCT_NAME, s_cfg.light.cct_kelvin));

    esp_rmaker_param_t *scene_param = esp_rmaker_param_create(
        "Scene", NULL,
        esp_rmaker_str(lighting_engine_scene_to_str(s_cfg.light.scene)),
        PROP_FLAG_READ | PROP_FLAG_WRITE);
    esp_rmaker_param_add_ui_type(scene_param, ESP_RMAKER_UI_DROPDOWN);
    static const char *scene_strs[] = {"Normal", "Warm Night", "Reading", "Relax", "Rainbow", "Night Path"};
    esp_rmaker_param_add_valid_str_list(scene_param, scene_strs, 6);
    esp_rmaker_device_add_param(s_light_dev, scene_param);
    esp_rmaker_node_add_device(node, s_light_dev);

    /* Device 2: Night Alarm Controller (avoid '&' because RainMaker JSON escapes it to \u0026) */
    s_ctrl_dev = esp_rmaker_device_create("Night Alarm", NULL, NULL);
    esp_rmaker_device_add_cb(s_ctrl_dev, ctrl_write_cb, NULL);

    esp_rmaker_param_t *p_path_pwr = esp_rmaker_param_create("PathPower", NULL,
        esp_rmaker_bool(s_cfg.light.path_power), PROP_FLAG_READ | PROP_FLAG_WRITE);
    esp_rmaker_param_add_ui_type(p_path_pwr, ESP_RMAKER_UI_TOGGLE);
    esp_rmaker_device_add_param(s_ctrl_dev, p_path_pwr);

    esp_rmaker_param_t *p_path_br = esp_rmaker_param_create("PathBrightness", NULL,
        esp_rmaker_int(s_cfg.fsm.path_brightness), PROP_FLAG_READ | PROP_FLAG_WRITE);
    esp_rmaker_param_add_ui_type(p_path_br, ESP_RMAKER_UI_SLIDER);
    esp_rmaker_param_add_bounds(p_path_br, esp_rmaker_int(1), esp_rmaker_int(20), esp_rmaker_int(1));
    esp_rmaker_device_add_param(s_ctrl_dev, p_path_br);

    esp_rmaker_param_t *p_sleep_now = esp_rmaker_param_create("SleepNow", NULL,
        esp_rmaker_bool(false), PROP_FLAG_READ | PROP_FLAG_WRITE);
    esp_rmaker_param_add_ui_type(p_sleep_now, ESP_RMAKER_UI_TOGGLE);
    esp_rmaker_device_add_param(s_ctrl_dev, p_sleep_now);

    esp_rmaker_param_t *p_auto = esp_rmaker_param_create("AutoMode", NULL,
        esp_rmaker_bool(s_cfg.fsm.auto_mode), PROP_FLAG_READ | PROP_FLAG_WRITE);
    esp_rmaker_param_add_ui_type(p_auto, ESP_RMAKER_UI_TOGGLE);
    esp_rmaker_device_add_param(s_ctrl_dev, p_auto);

    esp_rmaker_param_t *p_fade = esp_rmaker_param_create("SleepFadeMin", NULL,
        esp_rmaker_int(s_cfg.fsm.sleep_fade_min), PROP_FLAG_READ | PROP_FLAG_WRITE);
    esp_rmaker_param_add_ui_type(p_fade, ESP_RMAKER_UI_SLIDER);
    esp_rmaker_param_add_bounds(p_fade, esp_rmaker_int(0), esp_rmaker_int(60), esp_rmaker_int(1));
    esp_rmaker_device_add_param(s_ctrl_dev, p_fade);

    esp_rmaker_param_t *p_alm_en = esp_rmaker_param_create("AlarmEnabled", NULL,
        esp_rmaker_bool(s_cfg.alarm.enabled), PROP_FLAG_READ | PROP_FLAG_WRITE);
    esp_rmaker_param_add_ui_type(p_alm_en, ESP_RMAKER_UI_TOGGLE);
    esp_rmaker_device_add_param(s_ctrl_dev, p_alm_en);

    char alm_str[8];
    snprintf(alm_str, sizeof(alm_str), "%02d:%02d", s_cfg.alarm.hour, s_cfg.alarm.minute);
    esp_rmaker_param_t *p_alm_time = esp_rmaker_param_create("AlarmTime", NULL,
        esp_rmaker_str(alm_str), PROP_FLAG_READ | PROP_FLAG_WRITE);
    esp_rmaker_param_add_ui_type(p_alm_time, ESP_RMAKER_UI_TEXT);
    esp_rmaker_device_add_param(s_ctrl_dev, p_alm_time);

    esp_rmaker_param_t *p_sunrise = esp_rmaker_param_create("SunriseDuration", NULL,
        esp_rmaker_int(s_cfg.alarm.sunrise_duration_min), PROP_FLAG_READ | PROP_FLAG_WRITE);
    esp_rmaker_param_add_ui_type(p_sunrise, ESP_RMAKER_UI_SLIDER);
    esp_rmaker_param_add_bounds(p_sunrise, esp_rmaker_int(1), esp_rmaker_int(45), esp_rmaker_int(1));
    esp_rmaker_device_add_param(s_ctrl_dev, p_sunrise);

    esp_rmaker_param_t *p_stop = esp_rmaker_param_create("StopAlarm", NULL,
        esp_rmaker_bool(false), PROP_FLAG_READ | PROP_FLAG_WRITE);
    esp_rmaker_param_add_ui_type(p_stop, ESP_RMAKER_UI_TOGGLE);
    esp_rmaker_device_add_param(s_ctrl_dev, p_stop);

    esp_rmaker_param_t *p_snooze = esp_rmaker_param_create("Snooze", NULL,
        esp_rmaker_bool(false), PROP_FLAG_READ | PROP_FLAG_WRITE);
    esp_rmaker_param_add_ui_type(p_snooze, ESP_RMAKER_UI_TOGGLE);
    esp_rmaker_device_add_param(s_ctrl_dev, p_snooze);

    /* Read-only telemetry params */
    esp_rmaker_device_add_param(s_ctrl_dev, esp_rmaker_param_create("CurrentMode", NULL,
        esp_rmaker_str("IDLE"), PROP_FLAG_READ));
    esp_rmaker_device_add_param(s_ctrl_dev, esp_rmaker_param_create("Presence", NULL,
        esp_rmaker_bool(false), PROP_FLAG_READ));
    esp_rmaker_device_add_param(s_ctrl_dev, esp_rmaker_param_create("AmbientLux", NULL,
        esp_rmaker_int(0), PROP_FLAG_READ));
    esp_rmaker_device_add_param(s_ctrl_dev, esp_rmaker_param_create("HabitSuggestion", NULL,
        esp_rmaker_str("None"), PROP_FLAG_READ));

    esp_rmaker_param_t *p_acc = esp_rmaker_param_create("AcceptSuggestion", NULL,
        esp_rmaker_bool(false), PROP_FLAG_READ | PROP_FLAG_WRITE);
    esp_rmaker_param_add_ui_type(p_acc, ESP_RMAKER_UI_TOGGLE);
    esp_rmaker_device_add_param(s_ctrl_dev, p_acc);

    esp_rmaker_node_add_device(node, s_ctrl_dev);
}

void app_main(void)
{
    ESP_LOGI(TAG, "Starting LUMINA Smart Night Light Firmware");

    app_storage_init();
    board_pm_init();
    board_support_init();
    persistence_init(&s_cfg);

    lighting_engine_init(&s_cfg.light);
    sensor_service_init();
    sleep_fsm_init(&s_cfg.fsm, fsm_state_change_cb);
    alarm_service_init(&s_cfg.alarm);
    habit_learning_init();
    init_buttons();

    app_wifi_init();
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event_handler, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event_handler, NULL);

    esp_rmaker_config_t rmaker_cfg = {
        .enable_time_sync = true,
    };
    esp_rmaker_node_t *node = esp_rmaker_node_init(&rmaker_cfg, "LUMINA Smart Night Light", "Lightbulb");
    if (!node) {
        ESP_LOGE(TAG, "Could not initialise RainMaker node. Aborting!");
        vTaskDelay(pdMS_TO_TICKS(5000));
        abort();
    }

    register_rainmaker_devices(node);

    esp_rmaker_ota_config_t ota_config = {
        .server_cert = ESP_RMAKER_OTA_DEFAULT_SERVER_CERT,
    };
    esp_rmaker_ota_enable(&ota_config, OTA_USING_TOPICS);
    esp_rmaker_timezone_service_enable();
    esp_rmaker_schedule_enable();

    /* ESP Insights */
    app_insights_enable();
    esp_diag_log_hook_enable(ESP_DIAG_LOG_TYPE_ERROR | ESP_DIAG_LOG_TYPE_WARNING | ESP_DIAG_LOG_TYPE_EVENT);
#if CONFIG_DIAG_ENABLE_VARIABLES
    esp_diag_variable_register("light", "light_power", "Light Power", "Light.Device", ESP_DIAG_DATA_TYPE_STR);
    esp_diag_variable_register("light", "brightness", "Brightness", "Light.Device", ESP_DIAG_DATA_TYPE_UINT);
    esp_diag_variable_register("lumina", "fsm_mode", "FSM Mode", "LUMINA.State", ESP_DIAG_DATA_TYPE_STR);
    esp_diag_variable_register("lumina", "presence", "Radar Presence", "LUMINA.Sensor", ESP_DIAG_DATA_TYPE_BOOL);
    esp_diag_variable_register("lumina", "ambient_lux", "Ambient Lux", "LUMINA.Sensor", ESP_DIAG_DATA_TYPE_INT);
    esp_diag_variable_register("power", "pm_mode", "Power Mode", "Power.Management", ESP_DIAG_DATA_TYPE_STR);
    esp_diag_variable_register("power", "apb_lock", "APB Lock State", "Power.Management", ESP_DIAG_DATA_TYPE_STR);
    esp_diag_variable_register("power", "cpu_freq_mhz", "CPU Frequency", "Power.Management", ESP_DIAG_DATA_TYPE_UINT);
    esp_diag_variable_register("power", "apb_freq_mhz", "APB Frequency", "Power.Management", ESP_DIAG_DATA_TYPE_UINT);
#endif

    esp_rmaker_start();

    esp_err_t err = app_wifi_start(POP_TYPE_RANDOM);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Could not start Wi-Fi. Running in offline automation mode.");
    }

    /* Mark OTA image valid after successful initialization */
    esp_ota_mark_app_valid_cancel_rollback();

    bool last_presence = false;
    int last_lux = -1;
    char last_suggestion[48] = "";

    while (1) {
        char time_str[16], alm_str[16], suggest_str[48];
        lumina_sensor_data_t sensor;
        sensor_service_get_data(&sensor);

        alarm_service_get_time_str(time_str, sizeof(time_str));
        alarm_service_get_alarm_str(alm_str, sizeof(alm_str));
        const char *mode_str = sleep_fsm_state_to_str(sleep_fsm_get_state());

        sensor_oled_update_status(time_str, mode_str, alm_str, s_wifi_connected);

        int lux_int = (int)sensor.ambient_lux;
        if (s_ctrl_dev && s_wifi_connected) {
            if (sensor.presence != last_presence) {
                last_presence = sensor.presence;
                esp_rmaker_param_update_and_report(
                    esp_rmaker_device_get_param_by_name(s_ctrl_dev, "Presence"),
                    esp_rmaker_bool(last_presence));
            }
            if (abs(lux_int - last_lux) >= 5) {
                last_lux = lux_int;
                esp_rmaker_param_update_and_report(
                    esp_rmaker_device_get_param_by_name(s_ctrl_dev, "AmbientLux"),
                    esp_rmaker_int(last_lux));
            }
            habit_learning_get_suggestion(suggest_str, sizeof(suggest_str), NULL, NULL);
            if (strcmp(suggest_str, last_suggestion) != 0) {
                snprintf(last_suggestion, sizeof(last_suggestion), "%s", suggest_str);
                esp_rmaker_param_update_and_report(
                    esp_rmaker_device_get_param_by_name(s_ctrl_dev, "HabitSuggestion"),
                    esp_rmaker_str(last_suggestion));
            }
        }

#if CONFIG_DIAG_ENABLE_VARIABLES
        esp_diag_variable_add_str("fsm_mode", mode_str);
        esp_diag_variable_add_bool("presence", sensor.presence);
        esp_diag_variable_add_int("ambient_lux", lux_int);
        board_pm_report_insights();
#endif

        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}
