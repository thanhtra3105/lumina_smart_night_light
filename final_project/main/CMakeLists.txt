set(srcs "app_main.c")
set(include_dirs ".")

idf_component_register(
    SRCS "${srcs}"
    INCLUDE_DIRS "${include_dirs}"
    REQUIRES
        nvs_flash
        esp_event
        esp_wifi
        app_update
        app_storage
        app_wifi
        esp_rainmaker
        rmaker_app_reset
        rmaker_app_insights
        espressif__button
        espressif__esp_insights
        board_support
        lighting_engine
        sensor_service
        sleep_fsm
        alarm_service
        habit_learning
        persistence
)

target_add_binary_data(${COMPONENT_TARGET} "server.crt" TEXT)
