#pragma once

#include "panel_face.h"

// One art cell is two LCD pixels on both axes. Widths and heights are radii
// measured from the center. A positive curve lowers the ends in screen space.
enum {
    EYE_X, EYE_Y, EYE_WIDTH, EYE_HEIGHT, EYE_CORNER, EYE_TILT, EYE_CURVE,
    PUPIL_X, PUPIL_Y, PUPIL_WIDTH,
    BROW_Y, BROW_WIDTH, BROW_TILT, BROW_CURVE,
    EYE_FIELDS,
};

enum { MOUTH_X, MOUTH_Y, MOUTH_WIDTH, MOUTH_OPEN, MOUTH_TILT, MOUTH_CURVE, MOUTH_FIELDS };

typedef struct {
    int8_t eyes[2][EYE_FIELDS];
    int8_t mouth[MOUTH_FIELDS];
} face_pose_t;

extern const face_pose_t expression_art[PANEL_FACE_COUNT];
extern const face_pose_t face_flinch_pose;
