#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t habit_learning_init(void);
void habit_learning_record_sleep_now(void);
bool habit_learning_get_suggestion(char *buf, size_t len, uint8_t *out_hour, uint8_t *out_min);
void habit_learning_accept_suggestion(void);
void habit_learning_clear_history(void);

#ifdef __cplusplus
}
#endif
