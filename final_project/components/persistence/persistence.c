#include "persistence.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs.h"
#include <string.h>

static const char *TAG = "persistence";
#define LUMINA_NVS_NS       "lumina_cfg"
#define LUMINA_NVS_KEY      "state_v1"
#define LUMINA_CFG_MAGIC    0x4C554D31U /* "LUM1" */
#define LUMINA_CFG_VERSION  1

static lumina_persist_cfg_t s_pending_cfg;
static esp_timer_handle_t s_save_timer = NULL;

static void set_defaults(lumina_persist_cfg_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->magic = LUMINA_CFG_MAGIC;
    cfg->version = LUMINA_CFG_VERSION;

    cfg->light.power = true;
    cfg->light.hue = 30;
    cfg->light.saturation = 85;
    cfg->light.brightness = 30;
    cfg->light.cct_kelvin = 3000;
    cfg->light.use_cct = false;
    cfg->light.scene = LUMINA_SCENE_NORMAL;
    cfg->light.path_power = false;
    cfg->light.path_brightness = 5;

    cfg->fsm.auto_mode = true;
    cfg->fsm.sleep_fade_min = 15;
    cfg->fsm.path_brightness = 5;
    cfg->fsm.exit_debounce_ms = 4000;
    cfg->fsm.cooldown_ms = 45000;

    cfg->alarm.enabled = false;
    cfg->alarm.hour = 6;
    cfg->alarm.minute = 30;
    cfg->alarm.sunrise_duration_min = 20;
    cfg->alarm.brightness_max = 80;
    cfg->alarm.snooze_min = 9;
    cfg->alarm.weekdays_mask = 0;
}

static void save_timer_cb(void *arg)
{
    persistence_save_now(&s_pending_cfg);
}

esp_err_t persistence_init(lumina_persist_cfg_t *out_cfg)
{
    if (!out_cfg) return ESP_ERR_INVALID_ARG;
    set_defaults(out_cfg);

    nvs_handle_t h;
    if (nvs_open(LUMINA_NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        lumina_persist_cfg_t loaded;
        size_t sz = sizeof(loaded);
        if (nvs_get_blob(h, LUMINA_NVS_KEY, &loaded, &sz) == ESP_OK &&
            loaded.magic == LUMINA_CFG_MAGIC &&
            loaded.version == LUMINA_CFG_VERSION) {
            *out_cfg = loaded;
            ESP_LOGI(TAG, "Loaded LUMINA config from NVS");
        } else {
            ESP_LOGW(TAG, "No valid NVS config found, using defaults");
        }
        nvs_close(h);
    }

    s_pending_cfg = *out_cfg;
    esp_timer_create_args_t timer_args = {
        .callback = save_timer_cb,
        .name = "nvs_coalesce",
    };
    esp_timer_create(&timer_args, &s_save_timer);
    return ESP_OK;
}

void persistence_schedule_save(const lumina_persist_cfg_t *cfg)
{
    if (!cfg || !s_save_timer) return;
    s_pending_cfg = *cfg;
    esp_timer_stop(s_save_timer);
    esp_timer_start_once(s_save_timer, 2000000ULL); /* 2s write coalescing */
}

void persistence_save_now(const lumina_persist_cfg_t *cfg)
{
    if (!cfg) return;
    nvs_handle_t h;
    if (nvs_open(LUMINA_NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_blob(h, LUMINA_NVS_KEY, cfg, sizeof(*cfg));
        nvs_commit(h);
        nvs_close(h);
        ESP_LOGI(TAG, "Saved LUMINA config to NVS");
    }
}
