#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    LUMINA_MODE_IDLE = 0,
    LUMINA_MODE_PRE_SLEEP,
    LUMINA_MODE_SLEEP_ARMED,
    LUMINA_MODE_NIGHT_EXIT,
    LUMINA_MODE_RETURN_TO_BED,
    LUMINA_MODE_SUNRISE,
    LUMINA_MODE_ALARM_RINGING,
    LUMINA_MODE_MANUAL_OVERRIDE,
} lumina_fsm_state_t;

typedef struct {
    bool auto_mode;             /* Enable night navigation automation */
    uint8_t sleep_fade_min;     /* 1 - 60 min */
    uint8_t path_brightness;    /* 1 - 20 % */
    uint16_t exit_debounce_ms;  /* 3000 - 10000 ms */
    uint32_t cooldown_ms;       /* 30000 - 60000 ms */
} lumina_fsm_config_t;

typedef void (*lumina_fsm_change_cb_t)(lumina_fsm_state_t new_state);

esp_err_t sleep_fsm_init(const lumina_fsm_config_t *cfg, lumina_fsm_change_cb_t cb);
void sleep_fsm_update_config(const lumina_fsm_config_t *cfg);

/* Commands */
void sleep_fsm_trigger_sleep_now(void);
void sleep_fsm_cancel_sleep(void);
void sleep_fsm_notify_manual_override(void);
void sleep_fsm_set_sunrise_active(bool active);
void sleep_fsm_set_alarm_ringing(bool ringing);

lumina_fsm_state_t sleep_fsm_get_state(void);
const char *sleep_fsm_state_to_str(lumina_fsm_state_t state);

#ifdef __cplusplus
}
#endif
