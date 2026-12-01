#pragma once

#include <stdbool.h>

#include "esp_err.h"

typedef enum {
    PANEL_DIRECTION_NONE,
    PANEL_DIRECTION_UP,
    PANEL_DIRECTION_DOWN,
    PANEL_DIRECTION_LEFT,
    PANEL_DIRECTION_RIGHT,
} panel_direction_t;

esp_err_t panel_input_init(void);
bool panel_input_request_face_change(void);
bool panel_input_take_face_change(void);
esp_err_t panel_input_register_console(void);
