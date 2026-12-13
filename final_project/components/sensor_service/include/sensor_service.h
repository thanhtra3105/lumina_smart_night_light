#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    RADAR_TARGET_NONE = 0,
    RADAR_TARGET_MOVING = 1,
    RADAR_TARGET_STATIONARY = 2,
    RADAR_TARGET_BOTH = 3,
} radar_target_state_t;

typedef struct {
    bool presence;              /* Debounced presence (OUT pin or UART) */
    bool moving;                /* Active movement detected */
    radar_target_state_t target_state;
    uint16_t moving_dist_cm;
    uint8_t moving_energy;
    uint16_t still_dist_cm;
    uint8_t still_energy;
    bool uart_healthy;

    float ambient_lux;
    bool bh1750_healthy;
    bool oled_healthy;
} lumina_sensor_data_t;

esp_err_t sensor_service_init(void);
void sensor_service_get_data(lumina_sensor_data_t *out_data);

/* OLED status update helper */
void sensor_oled_update_status(const char *time_str, const char *mode_str,
                               const char *alarm_str, bool wifi_ok);

#ifdef __cplusplus
}
#endif
