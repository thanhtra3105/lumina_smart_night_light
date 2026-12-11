#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void insights_adapter_init(void);
void insights_adapter_on_wifi_ready(void);
void insights_adapter_report_periodic(const char *mode_str, const char *active_color_hex);

void insights_adapter_log_mode_change(const char *new_mode);
void insights_adapter_log_event_ignored(const char *current_mode);
void insights_adapter_log_ble_pair_result(bool success, int8_t rssi_dbm, uint32_t peer_id);

#ifdef __cplusplus
}
#endif
