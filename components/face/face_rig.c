#include "face_rig.h"

#include <math.h>

_Static_assert(sizeof(face_pose_t) == PANEL_FACE_LEGACY_SNAPSHOT_SIZE, "Unexpected local face layout");
_Static_assert(sizeof(face_rig_frame_t) == PANEL_FACE_SNAPSHOT_SIZE, "Unexpected face rig snapshot layout");

static int round_cell(float value)
{
    return (int)(value + (value < 0.0f ? -0.5f : 0.5f));
}

face_rig_frame_t face_rig_sample(const face_rig_controls_t *controls, float blink)
{
    face_rig_frame_t frame;
    for (unsigned side = 0; side < 2; ++side) {
        for (unsigned field = 0; field < EYE_FIELDS; ++field) {
            frame.local.eyes[side][field] = round_cell(controls->eyes[side][field]);
        }
    }
    for (unsigned field = 0; field < MOUTH_FIELDS; ++field) {
        frame.local.mouth[field] = round_cell(controls->mouth[field]);
    }
    for (unsigned field = 0; field < HEAD_FIELDS; ++field) {
        frame.head[field] = round_cell(controls->head[field] * HEAD_STEPS_PER_UNIT);
    }
    frame.blink = round_cell(fminf(1.0f, fmaxf(0.0f, blink)) * 255.0f);
    // The lower lip follows the jaw farther than the upper lip.
    frame.jaw_down = round_cell(fmaxf(0.0f, controls->mouth[MOUTH_OPEN]) / 3.0f);
    return frame;
}

face_head_transform_t face_rig_head_transform(const int8_t head[HEAD_FIELDS])
{
    const float radians_per_step = 0.01745329252f / HEAD_STEPS_PER_UNIT;
    const float angle = head[HEAD_ROLL] * radians_per_step;
    const int32_t cosine = round_cell(cosf(angle) * HEAD_TRANSFORM_UNIT);
    const int32_t sine = round_cell(sinf(angle) * HEAD_TRANSFORM_UNIT);
    const int32_t pivot_x = HEAD_PIVOT_X * HEAD_STEPS_PER_UNIT + head[HEAD_X];
    const int32_t pivot_y = HEAD_PIVOT_Y * HEAD_STEPS_PER_UNIT + head[HEAD_Y];
    // Invert the shared rotation about the head pivot to sample the face
    // at a display cell. Each feature inherits this same transform.
    return (face_head_transform_t){
        .cosine = cosine,
        .sine = sine,
        .source_x_at_origin = HEAD_PIVOT_X * HEAD_TRANSFORM_UNIT
                            - (cosine * pivot_x + sine * pivot_y) / HEAD_STEPS_PER_UNIT,
        .source_y_at_origin = HEAD_PIVOT_Y * HEAD_TRANSFORM_UNIT
                            - (cosine * pivot_y - sine * pivot_x) / HEAD_STEPS_PER_UNIT,
    };
}

face_eyelid_pose_t face_rig_eyelids(const int8_t eye[EYE_FIELDS], uint8_t blink)
{
    const int height = eye[EYE_HEIGHT] > 0 ? eye[EYE_HEIGHT] : 0;
    // The lids meet slightly below the socket pivot. The pupil remains
    // attached to the socket and is masked by the changing aperture.
    return (face_eyelid_pose_t){
        .center_y = eye[EYE_Y] + (2 * height * blink + 637) / 1275,
        .aperture = (height * (255 - blink) + 127) / 255,
    };
}
