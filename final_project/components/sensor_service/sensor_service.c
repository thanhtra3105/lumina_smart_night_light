#include "sensor_service.h"
#include "board_lumina.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include <string.h>

static const char *TAG = "sensor_service";

/* External OLED helpers from oled_ssd1306.c */
esp_err_t oled_ssd1306_init(i2c_master_bus_handle_t bus);
void oled_ssd1306_draw_status(const char *time_str, const char *mode_str,
                              float lux, bool presence, const char *alarm_str, bool wifi_ok);

#define BH1750_ADDR             0x23
#define BH1750_CMD_POWER_ON     0x01
#define BH1750_CMD_CONT_H_RES   0x10

static SemaphoreHandle_t s_sensor_lock = NULL;
static lumina_sensor_data_t s_data = {0};
static i2c_master_dev_handle_t s_bh1750_dev = NULL;

/* HLK-LD2401 V1.00 report frame parser state */
static const uint8_t RADAR_HDR[4]  = {0xF4, 0xF3, 0xF2, 0xF1};
static const uint8_t RADAR_TAIL[4] = {0xF8, 0xF7, 0xF6, 0xF5};

static void parse_ld2401_frame(const uint8_t *payload, uint16_t len)
{
    /* Standard report frame: type(0x02), head(0xAA), target_state,
     * moving_dist(2B), moving_energy(1B), still_dist(2B), still_energy(1B), det_dist(2B) */
    if (len < 11) return;
    if (payload[0] != 0x02 || payload[1] != 0xAA) return;

    uint8_t state = payload[2];
    uint16_t mov_dist = (uint16_t)(payload[3] | (payload[4] << 8));
    uint8_t mov_eng = payload[5];
    uint16_t still_dist = (uint16_t)(payload[6] | (payload[7] << 8));
    uint8_t still_eng = payload[8];

    xSemaphoreTake(s_sensor_lock, portMAX_DELAY);
    s_data.target_state = (radar_target_state_t)(state & 0x03);
    s_data.moving_dist_cm = mov_dist;
    s_data.moving_energy = mov_eng;
    s_data.still_dist_cm = still_dist;
    s_data.still_energy = still_eng;
    s_data.moving = (state == RADAR_TARGET_MOVING || state == RADAR_TARGET_BOTH) && (mov_eng > 25);
    s_data.uart_healthy = true;
    xSemaphoreGive(s_sensor_lock);
}

static void radar_task(void *arg)
{
    uint8_t rx_buf[128];
    uint8_t frame_buf[64];
    size_t frame_pos = 0;
    uint16_t expected_len = 0;
    int64_t last_uart_rx_ms = 0;

    /* Debounce state for GPIO3 OUT pin */
    bool debounced_presence = false;
    int64_t presence_change_ms = 0;
    bool last_raw_out = false;

    while (1) {
        int64_t now_ms = esp_timer_get_time() / 1000;

        /* 1. Fast GPIO3 OUT pin with 500ms debounce */
        bool raw_out = (gpio_get_level(LUMINA_RADAR_OUT_GPIO) == 1);
        if (raw_out != last_raw_out) {
            last_raw_out = raw_out;
            presence_change_ms = now_ms;
        } else if ((now_ms - presence_change_ms) >= 500 && raw_out != debounced_presence) {
            debounced_presence = raw_out;
        }

        /* 2. UART1 256000 8N1 frame parser */
        int len = uart_read_bytes(LUMINA_RADAR_UART_NUM, rx_buf, sizeof(rx_buf), pdMS_TO_TICKS(50));
        if (len > 0) {
            last_uart_rx_ms = now_ms;
            for (int i = 0; i < len; i++) {
                uint8_t b = rx_buf[i];
                if (frame_pos < 4) {
                    if (b == RADAR_HDR[frame_pos]) {
                        frame_buf[frame_pos++] = b;
                    } else {
                        frame_pos = (b == RADAR_HDR[0]) ? 1 : 0;
                    }
                } else if (frame_pos < 6) {
                    frame_buf[frame_pos++] = b;
                    if (frame_pos == 6) {
                        expected_len = (uint16_t)(frame_buf[4] | (frame_buf[5] << 8));
                        if (expected_len == 0 || expected_len > 48) {
                            frame_pos = 0; /* Invalid length -> resync */
                        }
                    }
                } else {
                    if (frame_pos < sizeof(frame_buf)) {
                        frame_buf[frame_pos++] = b;
                    } else {
                        frame_pos = 0;
                        continue;
                    }
                    if (frame_pos == (size_t)(6 + expected_len + 4)) {
                        if (memcmp(&frame_buf[6 + expected_len], RADAR_TAIL, 4) == 0) {
                            parse_ld2401_frame(&frame_buf[6], expected_len);
                        }
                        frame_pos = 0;
                    }
                }
            }
        }

        xSemaphoreTake(s_sensor_lock, portMAX_DELAY);
        if (now_ms - last_uart_rx_ms > 3000) {
            s_data.uart_healthy = false;
            s_data.presence = debounced_presence;
        } else {
            s_data.presence = debounced_presence || (s_data.target_state != RADAR_TARGET_NONE);
        }
        xSemaphoreGive(s_sensor_lock);
    }
}

static void bh1750_init_probe(i2c_master_bus_handle_t bus)
{
    if (!bus) return;
    if (i2c_master_probe(bus, BH1750_ADDR, 50) != ESP_OK) {
        ESP_LOGW(TAG, "BH1750 not detected at 0x%02X (running without lux sensor)", BH1750_ADDR);
        return;
    }
    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = BH1750_ADDR,
        .scl_speed_hz = LUMINA_I2C_FREQ_HZ,
    };
    if (i2c_master_bus_add_device(bus, &dev_cfg, &s_bh1750_dev) == ESP_OK) {
        uint8_t cmd = BH1750_CMD_POWER_ON;
        i2c_master_transmit(s_bh1750_dev, &cmd, 1, 50);
        cmd = BH1750_CMD_CONT_H_RES;
        if (i2c_master_transmit(s_bh1750_dev, &cmd, 1, 50) == ESP_OK) {
            s_data.bh1750_healthy = true;
            ESP_LOGI(TAG, "BH1750 lux sensor initialized");
        }
    }
}

static void lux_task(void *arg)
{
    uint8_t buf[2];
    while (1) {
        if (s_bh1750_dev && s_data.bh1750_healthy) {
            if (i2c_master_receive(s_bh1750_dev, buf, 2, 100) == ESP_OK) {
                float raw_lux = (float)((buf[0] << 8) | buf[1]) / 1.2f;
                xSemaphoreTake(s_sensor_lock, portMAX_DELAY);
                s_data.ambient_lux = (s_data.ambient_lux * 0.7f) + (raw_lux * 0.3f);
                xSemaphoreGive(s_sensor_lock);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

esp_err_t sensor_service_init(void)
{
    s_sensor_lock = xSemaphoreCreateMutex();
    if (!s_sensor_lock) return ESP_ERR_NO_MEM;

    i2c_master_bus_handle_t bus = board_get_i2c_bus();
    bh1750_init_probe(bus);
    s_data.oled_healthy = (oled_ssd1306_init(bus) == ESP_OK);

    xTaskCreate(radar_task, "radar_task", 3072, NULL, 6, NULL);
    xTaskCreate(lux_task, "lux_task", 2048, NULL, 3, NULL);
    return ESP_OK;
}

void sensor_service_get_data(lumina_sensor_data_t *out_data)
{
    if (!out_data) return;
    xSemaphoreTake(s_sensor_lock, portMAX_DELAY);
    *out_data = s_data;
    xSemaphoreGive(s_sensor_lock);
}

void sensor_oled_update_status(const char *time_str, const char *mode_str,
                               const char *alarm_str, bool wifi_ok)
{
    if (!s_data.oled_healthy) return;
    lumina_sensor_data_t snap;
    sensor_service_get_data(&snap);
    oled_ssd1306_draw_status(time_str, mode_str, snap.ambient_lux, snap.presence, alarm_str, wifi_ok);
}
