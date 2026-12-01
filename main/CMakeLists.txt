idf_component_register(
    SRCS "main.c" "assistant.c" "face_mirror.c"
    PRIV_REQUIRES display wifi bluetooth input face smart_home serial_console console esp_hw_support esp_timer nvs_flash
)
