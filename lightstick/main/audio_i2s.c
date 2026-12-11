#include "audio_i2s.h"

#include <math.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2s_std.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "sdkconfig.h"

#include "mode_manager.h"

static const char *TAG = "audio_i2s";

#define I2S_SAMPLE_RATE     16000
#define I2S_READ_SAMPLES    256

#define SILENCE_DB          45.0f
#define MIN_RANGE_DB        10.0f
#define BEAT_RATIO          1.6f
#define BEAT_GAP_MS         250

static i2s_chan_handle_t s_rx_chan = NULL;
static volatile bool s_active = false;
static bool s_chan_enabled = false;

static void audio_task(void *arg)
{
    int32_t *buf = malloc(I2S_READ_SAMPLES * sizeof(int32_t));
    if (!buf) {
        ESP_LOGE(TAG, "Failed to allocate I2S buffer");
        vTaskDelete(NULL);
        return;
    }

    float dc = 0.0f;
    float floor_db = 40.0f;
    float peak_db = 60.0f;
    float level = 0.0f;
    float slow_energy = 0.0f;
    float prev_rms = 0.0f;
    int64_t last_beat_ms = 0;

    while (1) {
        if (!s_active || !s_rx_chan) {
            if (s_chan_enabled && s_rx_chan) {
                i2s_channel_disable(s_rx_chan);
                s_chan_enabled = false;
            }
            level = 0.0f;
            mode_manager_on_audio_level(0, false);
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }

        if (!s_chan_enabled) {
            if (i2s_channel_enable(s_rx_chan) == ESP_OK) {
                s_chan_enabled = true;
            } else {
                vTaskDelay(pdMS_TO_TICKS(200));
                continue;
            }
        }

        size_t bytes_read = 0;
        esp_err_t err = i2s_channel_read(s_rx_chan, buf, I2S_READ_SAMPLES * sizeof(int32_t),
                                         &bytes_read, pdMS_TO_TICKS(100));
        if (err != ESP_OK || bytes_read == 0) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        int count = bytes_read / sizeof(int32_t);
        double sum_sq = 0.0;
        for (int i = 0; i < count; i++) {
            float sample = (float)(buf[i] >> 14);
            dc += (sample - dc) * 0.001f;
            float val = sample - dc;
            sum_sq += (double)(val * val);
        }

        float rms = sqrtf((float)(sum_sq / count));
        float db = 20.0f * log10f(rms + 1.0f);

        /* Adaptive noise floor */
        floor_db += (db - floor_db) * (db < floor_db ? 0.2f : 0.01f);

        /* Adaptive peak */
        if (db > peak_db) {
            peak_db = db;
        } else {
            peak_db -= 0.03f;
        }
        if (peak_db < floor_db + MIN_RANGE_DB) {
            peak_db = floor_db + MIN_RANGE_DB;
        }

        /* Normalized music level [0..1] */
        float target = (db - floor_db) / (peak_db - floor_db);
        if (target < 0.0f) target = 0.0f;
        if (target > 1.0f) target = 1.0f;
        if (db < SILENCE_DB) {
            target = 0.0f;
        }

        /* Smooth attack / release */
        level += (target - level) * (target > level ? 0.7f : 0.15f);

        /* Beat detection */
        float energy = rms * rms;
        slow_energy += (energy - slow_energy) * 0.03f;

        bool beat = false;
        int64_t now_ms = esp_timer_get_time() / 1000;
        if (db > SILENCE_DB &&
            energy > slow_energy * BEAT_RATIO &&
            rms > prev_rms * 1.15f &&
            (now_ms - last_beat_ms) > BEAT_GAP_MS) {
            last_beat_ms = now_ms;
            beat = true;
        }
        prev_rms = rms;

        uint8_t level_pct = (uint8_t)(level * 100.0f);
        if (level_pct < 2) level_pct = 0;
        mode_manager_on_audio_level(level_pct, beat);
    }
}

esp_err_t audio_i2s_init(void)
{
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    esp_err_t err = i2s_new_channel(&chan_cfg, NULL, &s_rx_chan);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "i2s_new_channel failed (%s), Music Sync disabled", esp_err_to_name(err));
        return err;
    }

    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(I2S_SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = CONFIG_LIGHTSTICK_I2S_BCLK_GPIO,
            .ws   = CONFIG_LIGHTSTICK_I2S_WS_GPIO,
            .dout = I2S_GPIO_UNUSED,
            .din  = CONFIG_LIGHTSTICK_I2S_DIN_GPIO,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };
    std_cfg.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;

    err = i2s_channel_init_std_mode(s_rx_chan, &std_cfg);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "i2s_channel_init_std_mode failed: %s", esp_err_to_name(err));
        i2s_del_channel(s_rx_chan);
        s_rx_chan = NULL;
        return err;
    }

    xTaskCreate(audio_task, "audio_i2s", 3072, NULL, 3, NULL);
    ESP_LOGI(TAG, "I2S INMP441 ready (BCLK=%d, WS=%d, DIN=%d)",
             CONFIG_LIGHTSTICK_I2S_BCLK_GPIO,
             CONFIG_LIGHTSTICK_I2S_WS_GPIO,
             CONFIG_LIGHTSTICK_I2S_DIN_GPIO);
    return ESP_OK;
}

void audio_i2s_set_active(bool active)
{
    s_active = active;
}
