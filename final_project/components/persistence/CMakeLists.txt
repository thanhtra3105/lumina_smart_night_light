idf_component_register(
    SRCS "persistence.c"
    INCLUDE_DIRS "include"
    REQUIRES nvs_flash esp_timer lighting_engine sleep_fsm alarm_service
)
