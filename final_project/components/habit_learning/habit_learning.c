#include "habit_learning.h"
#include "esp_log.h"
#include "nvs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char *TAG = "habit_learning";
#define HABIT_NVS_NS    "lumina_habit"
#define HABIT_NVS_KEY   "samples"
#define MAX_SAMPLES     14

typedef struct {
    uint8_t count;
    uint8_t write_idx;
    uint16_t sleep_min_of_day[MAX_SAMPLES]; /* Shifted around 18:00 (0..720) for midnight wrap */
    bool accepted;
} habit_store_t;

static habit_store_t s_store = {0};

static int cmp_u16(const void *a, const void *b)
{
    uint16_t va = *(const uint16_t *)a;
    uint16_t vb = *(const uint16_t *)b;
    return (va > vb) - (va < vb);
}

static void save_store(void)
{
    nvs_handle_t h;
    if (nvs_open(HABIT_NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_blob(h, HABIT_NVS_KEY, &s_store, sizeof(s_store));
        nvs_commit(h);
        nvs_close(h);
    }
}

esp_err_t habit_learning_init(void)
{
    nvs_handle_t h;
    if (nvs_open(HABIT_NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        size_t sz = sizeof(s_store);
        nvs_get_blob(h, HABIT_NVS_KEY, &s_store, &sz);
        nvs_close(h);
    }
    return ESP_OK;
}

void habit_learning_record_sleep_now(void)
{
    time_t now = 0;
    struct tm tm_now = {0};
    time(&now);
    localtime_r(&now, &tm_now);
    if (tm_now.tm_year < (2024 - 1900)) return;

    int min_of_day = tm_now.tm_hour * 60 + tm_now.tm_min;
    /* Shift so 18:00 = 0, 23:00 = 300, 01:00 = 420 */
    int shifted = (min_of_day >= 18 * 60) ? (min_of_day - 18 * 60) : (min_of_day + 6 * 60);

    s_store.sleep_min_of_day[s_store.write_idx] = (uint16_t)shifted;
    s_store.write_idx = (s_store.write_idx + 1) % MAX_SAMPLES;
    if (s_store.count < MAX_SAMPLES) s_store.count++;
    s_store.accepted = false;
    save_store();
    ESP_LOGI(TAG, "Recorded sleep event at %02d:%02d (samples=%d)",
             tm_now.tm_hour, tm_now.tm_min, s_store.count);
}

bool habit_learning_get_suggestion(char *buf, size_t len, uint8_t *out_hour, uint8_t *out_min)
{
    if (s_store.count < 3 || s_store.accepted) {
        if (buf && len > 0) snprintf(buf, len, "None");
        return false;
    }

    uint16_t sorted[MAX_SAMPLES];
    memcpy(sorted, s_store.sleep_min_of_day, s_store.count * sizeof(uint16_t));
    qsort(sorted, s_store.count, sizeof(uint16_t), cmp_u16);

    uint16_t median = sorted[s_store.count / 2];
    uint16_t spread = sorted[s_store.count - 1] - sorted[0];
    if (spread > 90) { /* > 1.5h spread -> not stable yet */
        if (buf && len > 0) snprintf(buf, len, "Learning (%d/7)", s_store.count);
        return false;
    }

    int real_min = (median + 18 * 60) % (24 * 60);
    uint8_t hr = (uint8_t)(real_min / 60);
    uint8_t mn = (uint8_t)(real_min % 60);
    if (out_hour) *out_hour = hr;
    if (out_min) *out_min = mn;
    if (buf && len > 0) {
        snprintf(buf, len, "Sleep Mode at %02d:%02d?", hr, mn);
    }
    return true;
}

void habit_learning_accept_suggestion(void)
{
    s_store.accepted = true;
    save_store();
    ESP_LOGI(TAG, "Habit suggestion accepted by user");
}

void habit_learning_clear_history(void)
{
    memset(&s_store, 0, sizeof(s_store));
    save_store();
    ESP_LOGI(TAG, "Habit history cleared");
}
