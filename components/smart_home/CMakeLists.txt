idf_component_register(
    SRCS "panel_smart_home.c" "ir_nec.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_common
    PRIV_REQUIRES board console esp_driver_gpio esp_driver_rmt input nvs_flash
)
