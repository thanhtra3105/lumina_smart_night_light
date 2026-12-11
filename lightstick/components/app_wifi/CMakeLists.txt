if((IDF_VERSION_MAJOR GREATER 5 OR (IDF_VERSION_MAJOR EQUAL 5 AND IDF_VERSION_MINOR GREATER_EQUAL 1)) AND
   EXISTS "${CMAKE_BINARY_DIR}/../managed_components/espressif__network_provisioning")
    set(provisioning_component espressif__network_provisioning)
else()
    set(provisioning_component wifi_provisioning)
endif()

idf_component_register(SRCS "app_wifi.c"
                    INCLUDE_DIRS "."
                    REQUIRES ${provisioning_component} esp_rainmaker qrcode nvs_flash)
if(provisioning_component STREQUAL "espressif__network_provisioning")
    target_compile_definitions(${COMPONENT_TARGET} PRIVATE APP_WIFI_USE_NETWORK_PROVISIONING=1)
endif()
if(CONFIG_APP_WIFI_SHOW_DEMO_INTRO_TEXT)
    target_compile_definitions(${COMPONENT_TARGET} PRIVATE "-D RMAKER_DEMO_PROJECT_NAME=\"${CMAKE_PROJECT_NAME}\"")
endif()
