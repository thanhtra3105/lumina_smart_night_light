idf_component_register(
    SRCS "lighting_engine.c"
    INCLUDE_DIRS "include"
    REQUIRES espressif__led_strip freertos esp_timer board_support
)
