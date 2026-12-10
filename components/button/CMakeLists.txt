idf_component_register(SRCS "iot_button.c" "button_gpio.c" "button_adc.c"
                    INCLUDE_DIRS "include"
                    REQUIRES driver esp_adc
                    PRIV_REQUIRES esp_timer)