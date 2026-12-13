idf_component_register(
    SRCS "alarm_service.c"
    INCLUDE_DIRS "include"
    REQUIRES freertos esp_timer board_support lighting_engine sleep_fsm
)
