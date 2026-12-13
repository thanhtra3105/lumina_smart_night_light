#include "mpu6050_shake.h"

#include <math.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "sdkconfig.h"

#include "app_priv.h"
#include "mode_manager.h"

static const char *TAG = "mpu6050";

#define MPU_ADDR_PRIMARY    0x68
#define MPU_ADDR_ALT        0x69
#define MPU_REG_PWR_MGMT_1  0x6B
#define MPU_REG_ACCEL_CFG   0x1C
#define MPU_REG_ACCEL_XOUT  0x3B
#define MPU_REG_WHO_AM_I    0x75

#define SHAKE_DELTA_G       0.80f
#define SHAKE_PEAK_G        1.75f
#define SHAKE_COOLDOWN_MS   700

#define MOTION_WAKE_DELTA_G 0.12f
#define INACTIVITY_SLEEP_MS 60000

static i2c_master_dev_handle_t s_mpu_dev = NULL;
static volatile int64_t s_last_activity_ms = 0;

void mpu6050_reset_inactivity(void)
{
    s_last_activity_ms = esp_timer_get_time() / 1000;
}

static esp_err_t mpu_write_reg(uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = { reg, val };
    return i2c_master_transmit(s_mpu_dev, buf, sizeof(buf), 100);
}

static esp_err_t mpu_read_regs(uint8_t reg, uint8_t *out, size_t len)
{
    return i2c_master_transmit_receive(s_mpu_dev, &reg, 1, out, len, 100);
}

static void mpu_task(void *arg)
{
    float prev_mag = 1.0f;
    int64_t last_shake_ms = 0;
    int64_t last_err_ms = 0;
    s_last_activity_ms = esp_timer_get_time() / 1000;

    while (1) {
        if (mode_manager_is_sleeping()) {
            vTaskDelay(pdMS_TO_TICKS(200));
            s_last_activity_ms = esp_timer_get_time() / 1000;
            continue;
        }

        uint8_t raw[6] = {0};
        esp_err_t err = mpu_read_regs(MPU_REG_ACCEL_XOUT, raw, sizeof(raw));
        int64_t now_ms = esp_timer_get_time() / 1000;

        if (err == ESP_OK) {
            int16_t ax = (int16_t)((raw[0] << 8) | raw[1]);
            int16_t ay = (int16_t)((raw[2] << 8) | raw[3]);
            int16_t az = (int16_t)((raw[4] << 8) | raw[5]);

            /* +/-8g range -> 4096 LSB/g */
            float gx = ax / 4096.0f;
            float gy = ay / 4096.0f;
            float gz = az / 4096.0f;
            float mag = sqrtf(gx * gx + gy * gy + gz * gz);
            float delta = fabsf(mag - prev_mag);
            prev_mag = 0.6f * prev_mag + 0.4f * mag;

            if (delta > MOTION_WAKE_DELTA_G) {
                s_last_activity_ms = now_ms;
            }

            if ((delta > SHAKE_DELTA_G || mag > SHAKE_PEAK_G) &&
                (now_ms - last_shake_ms) > SHAKE_COOLDOWN_MS) {
                last_shake_ms = now_ms;
                s_last_activity_ms = now_ms;
                ESP_LOGI(TAG, ">>> SHAKE DETECTED! (mag=%.2fg, delta=%.2fg)", mag, delta);
                mode_manager_on_shake();
            }

            if ((now_ms - s_last_activity_ms) >= INACTIVITY_SLEEP_MS) {
                ESP_LOGI(TAG, "No motion for %d s -> entering Auto Light Sleep",
                         INACTIVITY_SLEEP_MS / 1000);
                app_pm_enter_light_sleep();
                s_last_activity_ms = esp_timer_get_time() / 1000;
                prev_mag = 1.0f;
            }
        } else if ((now_ms - last_err_ms) >= 2000) {
            last_err_ms = now_ms;
            ESP_LOGW(TAG, "MPU6050 I2C read failed: %s", esp_err_to_name(err));
        }
        vTaskDelay(pdMS_TO_TICKS(40)); /* 25 Hz polling */
    }
}

esp_err_t mpu6050_shake_init(void)
{
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = CONFIG_LIGHTSTICK_I2C_SDA_GPIO,
        .scl_io_num = CONFIG_LIGHTSTICK_I2C_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };

    i2c_master_bus_handle_t bus_handle = NULL;
    esp_err_t err = i2c_new_master_bus(&bus_cfg, &bus_handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "I2C bus init failed (%s), shake disabled", esp_err_to_name(err));
        return err;
    }

    uint8_t addr = MPU_ADDR_PRIMARY;
    if (i2c_master_probe(bus_handle, MPU_ADDR_PRIMARY, 100) != ESP_OK) {
        if (i2c_master_probe(bus_handle, MPU_ADDR_ALT, 100) == ESP_OK) {
            addr = MPU_ADDR_ALT;
        } else {
            ESP_LOGW(TAG, "MPU6050 not detected on SDA=GPIO%d SCL=GPIO%d, shake disabled",
                     CONFIG_LIGHTSTICK_I2C_SDA_GPIO, CONFIG_LIGHTSTICK_I2C_SCL_GPIO);
            i2c_del_master_bus(bus_handle);
            return ESP_ERR_NOT_FOUND;
        }
    }

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = addr,
        .scl_speed_hz = 400000,
    };
    err = i2c_master_bus_add_device(bus_handle, &dev_cfg, &s_mpu_dev);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "MPU6050 add device failed: %s", esp_err_to_name(err));
        return err;
    }

    /* Wake up MPU6050 and configure +/-8g range */
    mpu_write_reg(MPU_REG_PWR_MGMT_1, 0x00);
    vTaskDelay(pdMS_TO_TICKS(20));
    mpu_write_reg(MPU_REG_ACCEL_CFG, 0x10);

    uint8_t who = 0;
    mpu_read_regs(MPU_REG_WHO_AM_I, &who, 1);

    xTaskCreate(mpu_task, "mpu_shake", 2560, NULL, 3, NULL);
    ESP_LOGI(TAG, "MPU6050 ready at 0x%02X (WHO_AM_I=0x%02X, SDA=GPIO%d, SCL=GPIO%d)",
             addr, who, CONFIG_LIGHTSTICK_I2C_SDA_GPIO, CONFIG_LIGHTSTICK_I2C_SCL_GPIO);
    return ESP_OK;
}
