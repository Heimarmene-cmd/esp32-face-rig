#pragma once

#include "esp_err.h"

esp_err_t panel_mirror_init(void);
esp_err_t panel_mirror_register_console(void);
void panel_mirror_publish(void);
