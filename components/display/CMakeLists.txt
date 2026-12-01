idf_component_register(
    SRCS "panel_display.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES board esp_driver_gpio esp_driver_spi esp_lcd
)
