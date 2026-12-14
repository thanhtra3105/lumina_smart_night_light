set(srcs
    "app_main.c"
    "app_pm.c"
    "led_strip_driver.c"
    "settings_store.c"
    "mode_manager.c"
    "audio_i2s.c"
    "ble_proximity.c"
    "rainmaker_adapter.c"
    "insights_adapter.c"
    "event_broadcast.c"
    "mpu6050_shake.c"
    "battery_adc.c"
)

set(include_dirs "include")

idf_component_register(
    SRCS "battery_adc.c" "mpu6050_shake.c" "event_broadcast.c" "${srcs}"
    INCLUDE_DIRS "${include_dirs}"
)

target_add_binary_data(${COMPONENT_TARGET} "server.crt" TEXT)
