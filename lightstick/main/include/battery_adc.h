#pragma once

#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t battery_adc_init(void);
int battery_adc_get_mv(void);
uint8_t battery_adc_get_pct(void);

#ifdef __cplusplus
}
#endif
