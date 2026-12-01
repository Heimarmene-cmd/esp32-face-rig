idf_component_register(
    SRCS "panel_serial.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES console
)

# IDF v6.1's linenoise sanitizes the line byte by byte using the C locale.
# Keep UTF-8 bytes when compiling that file without changing the SDK checkout.
idf_component_get_property(console_lib console COMPONENT_LIB)
set_property(SOURCE "$ENV{IDF_PATH}/components/console/linenoise/linenoise.c"
    TARGET_DIRECTORY ${console_lib} APPEND PROPERTY COMPILE_OPTIONS
    "-include" "${CMAKE_CURRENT_SOURCE_DIR}/linenoise_utf8.h"
)
