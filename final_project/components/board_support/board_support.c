#include "board_lumina.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/uart.h"
#include "esp_diagnostics_variables.h"
#include "esp_idf_version.h"
#include "esp_insights.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_private/esp_clk.h"
#include "sdkconfig.h"

static const char *TAG = "board_support";

static i2c_master_bus_handle_t s_i2c_bus = NULL;
static bool s_buzzer_inited = false;
static bool s_pm_lock_acquired = false;
static esp_pm_lock_handle_t s_pm_apb_lock = NULL;

#define BUZZER_LEDC_TIMER   LEDC_TIMER_0
#define BUZZER_LEDC_MODE    LEDC_LOW_SPEED_MODE
#define BUZZER_LEDC_CH      LEDC_CHANNEL_0

static esp_err_t init_i2c_bus(void)
{
    i2c_master_bus_config_t bus_cfg = {
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .i2c_port = LUMINA_I2C_PORT,
        .scl_io_num = LUMINA_I2C_SCL_GPIO,
        .sda_io_num = LUMINA_I2C_SDA_GPIO,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    esp_err_t err = i2c_new_master_bus(&bus_cfg, &s_i2c_bus);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2C master bus init failed: %s", esp_err_to_name(err));
    }
    return err;
}

static esp_err_t init_radar_uart_and_gpio(void)
{
    gpio_config_t out_cfg = {
        .pin_bit_mask = (1ULL << LUMINA_RADAR_OUT_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&out_cfg));

    uart_config_t uart_cfg = {
        .baud_rate = LUMINA_RADAR_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    esp_err_t err = uart_driver_install(LUMINA_RADAR_UART_NUM, 512, 0, 0, NULL, 0);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Radar UART driver install failed: %s", esp_err_to_name(err));
        return err;
    }
    ESP_ERROR_CHECK(uart_param_config(LUMINA_RADAR_UART_NUM, &uart_cfg));
    ESP_ERROR_CHECK(uart_set_pin(LUMINA_RADAR_UART_NUM, LUMINA_RADAR_TX_GPIO,
                                 LUMINA_RADAR_RX_GPIO, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    return ESP_OK;
}

static esp_err_t init_buzzer(void)
{
    ledc_timer_config_t timer_cfg = {
        .speed_mode = BUZZER_LEDC_MODE,
        .timer_num = BUZZER_LEDC_TIMER,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .freq_hz = 2000,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    esp_err_t err = ledc_timer_config(&timer_cfg);
    if (err != ESP_OK) {
        return err;
    }

    ledc_channel_config_t ch_cfg = {
        .speed_mode = BUZZER_LEDC_MODE,
        .channel = BUZZER_LEDC_CH,
        .timer_sel = BUZZER_LEDC_TIMER,
        .intr_type = LEDC_INTR_DISABLE,
        .gpio_num = LUMINA_BUZZER_GPIO,
        .duty = 0,
        .hpoint = 0,
    };
    err = ledc_channel_config(&ch_cfg);
    if (err == ESP_OK) {
        s_buzzer_inited = true;
    }
    return err;
}

esp_err_t board_support_init(void)
{
    ESP_LOGI(TAG, "Initializing LUMINA board support (ESP32-C3)");
    init_i2c_bus();
    init_radar_uart_and_gpio();
    init_buzzer();
    return ESP_OK;
}

i2c_master_bus_handle_t board_get_i2c_bus(void)
{
    return s_i2c_bus;
}

esp_err_t board_buzzer_set(bool on, uint32_t freq_hz)
{
    if (!s_buzzer_inited) {
        return ESP_ERR_INVALID_STATE;
    }
    if (on && freq_hz >= 100 && freq_hz <= 10000) {
        ledc_set_freq(BUZZER_LEDC_MODE, BUZZER_LEDC_TIMER, freq_hz);
        ledc_set_duty(BUZZER_LEDC_MODE, BUZZER_LEDC_CH, 512);
    } else {
        ledc_set_duty(BUZZER_LEDC_MODE, BUZZER_LEDC_CH, 0);
    }
    return ledc_update_duty(BUZZER_LEDC_MODE, BUZZER_LEDC_CH);
}

esp_err_t board_pm_init(void)
{
#if CONFIG_PM_ENABLE
    esp_pm_config_t pm_config = {
        .max_freq_mhz = 80,
        .min_freq_mhz = 10,
#if CONFIG_FREERTOS_USE_TICKLESS_IDLE
        .light_sleep_enable = true,
#endif
    };
    ESP_ERROR_CHECK(esp_pm_configure(&pm_config));
    if (s_pm_apb_lock == NULL) {
        ESP_ERROR_CHECK(esp_pm_lock_create(ESP_PM_APB_FREQ_MAX, 0, "lumina_apb", &s_pm_apb_lock));
    }
#endif
    return ESP_OK;
}

esp_err_t board_pm_lock_acquire(void)
{
#if CONFIG_PM_ENABLE
    if (s_pm_apb_lock && !s_pm_lock_acquired) {
        esp_pm_lock_acquire(s_pm_apb_lock);
        s_pm_lock_acquired = true;
    }
#endif
    return ESP_OK;
}

esp_err_t board_pm_lock_release(void)
{
#if CONFIG_PM_ENABLE
    if (s_pm_apb_lock && s_pm_lock_acquired) {
        esp_pm_lock_release(s_pm_apb_lock);
        s_pm_lock_acquired = false;
    }
#endif
    return ESP_OK;
}

bool board_pm_is_lock_acquired(void)
{
    return s_pm_lock_acquired;
}

void board_pm_report_insights(void)
{
#if CONFIG_DIAG_ENABLE_VARIABLES
    uint32_t cpu_mhz = (uint32_t)(esp_clk_cpu_freq() / 1000000);
    uint32_t apb_mhz = (uint32_t)(esp_clk_apb_freq() / 1000000);
    esp_diag_variable_add_str("pm_mode", s_pm_lock_acquired ? "ACTIVE (Max 80MHz)" : "LOW POWER (DFS 10MHz)");
    esp_diag_variable_add_str("apb_lock", s_pm_lock_acquired ? "LOCKED" : "UNLOCKED");
    esp_diag_variable_add_uint("cpu_freq_mhz", cpu_mhz);
    esp_diag_variable_add_uint("apb_freq_mhz", apb_mhz);
#endif
}
