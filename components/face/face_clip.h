#pragma once

#include "face_rig.h"
#include "panel_face_clip.h"

bool face_clip_valid(const panel_face_clip_t *clip);
face_rig_target_t face_clip_sample(const panel_face_clip_t *clip, int64_t elapsed_us);
