#pragma once

#include "face_rig.h"

esp_err_t face_renderer_clear(void);
esp_err_t face_renderer_draw(const face_rig_frame_t *frame);
