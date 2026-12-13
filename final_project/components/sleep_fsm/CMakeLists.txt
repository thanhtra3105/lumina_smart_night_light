idf_component_register(
    SRCS "sleep_fsm.c"
    INCLUDE_DIRS "include"
    REQUIRES freertos esp_timer lighting_engine sensor_service
)
