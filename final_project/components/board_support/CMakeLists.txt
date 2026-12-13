idf_component_register(
    SRCS "board_support.c"
    INCLUDE_DIRS "include"
    REQUIRES driver esp_pm esp_timer esp_event esp_diagnostics esp_insights
)
