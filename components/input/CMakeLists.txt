idf_component_register(
    SRCS "panel_input.c" "joystick_motion.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES board console esp_adc esp_driver_gpio
)
