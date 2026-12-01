#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

enum { PANEL_BLE_FRAME_BYTES = 128, PANEL_BLE_OLED_BYTES = 1024 };

typedef enum {
    PANEL_BLE_FACE = 1,
    PANEL_BLE_KEY = 2,
    PANEL_BLE_FORGET_WIFI = 4,
    PANEL_BLE_STATUS = 7,
} panel_ble_action_t;

typedef struct {
    panel_ble_action_t action;
    uint8_t value;
} panel_ble_command_t;

esp_err_t panel_ble_init(void);
const char *panel_ble_status_text(void);
bool panel_ble_connected(void);
int panel_ble_pairing_code(void);
bool panel_ble_read_command(panel_ble_command_t *command);
void panel_ble_publish_frame(const uint8_t *bytes, size_t length);
void panel_ble_publish_oled(const uint8_t pixels[PANEL_BLE_OLED_BYTES], uint32_t revision);
void panel_ble_report(const char *message);
