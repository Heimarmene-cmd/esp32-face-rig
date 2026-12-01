idf_component_register(
    SRCS "panel_wifi.c" "wifi_console.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES console esp_event esp_netif esp_timer esp_wifi serial_console
)
