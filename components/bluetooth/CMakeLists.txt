idf_component_register(
    SRCS "panel_ble.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES bt esp_hw_support wifi
)
