#pragma once

#include <stdint.h>

#include "esp_err.h"

#define PANEL_RGB565(red, green, blue) \
    ((uint16_t)((((red) & 0xf8) << 8) | (((green) & 0xfc) << 3) | (((blue) & 0xf8) >> 3)))

// Initialize and draw from the same FreeRTOS task.
esp_err_t panel_display_init(void);
esp_err_t panel_display_fill(int x, int y, int width, int height, uint16_t color);

// The source is a tightly packed RGB565 rectangle in CPU byte order.
esp_err_t panel_display_draw(int x, int y, int width, int height, const uint16_t *pixels);
