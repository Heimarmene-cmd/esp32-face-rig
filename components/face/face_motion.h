#pragma once

#include "face_rig.h"

face_rig_target_t face_motion_target(panel_face_expression_t expression, int64_t elapsed_us);
float face_motion_blink_weight(panel_face_expression_t expression);
