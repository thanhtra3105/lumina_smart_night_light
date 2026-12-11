#include "ble_proximity.h"

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "esp_timer.h"

#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"

#include "mode_manager.h"
#include "insights_adapter.h"

static const char *TAG = "ble_prox";

#define LS_MFG_MAGIC         0x4C53 /* "LS" */
#define PROX_HYSTERESIS_DBM  15
#define PROX_ENTER_MS        800
#define PROX_EXIT_MS         2000
#define PROX_PROPOSE_TO_MS   3000
#define PROX_COOLDOWN_MS     3000
#define PROX_PEER_STALE_MS   3000

typedef enum {
    PROX_STATE_IDLE = 0,
    PROX_STATE_PROPOSE = 1,
    PROX_STATE_PAIRED = 2,
} prox_proto_state_t;

typedef struct __attribute__((packed)) {
    uint16_t magic;
    uint32_t node_id;
    uint8_t mode;
    uint8_t state;
    uint32_t peer_id;
    uint16_t hue;
    uint8_t sat;
    uint8_t seq;
} ls_ble_beacon_t;

static uint32_t s_self_id = 0;
static uint8_t s_own_addr_type = BLE_OWN_ADDR_PUBLIC;
static bool s_ble_ready = false;
static bool s_active = false;
static int8_t s_enter_thresh = -65;

static prox_proto_state_t s_state = PROX_STATE_IDLE;
static uint32_t s_peer_id = 0;
static float s_ema_rssi = -100.0f;
static bool s_has_peer = false;
static int64_t s_enter_since_ms = 0;
static int64_t s_exit_since_ms = 0;
static int64_t s_last_seen_ms = 0;
static int64_t s_propose_start_ms = 0;
static int64_t s_cooldown_until_ms = 0;
static int64_t s_last_rssi_log_ms = 0;
static uint16_t s_shared_hue = 60;
static uint8_t s_shared_sat = 100;
static uint16_t s_pref_hue = 180;
static uint8_t s_pref_sat = 100;
static uint8_t s_seq = 0;

/* Deferred callbacks so NimBLE host task never blocks on MQTT/NVS */
static volatile bool s_notify_pair_pending = false;
static volatile bool s_notify_paired = false;
static volatile uint16_t s_notify_hue = 0;
static volatile uint8_t s_notify_sat = 100;

static volatile bool s_notify_insight_pending = false;
static volatile bool s_notify_insight_ok = false;
static volatile int8_t s_notify_insight_rssi = -100;
static volatile uint32_t s_notify_insight_peer = 0;

static void schedule_pair_notify(bool paired, uint16_t hue, uint8_t sat)
{
    s_notify_paired = paired;
    s_notify_hue = hue;
    s_notify_sat = sat;
    s_notify_pair_pending = true;
}

static void schedule_insight_notify(bool ok, int8_t rssi, uint32_t peer_id)
{
    s_notify_insight_ok = ok;
    s_notify_insight_rssi = rssi;
    s_notify_insight_peer = peer_id;
    s_notify_insight_pending = true;
}

static int64_t now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

static void start_advertising(void);
static void start_scanning(void);
static int ble_gap_event_cb(struct ble_gap_event *event, void *arg);

static void update_adv_data(void)
{
    if (!s_ble_ready || !s_active) return;

    bool was_adv = ble_gap_adv_active();
    if (was_adv) {
        ble_gap_adv_stop();
    }

    ls_ble_beacon_t payload = {
        .magic = LS_MFG_MAGIC,
        .node_id = s_self_id,
        .mode = (uint8_t)LS_MODE_PROXIMITY,
        .state = (uint8_t)s_state,
        .peer_id = s_peer_id,
        .hue = s_shared_hue,
        .sat = s_shared_sat,
        .seq = s_seq,
    };

    struct ble_hs_adv_fields fields;
    memset(&fields, 0, sizeof(fields));
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.mfg_data = (uint8_t *)&payload;
    fields.mfg_data_len = sizeof(payload);

    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        ESP_LOGW(TAG, "ble_gap_adv_set_fields rc=%d", rc);
    }

    if (was_adv) {
        struct ble_gap_adv_params adv_params;
        memset(&adv_params, 0, sizeof(adv_params));
        adv_params.conn_mode = BLE_GAP_CONN_MODE_NON;
        adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;
        adv_params.itvl_min = BLE_GAP_ADV_ITVL_MS(120);
        adv_params.itvl_max = BLE_GAP_ADV_ITVL_MS(180);
        ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER,
                          &adv_params, ble_gap_event_cb, NULL);
    }
}

static void reset_to_idle(bool with_cooldown)
{
    bool was_paired = (s_state == PROX_STATE_PAIRED);
    s_state = PROX_STATE_IDLE;
    s_peer_id = 0;
    s_has_peer = false;
    s_enter_since_ms = 0;
    s_exit_since_ms = 0;
    if (with_cooldown) {
        s_cooldown_until_ms = now_ms() + PROX_COOLDOWN_MS;
    }
    if (was_paired) {
        schedule_pair_notify(false, 0, 0);
    }
    update_adv_data();
}

static void handle_peer_beacon(const ls_ble_beacon_t *b, int8_t rssi)
{
    if (b->magic != LS_MFG_MAGIC || b->node_id == s_self_id) return;
    if (b->mode != LS_MODE_PROXIMITY) return;

    int64_t t = now_ms();
    if (t < s_cooldown_until_ms) return;

    if (!s_has_peer || s_peer_id != b->node_id) {
        /* Pick strongest/first valid peer when idle */
        if (s_state != PROX_STATE_IDLE) return;
        s_peer_id = b->node_id;
        s_ema_rssi = (float)rssi;
        s_has_peer = true;
        s_enter_since_ms = 0;
        s_exit_since_ms = 0;
    } else {
        s_ema_rssi = 0.7f * s_ema_rssi + 0.3f * (float)rssi;
    }

    s_last_seen_ms = t;
    int8_t filt_rssi = (int8_t)s_ema_rssi;

    if ((t - s_last_rssi_log_ms) >= 400) {
        s_last_rssi_log_ms = t;
        const char *st_str = (s_state == PROX_STATE_PAIRED) ? "PAIRED"
                             : (s_state == PROX_STATE_PROPOSE ? "PROPOSE" : "SEARCH");
        ESP_LOGI(TAG, "RSSI peer=0x%08lX raw=%d ema=%d dBm (enter>=%d, exit<%d) state=%s role=%s",
                 (unsigned long)b->node_id, (int)rssi, (int)filt_rssi,
                 (int)s_enter_thresh, (int)(s_enter_thresh - PROX_HYSTERESIS_DBM),
                 st_str, (s_self_id > b->node_id) ? "Leader" : "Follower");
    }

    if (s_state == PROX_STATE_IDLE) {
        if (filt_rssi >= s_enter_thresh) {
            if (s_enter_since_ms == 0) {
                s_enter_since_ms = t;
            } else if ((t - s_enter_since_ms) >= PROX_ENTER_MS) {
                /* Leader election: higher node_id initiates PROPOSE */
                if (s_self_id > b->node_id) {
                    s_shared_hue = s_pref_hue;
                    s_shared_sat = s_pref_sat;
                    s_state = PROX_STATE_PROPOSE;
                    s_propose_start_ms = t;
                    s_seq++;
                    update_adv_data();
                    ESP_LOGI(TAG, "Leader PROPOSE -> peer 0x%08lX hue=%u (ema=%d dBm)",
                             (unsigned long)b->node_id, s_shared_hue, filt_rssi);
                } else if (b->state == PROX_STATE_PROPOSE && b->peer_id == s_self_id) {
                    /* Follower accepts Leader's proposal */
                    s_shared_hue = b->hue;
                    s_shared_sat = b->sat;
                    s_state = PROX_STATE_PAIRED;
                    s_seq++;
                    update_adv_data();
                    schedule_pair_notify(true, s_shared_hue, s_shared_sat);
                    schedule_insight_notify(true, filt_rssi, b->node_id);
                    ESP_LOGI(TAG, "Follower PAIRED with 0x%08lX hue=%u (ema=%d dBm)",
                             (unsigned long)b->node_id, s_shared_hue, filt_rssi);
                }
            }
        } else {
            s_enter_since_ms = 0;
        }
    } else if (s_state == PROX_STATE_PROPOSE) {
        if (b->peer_id == s_self_id && b->state == PROX_STATE_PAIRED) {
            s_state = PROX_STATE_PAIRED;
            s_seq++;
            update_adv_data();
            schedule_pair_notify(true, s_shared_hue, s_shared_sat);
            schedule_insight_notify(true, filt_rssi, b->node_id);
            ESP_LOGI(TAG, "Leader PAIRED ACK from 0x%08lX hue=%u (ema=%d dBm)",
                     (unsigned long)b->node_id, s_shared_hue, filt_rssi);
        }
    } else if (s_state == PROX_STATE_PAIRED) {
        /* Follower tracks live color updates from Leader's beacon */
        if (s_self_id < b->node_id && b->node_id == s_peer_id &&
            (b->hue != s_shared_hue || b->sat != s_shared_sat)) {
            s_shared_hue = b->hue;
            s_shared_sat = b->sat;
            schedule_pair_notify(true, s_shared_hue, s_shared_sat);
            ESP_LOGI(TAG, "Follower color updated from Leader -> hue=%u sat=%u",
                     s_shared_hue, s_shared_sat);
        }

        int8_t exit_thresh = s_enter_thresh - PROX_HYSTERESIS_DBM;
        if (filt_rssi < exit_thresh) {
            if (s_exit_since_ms == 0) {
                s_exit_since_ms = t;
            } else if ((t - s_exit_since_ms) >= PROX_EXIT_MS) {
                ESP_LOGI(TAG, "Peer 0x%08lX moved away (ema=%d < %d), unpairing",
                         (unsigned long)s_peer_id, filt_rssi, exit_thresh);
                reset_to_idle(true);
            }
        } else {
            s_exit_since_ms = 0;
        }
    }
}

static int ble_gap_event_cb(struct ble_gap_event *event, void *arg)
{
    if (event->type == BLE_GAP_EVENT_DISC) {
        struct ble_hs_adv_fields fields;
        if (ble_hs_adv_parse_fields(&fields, event->disc.data, event->disc.length_data) == 0) {
            if (fields.mfg_data != NULL && fields.mfg_data_len == sizeof(ls_ble_beacon_t)) {
                ls_ble_beacon_t beacon;
                memcpy(&beacon, fields.mfg_data, sizeof(beacon));
                handle_peer_beacon(&beacon, event->disc.rssi);
            }
        }
    } else if (event->type == BLE_GAP_EVENT_DISC_COMPLETE) {
        if (s_active && s_ble_ready) {
            start_scanning();
        }
    }
    return 0;
}

static void start_advertising(void)
{
    if (!s_ble_ready || !s_active) return;
    if (ble_gap_adv_active()) return;

    update_adv_data();

    struct ble_gap_adv_params adv_params;
    memset(&adv_params, 0, sizeof(adv_params));
    adv_params.conn_mode = BLE_GAP_CONN_MODE_NON;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;
    adv_params.itvl_min = BLE_GAP_ADV_ITVL_MS(120);
    adv_params.itvl_max = BLE_GAP_ADV_ITVL_MS(180);

    int rc = ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER,
                               &adv_params, ble_gap_event_cb, NULL);
    if (rc != 0 && rc != BLE_HS_EALREADY) {
        ESP_LOGW(TAG, "ble_gap_adv_start rc=%d", rc);
    }
}

static void start_scanning(void)
{
    if (!s_ble_ready || !s_active) return;
    if (ble_gap_disc_active()) return;

    struct ble_gap_disc_params disc_params;
    memset(&disc_params, 0, sizeof(disc_params));
    disc_params.passive = 1;
    disc_params.filter_duplicates = 0;
    /* Low-duty scan for Wi-Fi coexistence */
    disc_params.itvl = BLE_GAP_SCAN_ITVL_MS(200);
    disc_params.window = BLE_GAP_SCAN_WIN_MS(50);

    int rc = ble_gap_disc(s_own_addr_type, BLE_HS_FOREVER, &disc_params, ble_gap_event_cb, NULL);
    if (rc != 0 && rc != BLE_HS_EALREADY) {
        ESP_LOGW(TAG, "ble_gap_disc rc=%d", rc);
    }
}

static void stop_ble_activity(void)
{
    if (!s_ble_ready) return;
    if (ble_gap_disc_active()) {
        ble_gap_disc_cancel();
    }
    if (ble_gap_adv_active()) {
        ble_gap_adv_stop();
    }
}

static void ble_on_sync(void)
{
    int rc = ble_hs_util_ensure_addr(0);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_hs_util_ensure_addr failed: %d", rc);
        return;
    }
    rc = ble_hs_id_infer_auto(0, &s_own_addr_type);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_hs_id_infer_auto failed: %d", rc);
        return;
    }
    s_ble_ready = true;
    ESP_LOGI(TAG, "NimBLE synced (self_id=0x%08lX)", (unsigned long)s_self_id);
    if (s_active) {
        start_advertising();
        start_scanning();
    }
}

static void nimble_host_task(void *param)
{
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static void prox_watchdog_task(void *arg)
{
    while (1) {
        if (s_notify_pair_pending) {
            s_notify_pair_pending = false;
            mode_manager_on_proximity_paired(s_notify_paired, s_notify_hue, s_notify_sat);
        }
        if (s_notify_insight_pending) {
            s_notify_insight_pending = false;
            insights_adapter_log_ble_pair_result(s_notify_insight_ok, s_notify_insight_rssi,
                                                 s_notify_insight_peer);
        }
        if (s_active && s_ble_ready) {
            int64_t t = now_ms();
            if (s_state == PROX_STATE_PROPOSE && (t - s_propose_start_ms) > PROX_PROPOSE_TO_MS) {
                ESP_LOGW(TAG, "PROPOSE timeout for peer 0x%08lX", (unsigned long)s_peer_id);
                insights_adapter_log_ble_pair_result(false, (int8_t)s_ema_rssi, s_peer_id);
                reset_to_idle(true);
            } else if (s_has_peer && (t - s_last_seen_ms) > PROX_PEER_STALE_MS) {
                ESP_LOGI(TAG, "Peer 0x%08lX stale/lost", (unsigned long)s_peer_id);
                reset_to_idle(false);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(150));
    }
}

static bool s_inited = false;
static bool s_init_allowed = false;

void ble_proximity_allow_init(void)
{
    s_init_allowed = true;
}

esp_err_t ble_proximity_init(void)
{
    if (s_inited) return ESP_OK;
    s_inited = true;

    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    s_self_id = ((uint32_t)mac[2] << 24) | ((uint32_t)mac[3] << 16) |
                ((uint32_t)mac[4] << 8) | (uint32_t)mac[5];

    esp_err_t err = nimble_port_init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "nimble_port_init returned %s (may already be initialized)", esp_err_to_name(err));
    }

    ble_hs_cfg.sync_cb = ble_on_sync;
    ble_svc_gap_device_name_set("Lightstick");

    nimble_port_freertos_init(nimble_host_task);
    xTaskCreate(prox_watchdog_task, "prox_wdg", 3072, NULL, 3, NULL);
    return ESP_OK;
}

void ble_proximity_set_active(bool active, int8_t rssi_threshold_dbm)
{
    s_enter_thresh = rssi_threshold_dbm;
    if (active && s_init_allowed && !s_inited) {
        ble_proximity_init();
    }
    if (s_active == active) return;

    s_active = active;
    if (active) {
        reset_to_idle(false);
        if (s_ble_ready) {
            start_advertising();
            start_scanning();
        }
        ESP_LOGI(TAG, "BLE Proximity ACTIVE (threshold=%d dBm)", s_enter_thresh);
    } else {
        reset_to_idle(false);
        stop_ble_activity();
        ESP_LOGI(TAG, "BLE Proximity IDLE");
    }
}

void ble_proximity_set_preferred_color(uint16_t hue, uint8_t sat)
{
    s_pref_hue = hue % 360;
    s_pref_sat = (sat > 100) ? 100 : sat;
}

bool ble_proximity_is_leader(void)
{
    return (s_active && s_state == PROX_STATE_PAIRED && s_self_id > s_peer_id);
}

void ble_proximity_update_leader_color(uint16_t hue, uint8_t sat)
{
    s_pref_hue = hue % 360;
    s_pref_sat = (sat > 100) ? 100 : sat;

    if (s_active && s_ble_ready && s_state == PROX_STATE_PAIRED && s_self_id > s_peer_id) {
        s_shared_hue = s_pref_hue;
        s_shared_sat = s_pref_sat;
        s_seq++;
        update_adv_data();
        ESP_LOGI(TAG, "Leader broadcast new color -> hue=%u sat=%u", s_shared_hue, s_shared_sat);
    }
}
