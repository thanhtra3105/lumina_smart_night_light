#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t rainmaker_adapter_init_and_start(void);
void rainmaker_adapter_sync_status(void);

#ifdef __cplusplus
}
#endif
