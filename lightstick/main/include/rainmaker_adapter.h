#pragma once

#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t rainmaker_adapter_init_and_start(void);
void rainmaker_adapter_sync_status(void);
void rainmaker_adapter_update_battery(uint8_t pct);

#ifdef __cplusplus
}
#endif
