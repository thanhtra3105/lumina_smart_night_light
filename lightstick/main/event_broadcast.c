#include "event_broadcast.h"

#include <string.h>
#include "cJSON.h"
#include "esp_log.h"
#include "mqtt_client.h"

#include "app_priv.h"
#include "mode_manager.h"

static const char *TAG = "evt_bcast";

#define EVENT_MQTT_BROKER_URI  "mqtt://broker.emqx.io:1883"
#define EVENT_MQTT_TOPIC       "lightstick/event/v1/broadcast"

static esp_mqtt_client_handle_t s_client = NULL;
static bool s_started = false;

static void handle_event_json(const char *data, int len)
{
    char *buf = malloc((size_t)len + 1);
    if (!buf) return;
    memcpy(buf, data, (size_t)len);
    buf[len] = '\0';

    cJSON *root = cJSON_Parse(buf);
    free(buf);
    if (!root) {
        ESP_LOGW(TAG, "Invalid event JSON");
        return;
    }

    uint32_t rev = 1;
    ls_event_scene_t scene = LS_SCENE_SOLID;
    uint32_t interval_ms = 2000;
    int64_t start_ms = 0;

    cJSON *j_rev = cJSON_GetObjectItem(root, "rev");
    if (cJSON_IsNumber(j_rev)) rev = (uint32_t)j_rev->valueint;

    cJSON *j_scene = cJSON_GetObjectItem(root, "scene");
    if (cJSON_IsNumber(j_scene)) scene = (ls_event_scene_t)j_scene->valueint;

    cJSON *j_intv = cJSON_GetObjectItem(root, "interval_ms");
    if (cJSON_IsNumber(j_intv) && j_intv->valueint >= 200) {
        interval_ms = (uint32_t)j_intv->valueint;
    }

    cJSON *j_start = cJSON_GetObjectItem(root, "start_epoch_ms");
    if (cJSON_IsNumber(j_start) && j_start->valuedouble > 0) {
        start_ms = (int64_t)j_start->valuedouble;
    }

    ls_hsv_t colors[LS_EVENT_MAX_COLORS];
    uint8_t count = 0;

    cJSON *j_colors = cJSON_GetObjectItem(root, "colors");
    if (cJSON_IsArray(j_colors)) {
        int arr_sz = cJSON_GetArraySize(j_colors);
        for (int i = 0; i < arr_sz && count < LS_EVENT_MAX_COLORS; i++) {
            cJSON *item = cJSON_GetArrayItem(j_colors, i);
            if (cJSON_IsString(item) && item->valuestring) {
                uint16_t h;
                uint8_t s, v;
                if (ls_hex_to_hsv(item->valuestring, &h, &s, &v)) {
                    colors[count++] = (ls_hsv_t){ .h = h, .s = s, .v = 100 };
                }
            }
        }
    }

    if (count > 0) {
        mode_manager_set_event_sequence(colors, count, interval_ms, start_ms, scene, rev);
    }
    cJSON_Delete(root);
}

static void mqtt_event_handler(void *handler_args, esp_event_base_t base,
                               int32_t event_id, void *event_data)
{
    esp_mqtt_event_handle_t event = (esp_mqtt_event_handle_t)event_data;
    switch ((esp_mqtt_event_id_t)event_id) {
    case MQTT_EVENT_CONNECTED:
        ESP_LOGI(TAG, "Connected to Event Broadcast broker, subscribing %s", EVENT_MQTT_TOPIC);
        esp_mqtt_client_subscribe(s_client, EVENT_MQTT_TOPIC, 1);
        break;

    case MQTT_EVENT_DATA:
        if (event->topic_len > 0 &&
            strncmp(event->topic, EVENT_MQTT_TOPIC, event->topic_len) == 0 &&
            event->data && event->data_len > 0) {
            ESP_LOGI(TAG, "Received event broadcast (%d bytes)", event->data_len);
            handle_event_json(event->data, event->data_len);
        }
        break;

    case MQTT_EVENT_DISCONNECTED:
        ESP_LOGW(TAG, "Event broadcast MQTT disconnected (will auto-reconnect)");
        break;

    default:
        break;
    }
}

esp_err_t event_broadcast_start(void)
{
    if (s_started) return ESP_OK;
    s_started = true;

    esp_mqtt_client_config_t cfg = {
        .broker.address.uri = EVENT_MQTT_BROKER_URI,
        .task.stack_size = 3072,
    };

    s_client = esp_mqtt_client_init(&cfg);
    if (!s_client) {
        s_started = false;
        return ESP_FAIL;
    }

    esp_mqtt_client_register_event(s_client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
    return esp_mqtt_client_start(s_client);
}
