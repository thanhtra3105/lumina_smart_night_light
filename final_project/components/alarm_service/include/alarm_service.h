#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool enabled;
    uint8_t hour;               /* 0 - 23 */
    uint8_t minute;             /* 0 - 59 */
    uint8_t sunrise_duration_min; /* 10 - 45 */
    uint8_t brightness_max;     /* 10 - 100 */
    uint8_t snooze_min;         /* 5 - 30 */
    uint8_t weekdays_mask;      /* bit0=Sun..bit6=Sat; 0 = every day */
} lumina_alarm_cfg_t;

esp_err_t alarm_service_init(const lumina_alarm_cfg_t *cfg);
void alarm_service_set_config(const lumina_alarm_cfg_t *cfg);
void alarm_service_get_config(lumina_alarm_cfg_t *out_cfg);

void alarm_service_snooze(void);
void alarm_service_stop(void);
bool alarm_service_is_ringing(void);
bool alarm_service_is_time_synced(void);
void alarm_service_get_time_str(char *buf, size_t len);
void alarm_service_get_alarm_str(char *buf, size_t len);

#ifdef __cplusplus
}
#endif
