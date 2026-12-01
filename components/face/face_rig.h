#pragma once

#include "face_art.h"

enum {
    HEAD_X, HEAD_Y, HEAD_ROLL, HEAD_FIELDS,
    HEAD_STEPS_PER_UNIT = 4,
    HEAD_PIVOT_X = 60,
    HEAD_PIVOT_Y = 55,
    HEAD_TRANSFORM_UNIT = 4096,
};

// Targets use head-local art coordinates, with head translation in cells
// and head roll in degrees. Positive roll is clockwise on the display.
typedef struct {
    face_pose_t local;
    int8_t head[HEAD_FIELDS];
} face_rig_target_t;

typedef struct {
    float eyes[2][EYE_FIELDS];
    float mouth[MOUTH_FIELDS];
    float head[HEAD_FIELDS];
} face_rig_controls_t;

// The first 34 bytes are the local eye sockets, brows, pupils and mouth.
// The root uses quarter cells and quarter degrees. The eyelid and jaw
// channels are evaluated inside the root before compositing.
typedef struct {
    face_pose_t local;
    int8_t head[HEAD_FIELDS];
    uint8_t blink;
    uint8_t jaw_down;
} face_rig_frame_t;

typedef struct {
    int32_t cosine, sine;
    int32_t source_x_at_origin, source_y_at_origin;
} face_head_transform_t;

typedef struct {
    int center_y, aperture;
} face_eyelid_pose_t;

face_rig_frame_t face_rig_sample(const face_rig_controls_t *controls, float blink);
face_head_transform_t face_rig_head_transform(const int8_t head[HEAD_FIELDS]);
face_eyelid_pose_t face_rig_eyelids(const int8_t eye[EYE_FIELDS], uint8_t blink);
