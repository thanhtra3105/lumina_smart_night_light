#include "sleep_fsm.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lighting_engine.h"
#include "sensor_service.h"

static const char *TAG = "sleep_fsm";

static SemaphoreHandle_t s_lock = NULL;
static lumina_fsm_state_t s_state = LUMINA_MODE_IDLE;
static lumina_fsm_config_t s_cfg = {
    .auto_mode = true,
    .sleep_fade_min = 15,
    .path_brightness = 5,
    .exit_debounce_ms = 4000,
    .cooldown_ms = 45000,
};
static lumina_fsm_change_cb_t s_change_cb = NULL;

static int64_t s_state_enter_ms = 0;
static int64_t s_last_night_exit_end_ms = 0;
static int64_t s_presence_lost_since_ms = 0;
static int64_t s_presence_back_since_ms = 0;

static void set_state(lumina_fsm_state_t next)
{
    if (s_state == next) return;
    ESP_LOGI(TAG, "FSM: %s -> %s", sleep_fsm_state_to_str(s_state), sleep_fsm_state_to_str(next));
    s_state = next;
    s_state_enter_ms = esp_timer_get_time() / 1000;
    s_presence_lost_since_ms = 0;
    s_presence_back_since_ms = 0;
    if (s_change_cb) {
        s_change_cb(next);
    }
}

static void fsm_task(void *arg)
{
    while (1) {
        lumina_sensor_data_t sensor;
        sensor_service_get_data(&sensor);
        int64_t now_ms = esp_timer_get_time() / 1000;

        xSemaphoreTake(s_lock, portMAX_DELAY);
        switch (s_state) {
        case LUMINA_MODE_PRE_SLEEP: {
            uint32_t fade_ms = (s_cfg.sleep_fade_min == 0) ? 5000U : ((uint32_t)s_cfg.sleep_fade_min * 60000U);
            if ((now_ms - s_state_enter_ms) >= (int64_t)fade_ms) {
                lighting_engine_set_power(false, 500);
                set_state(LUMINA_MODE_SLEEP_ARMED);
            }
            break;
        }
        case LUMINA_MODE_SLEEP_ARMED: {
            if (!s_cfg.auto_mode) break;

            bool dark_room = (!sensor.bh1750_healthy) || (sensor.ambient_lux < 15.0f);
            bool cooldown_ok = (s_last_night_exit_end_ms == 0) ||
                               ((now_ms - s_last_night_exit_end_ms) >= (int64_t)s_cfg.cooldown_ms);

            if (!dark_room || !cooldown_ok) {
                s_presence_lost_since_ms = 0;
                break;
            }

            /* Exit bed evidence: sustained absence on bed radar or moving away */
            if (!sensor.presence || sensor.moving) {
                if (s_presence_lost_since_ms == 0) {
                    s_presence_lost_since_ms = now_ms;
                } else if ((now_ms - s_presence_lost_since_ms) >= (int64_t)s_cfg.exit_debounce_ms) {
                    lighting_engine_set_path(true, s_cfg.path_brightness, 600);
                    set_state(LUMINA_MODE_NIGHT_EXIT);
                }
            } else {
                s_presence_lost_since_ms = 0;
            }
            break;
        }
        case LUMINA_MODE_NIGHT_EXIT: {
            /* Return to bed when presence stabilizes without vigorous motion */
            if (sensor.presence && !sensor.moving) {
                if (s_presence_back_since_ms == 0) {
                    s_presence_back_since_ms = now_ms;
                } else if ((now_ms - s_presence_back_since_ms) >= 4000) {
                    set_state(LUMINA_MODE_RETURN_TO_BED);
                }
            } else {
                s_presence_back_since_ms = 0;
            }

            /* Safety timeout: auto off after 120s */
            if ((now_ms - s_state_enter_ms) >= 120000) {
                lighting_engine_set_path(false, 0, 1500);
                s_last_night_exit_end_ms = now_ms;
                set_state(LUMINA_MODE_SLEEP_ARMED);
            }
            break;
        }
        case LUMINA_MODE_RETURN_TO_BED: {
            lighting_engine_set_path(false, 0, 2000);
            s_last_night_exit_end_ms = now_ms;
            set_state(LUMINA_MODE_SLEEP_ARMED);
            break;
        }
        case LUMINA_MODE_MANUAL_OVERRIDE: {
            /* Return to IDLE after 30 minutes of manual override */
            if ((now_ms - s_state_enter_ms) >= (30 * 60000)) {
                set_state(LUMINA_MODE_IDLE);
            }
            break;
        }
        default:
            break;
        }
        xSemaphoreGive(s_lock);

        vTaskDelay(pdMS_TO_TICKS(250));
    }
}

esp_err_t sleep_fsm_init(const lumina_fsm_config_t *cfg, lumina_fsm_change_cb_t cb)
{
    s_lock = xSemaphoreCreateMutex();
    if (!s_lock) return ESP_ERR_NO_MEM;
    if (cfg) s_cfg = *cfg;
    s_change_cb = cb;
    s_state_enter_ms = esp_timer_get_time() / 1000;

    xTaskCreate(fsm_task, "sleep_fsm_task", 3072, NULL, 4, NULL);
    return ESP_OK;
}

void sleep_fsm_update_config(const lumina_fsm_config_t *cfg)
{
    if (!cfg) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_cfg = *cfg;
    xSemaphoreGive(s_lock);
}

void sleep_fsm_trigger_sleep_now(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    uint32_t fade_ms = (s_cfg.sleep_fade_min == 0) ? 5000U : ((uint32_t)s_cfg.sleep_fade_min * 60000U);
    lighting_engine_start_sleep_fade(fade_ms, 0);
    set_state(LUMINA_MODE_PRE_SLEEP);
    xSemaphoreGive(s_lock);
}

void sleep_fsm_cancel_sleep(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    lighting_engine_set_path(false, 0, 300);
    set_state(LUMINA_MODE_IDLE);
    xSemaphoreGive(s_lock);
}

void sleep_fsm_notify_manual_override(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_state != LUMINA_MODE_ALARM_RINGING) {
        lighting_engine_set_path(false, 0, 200);
        set_state(LUMINA_MODE_MANUAL_OVERRIDE);
    }
    xSemaphoreGive(s_lock);
}

void sleep_fsm_set_sunrise_active(bool active)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (active) {
        set_state(LUMINA_MODE_SUNRISE);
    } else if (s_state == LUMINA_MODE_SUNRISE) {
        set_state(LUMINA_MODE_IDLE);
    }
    xSemaphoreGive(s_lock);
}

void sleep_fsm_set_alarm_ringing(bool ringing)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (ringing) {
        set_state(LUMINA_MODE_ALARM_RINGING);
    } else if (s_state == LUMINA_MODE_ALARM_RINGING) {
        set_state(LUMINA_MODE_IDLE);
    }
    xSemaphoreGive(s_lock);
}

lumina_fsm_state_t sleep_fsm_get_state(void)
{
    return s_state;
}

const char *sleep_fsm_state_to_str(lumina_fsm_state_t state)
{
    switch (state) {
    case LUMINA_MODE_IDLE:            return "IDLE";
    case LUMINA_MODE_PRE_SLEEP:       return "PRE_SLEEP";
    case LUMINA_MODE_SLEEP_ARMED:     return "SLEEP_ARMED";
    case LUMINA_MODE_NIGHT_EXIT:      return "NIGHT_EXIT";
    case LUMINA_MODE_RETURN_TO_BED:   return "RETURN_TO_BED";
    case LUMINA_MODE_SUNRISE:         return "SUNRISE";
    case LUMINA_MODE_ALARM_RINGING:   return "ALARM_RINGING";
    case LUMINA_MODE_MANUAL_OVERRIDE: return "MANUAL_OVERRIDE";
    default:                          return "UNKNOWN";
    }
}
