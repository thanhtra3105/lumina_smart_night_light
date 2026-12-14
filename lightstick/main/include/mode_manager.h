#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "app_priv.h"
#include "settings_store.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t mode_manager_init(void);

ls_mode_t mode_manager_get_mode(void);
const char *mode_manager_mode_to_str(ls_mode_t mode);
bool mode_manager_str_to_mode(const char *str, ls_mode_t *out);

void mode_manager_set_mode(ls_mode_t mode);
void mode_manager_cycle_mode(void);
void mode_manager_on_action_button(void);
void mode_manager_on_shake(void);

void mode_manager_set_power(bool power);
bool mode_manager_get_power(void);
void mode_manager_set_sleeping(bool sleeping);
bool mode_manager_is_sleeping(void);

void mode_manager_set_brightness(uint8_t brightness);
uint8_t mode_manager_get_brightness(void);

/* Personal / Manual controls */
void mode_manager_set_personal_hue(uint16_t hue);
void mode_manager_set_personal_sat(uint8_t sat);
void mode_manager_set_personal_color_hex(const char *hex);
void mode_manager_set_manual_effect(ls_manual_effect_t effect);
ls_manual_effect_t mode_manager_get_manual_effect(void);
void mode_manager_set_shake_enabled(bool enabled);
bool mode_manager_get_shake_enabled(void);

/* Event controls (cached if not currently in EVENT mode) */
void mode_manager_set_event_color_hex(const char *hex);
void mode_manager_set_event_scene(ls_event_scene_t scene);
void mode_manager_set_event_rev(uint32_t rev);
void mode_manager_set_event_sequence(const ls_hsv_t *colors, uint8_t count,
                                     uint32_t interval_ms, int64_t start_ms,
                                     ls_event_scene_t scene, uint32_t rev);

/* Proximity controls & callbacks from ble_proximity */
void mode_manager_set_proximity_enabled(bool enabled);
void mode_manager_set_proximity_threshold(int8_t threshold_dbm);
int8_t mode_manager_get_proximity_threshold(void);
void mode_manager_on_proximity_paired(bool paired, uint16_t hue, uint8_t sat);

/* Audio level callback from audio_i2s */
void mode_manager_on_audio_level(uint8_t level, bool beat);

/* Snapshot getters */
void mode_manager_get_settings(ls_settings_t *out);
void mode_manager_get_active_color_hex(char *buf, size_t len);

#ifdef __cplusplus
}
#endif
