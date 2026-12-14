#include "battery_adc.h"

#include "driver/gpio.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "sdkconfig.h"

static const char *TAG = "batt_adc";

static adc_oneshot_unit_handle_t s_adc_handle = NULL;
static adc_cali_handle_t s_cali_handle = NULL;
static adc_channel_t s_adc_channel = ADC_CHANNEL_2;
static bool s_inited = false;
static bool s_cali_ok = false;

static adc_channel_t gpio_to_adc1_channel(int gpio)
{
    switch (gpio) {
    case 0:  return ADC_CHANNEL_0;
    case 1:  return ADC_CHANNEL_1;
    case 2:  return ADC_CHANNEL_2;
    case 3:  return ADC_CHANNEL_3;
    case 4:  return ADC_CHANNEL_4;
    default: return ADC_CHANNEL_2;
    }
}

esp_err_t battery_adc_init(void)
{
    s_adc_channel = gpio_to_adc1_channel(CONFIG_LIGHTSTICK_BATT_ADC_GPIO);

    adc_oneshot_unit_init_cfg_t unit_cfg = {
        .unit_id = ADC_UNIT_1,
        .ulp_mode = ADC_ULP_MODE_DISABLE,
    };
    esp_err_t err = adc_oneshot_new_unit(&unit_cfg, &s_adc_handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "ADC1 init failed: %s", esp_err_to_name(err));
        return err;
    }

    gpio_num_t batt_gpio = (gpio_num_t)CONFIG_LIGHTSTICK_BATT_ADC_GPIO;
    gpio_reset_pin(batt_gpio);
    gpio_set_direction(batt_gpio, GPIO_MODE_DISABLE);
    gpio_pullup_dis(batt_gpio);
    gpio_pulldown_dis(batt_gpio);

    adc_oneshot_chan_cfg_t chan_cfg = {
        .bitwidth = ADC_BITWIDTH_DEFAULT,
        .atten = ADC_ATTEN_DB_12,
    };
    err = adc_oneshot_config_channel(s_adc_handle, s_adc_channel, &chan_cfg);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "ADC1 channel config failed: %s", esp_err_to_name(err));
        return err;
    }

#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    adc_cali_curve_fitting_config_t cali_cfg = {
        .unit_id = ADC_UNIT_1,
        .chan = s_adc_channel,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    if (adc_cali_create_scheme_curve_fitting(&cali_cfg, &s_cali_handle) == ESP_OK) {
        s_cali_ok = true;
    }
#endif

    s_inited = true;
    ESP_LOGI(TAG, "Battery ADC ready on GPIO%d (ADC1_CH%d, divider=%.2fx)",
             CONFIG_LIGHTSTICK_BATT_ADC_GPIO, (int)s_adc_channel,
             CONFIG_LIGHTSTICK_BATT_DIVIDER_X100 / 100.0f);
    return ESP_OK;
}

int battery_adc_get_mv(void)
{
    if (!s_inited || !s_adc_handle) return 0;

    int sum_raw = 0;
    int valid = 0;
    for (int i = 0; i < 16; i++) {
        int raw = 0;
        if (adc_oneshot_read(s_adc_handle, s_adc_channel, &raw) == ESP_OK) {
            sum_raw += raw;
            valid++;
        }
    }
    if (valid == 0) return 0;

    int avg_raw = sum_raw / valid;
    int adc_mv = 0;
    if (s_cali_ok && s_cali_handle) {
        adc_cali_raw_to_voltage(s_cali_handle, avg_raw, &adc_mv);
    } else {
        /* Fallback approx for 12-bit 12dB attenuation (~3100mV FS) */
        adc_mv = (avg_raw * 3100) / 4095;
    }

    return (adc_mv * CONFIG_LIGHTSTICK_BATT_DIVIDER_X100) / 100;
}

uint8_t battery_adc_get_pct(void)
{
    int mv = battery_adc_get_mv();
    if (mv >= 4200) return 100;
    if (mv <= 3400) return 0;

    /* Piecewise 1S Li-ion curve: 3.40V->0%, 3.70V->25%, 4.20V->100% */
    if (mv <= 3700) {
        return (uint8_t)(((mv - 3400) * 25) / 300);
    }
    return (uint8_t)(25 + ((mv - 3700) * 75) / 500);
}
