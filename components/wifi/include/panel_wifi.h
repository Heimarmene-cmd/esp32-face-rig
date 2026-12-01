#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

esp_err_t panel_wifi_init(void);
void panel_wifi_poll(void);
bool panel_wifi_is_connected(void);
void panel_wifi_status_text(char *text, size_t size);
esp_err_t panel_wifi_scan(uint16_t *count);
esp_err_t panel_wifi_save_network(const char *ssid, const char *password);
esp_err_t panel_wifi_forget_network(void);
esp_err_t panel_wifi_register_console(void);
