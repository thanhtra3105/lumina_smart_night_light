idf_component_register(
    SRCS "sensor_service.c" "oled_ssd1306.c"
    INCLUDE_DIRS "include"
    REQUIRES driver freertos esp_timer board_support
)
