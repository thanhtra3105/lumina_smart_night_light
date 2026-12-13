#pragma once

#include <stdint.h>
#include "esp_err.h"
#include "lighting_engine.h"
#include "sleep_fsm.h"
#include "alarm_service.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t magic;
    uint16_t version;
    lumina_light_state_t light;
    lumina_fsm_config_t fsm;
    lumina_alarm_cfg_t alarm;
} lumina_persist_cfg_t;

esp_err_t persistence_init(lumina_persist_cfg_t *out_cfg);
void persistence_schedule_save(const lumina_persist_cfg_t *cfg);
void persistence_save_now(const lumina_persist_cfg_t *cfg);

#ifdef __cplusplus
}
#endif
