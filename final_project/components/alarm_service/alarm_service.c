#include "alarm_service.h"
#include "board_lumina.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lighting_engine.h"
#include "sleep_fsm.h"
#include <math.h>
#include <stdio.h>
#include <time.h>

static const char *TAG = "alarm_service";

static SemaphoreHandle_t s_lock = NULL;
static lumina_alarm_cfg_t s_cfg = {
    .enabled = false,
    .hour = 6,
    .minute = 30,
    .sunrise_duration_min = 20,
    .brightness_max = 80,
    .snooze_min = 9,
    .weekdays_mask = 0,
};

static bool s_ringing = false;
static bool s_sunrise_active = false;
static int s_last_triggered_yday = -1;
static int64_t s_ring_start_ms = 0;
static int64_t s_snooze_until_ms = 0;

bool alarm_service_is_time_synced(void)
{
    time_t now = 0;
    struct tm tm_now = {0};
    time(&now);
    localtime_r(&now, &tm_now);
    return (tm_now.tm_year >= (2024 - 1900));
}

void alarm_service_get_time_str(char *buf, size_t len)
{
    if (!buf || len < 6) return;
    if (!alarm_service_is_time_synced()) {
        snprintf(buf, len, "--:--");
        return;
    }
    time_t now = 0;
    struct tm tm_now = {0};
    time(&now);
    localtime_r(&now, &tm_now);
    snprintf(buf, len, "%02d:%02d", tm_now.tm_hour, tm_now.tm_min);
}

void alarm_service_get_alarm_str(char *buf, size_t len)
{
    if (!buf || len < 10) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    snprintf(buf, len, "%02d:%02d %s", s_cfg.hour, s_cfg.minute, s_cfg.enabled ? "ON" : "OFF");
    xSemaphoreGive(s_lock);
}

static void alarm_task(void *arg)
{
    bool buzzer_phase = false;
    while (1) {
        int64_t now_ms = esp_timer_get_time() / 1000;

        xSemaphoreTake(s_lock, portMAX_DELAY);
        lumina_alarm_cfg_t cfg = s_cfg;
        bool ringing = s_ringing;
        xSemaphoreGive(s_lock);

        if (ringing) {
            /* Gentle pulsing alarm tone, auto-stop after 5 minutes */
            buzzer_phase = !buzzer_phase;
            board_buzzer_set(buzzer_phase, buzzer_phase ? 2400 : 0);
            if ((now_ms - s_ring_start_ms) >= (5 * 60000)) {
                alarm_service_stop();
            }
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        } else {
            board_buzzer_set(false, 0);
        }

        /* Check snooze wakeup */
        if (s_snooze_until_ms > 0 && now_ms >= s_snooze_until_ms) {
            xSemaphoreTake(s_lock, portMAX_DELAY);
            s_snooze_until_ms = 0;
            s_ringing = true;
            s_ring_start_ms = now_ms;
            xSemaphoreGive(s_lock);
            sleep_fsm_set_alarm_ringing(true);
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }

        if (cfg.enabled && alarm_service_is_time_synced()) {
            time_t now_sec = 0;
            struct tm tm_now = {0};
            time(&now_sec);
            localtime_r(&now_sec, &tm_now);

            bool weekday_ok = (cfg.weekdays_mask == 0) ||
                              ((cfg.weekdays_mask & (1U << tm_now.tm_wday)) != 0);
            if (weekday_ok) {
                int now_sec_of_day = tm_now.tm_hour * 3600 + tm_now.tm_min * 60 + tm_now.tm_sec;
                int alarm_sec_of_day = cfg.hour * 3600 + cfg.minute * 60;
                int sunrise_sec = (int)cfg.sunrise_duration_min * 60;
                int sunrise_start = alarm_sec_of_day - sunrise_sec;

                if (sunrise_sec > 0 && now_sec_of_day >= sunrise_start && now_sec_of_day < alarm_sec_of_day) {
                    float t = (float)(now_sec_of_day - sunrise_start) / (float)sunrise_sec;
                    if (t < 0.0f) t = 0.0f;
                    if (t > 1.0f) t = 1.0f;
                    float ease = 3.0f * t * t - 2.0f * t * t * t;
                    uint8_t bright = (uint8_t)(2.0f + ((float)cfg.brightness_max - 2.0f) * ease);
                    float warm_ratio = 1.0f - 0.5f * ease;

                    if (!s_sunrise_active) {
                        s_sunrise_active = true;
                        sleep_fsm_set_sunrise_active(true);
                    }
                    lighting_engine_apply_sunrise(bright, warm_ratio);
                } else if (now_sec_of_day >= alarm_sec_of_day &&
                           now_sec_of_day < (alarm_sec_of_day + 60) &&
                           s_last_triggered_yday != tm_now.tm_yday) {
                    s_last_triggered_yday = tm_now.tm_yday;
                    s_sunrise_active = false;
                    xSemaphoreTake(s_lock, portMAX_DELAY);
                    s_ringing = true;
                    s_ring_start_ms = now_ms;
                    xSemaphoreGive(s_lock);
                    lighting_engine_apply_sunrise(cfg.brightness_max, 0.3f);
                    sleep_fsm_set_alarm_ringing(true);
                    ESP_LOGI(TAG, "Alarm ringing at %02d:%02d", cfg.hour, cfg.minute);
                }
            }
        }

        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

esp_err_t alarm_service_init(const lumina_alarm_cfg_t *cfg)
{
    s_lock = xSemaphoreCreateMutex();
    if (!s_lock) return ESP_ERR_NO_MEM;
    if (cfg) s_cfg = *cfg;
    xTaskCreate(alarm_task, "alarm_task", 3072, NULL, 4, NULL);
    return ESP_OK;
}

void alarm_service_set_config(const lumina_alarm_cfg_t *cfg)
{
    if (!cfg) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_cfg = *cfg;
    s_last_triggered_yday = -1;
    xSemaphoreGive(s_lock);
}

void alarm_service_get_config(lumina_alarm_cfg_t *out_cfg)
{
    if (!out_cfg) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *out_cfg = s_cfg;
    xSemaphoreGive(s_lock);
}

void alarm_service_snooze(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_ringing) {
        s_ringing = false;
        s_snooze_until_ms = (esp_timer_get_time() / 1000) + ((int64_t)s_cfg.snooze_min * 60000);
        ESP_LOGI(TAG, "Alarm snoozed for %d min", s_cfg.snooze_min);
    }
    xSemaphoreGive(s_lock);
    board_buzzer_set(false, 0);
    sleep_fsm_set_alarm_ringing(false);
}

void alarm_service_stop(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_ringing = false;
    s_snooze_until_ms = 0;
    s_sunrise_active = false;
    xSemaphoreGive(s_lock);
    board_buzzer_set(false, 0);
    sleep_fsm_set_alarm_ringing(false);
    sleep_fsm_set_sunrise_active(false);
    ESP_LOGI(TAG, "Alarm stopped");
}

bool alarm_service_is_ringing(void)
{
    return s_ringing;
}
