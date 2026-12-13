#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "driver/i2c_master.h"

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * LUMINA ESP32-C3 Pinmap (USB Serial/JTAG on GPIO18/19)
 * Avoid GPIO2/8/9? Note: GPIO8 is onboard WS2812 on ESP32-C3-DevKitM-1,
 * GPIO9 is BOOT button. For external 5V LED strip, you can change
 * LUMINA_LED_STRIP_GPIO to 10 per the hardware plan.
 * ========================================================================= */
#define LUMINA_LED_STRIP_GPIO       8
#define LUMINA_LED_STRIP_COUNT      16
#define LUMINA_PATH_LED_COUNT       6   /* First N LEDs used as low-glare path light */

#define LUMINA_RADAR_UART_NUM       UART_NUM_1
#define LUMINA_RADAR_TX_GPIO        5   /* ESP TX -> HLK-LD2401 RX */
#define LUMINA_RADAR_RX_GPIO        4   /* ESP RX <- HLK-LD2401 TX */
#define LUMINA_RADAR_OUT_GPIO       3   /* HLK-LD2401 OUT (3.3V, HIGH = presence) */
#define LUMINA_RADAR_BAUD_RATE      256000

#define LUMINA_I2C_PORT             I2C_NUM_0
#define LUMINA_I2C_SDA_GPIO         6
#define LUMINA_I2C_SCL_GPIO         7
#define LUMINA_I2C_FREQ_HZ          100000

#define LUMINA_BUZZER_GPIO          1
#define LUMINA_BTN_BOOT_GPIO        9   /* Active-low BOOT/Control button */
#define LUMINA_BTN_STOP_GPIO        20  /* Optional external Alarm Stop/Snooze button */

esp_err_t board_support_init(void);
i2c_master_bus_handle_t board_get_i2c_bus(void);

/* Buzzer control */
esp_err_t board_buzzer_set(bool on, uint32_t freq_hz);

/* Power Management (DFS & Light Sleep) */
esp_err_t board_pm_init(void);
esp_err_t board_pm_lock_acquire(void);
esp_err_t board_pm_lock_release(void);
bool board_pm_is_lock_acquired(void);
void board_pm_report_insights(void);

#ifdef __cplusplus
}
#endif
