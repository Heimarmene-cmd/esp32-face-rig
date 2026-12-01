#pragma once

enum { PANEL_SERIAL_MAX_LINE = 448 };

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

esp_err_t panel_serial_start(esp_err_t (*register_commands)(void));
bool panel_serial_read_secret(const char *prompt, char *value, size_t capacity);
