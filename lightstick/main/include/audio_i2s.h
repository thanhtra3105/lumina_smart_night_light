#pragma once

#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t audio_i2s_init(void);
void audio_i2s_set_active(bool active);

#ifdef __cplusplus
}
#endif
