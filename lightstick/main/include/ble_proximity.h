#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t ble_proximity_init(void);
void ble_proximity_allow_init(void);
void ble_proximity_set_active(bool active, int8_t rssi_threshold_dbm);
void ble_proximity_set_preferred_color(uint16_t hue, uint8_t sat);
void ble_proximity_update_leader_color(uint16_t hue, uint8_t sat);
bool ble_proximity_is_leader(void);

#ifdef __cplusplus
}
#endif
