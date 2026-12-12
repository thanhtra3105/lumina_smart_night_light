#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t mpu6050_shake_init(void);
void mpu6050_reset_inactivity(void);

#ifdef __cplusplus
}
#endif
