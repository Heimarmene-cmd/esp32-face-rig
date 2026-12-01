#include "joystick_motion.h"

#include <stdlib.h>

#include "board_pins.h"

enum {
    CENTER_SAMPLES = 24,
    CENTER_MIN = 850,
    CENTER_MAX = 3250,
    CENTER_TOLERANCE = 160,
    DISCONNECTED_MAX = 100,
    MOVE_THRESHOLD = 700,
    RETURN_THRESHOLD = 260,
    AXIS_MARGIN = 180,
    MOVE_SAMPLES = 4,
    RETURN_SAMPLES = 3,
};

static void calibrate_center(joystick_motion_t *motion, joystick_position_t position)
{
    if (position.x < CENTER_MIN || position.x > CENTER_MAX ||
        position.y < CENTER_MIN || position.y > CENTER_MAX) {
        motion->center_samples = 0;
        return;
    }
    if (!motion->center_samples ||
        abs(position.x - motion->reference.x) > CENTER_TOLERANCE ||
        abs(position.y - motion->reference.y) > CENTER_TOLERANCE) {
        motion->reference = position;
        motion->center_sum = (joystick_position_t){0};
        motion->center_samples = 0;
    }
    motion->center_sum.x += position.x;
    motion->center_sum.y += position.y;
    if (++motion->center_samples == CENTER_SAMPLES) {
        motion->center = (joystick_position_t){
            motion->center_sum.x / CENTER_SAMPLES,
            motion->center_sum.y / CENTER_SAMPLES,
        };
        motion->calibrated = true;
        motion->armed = true;
    }
}

static panel_direction_t detect_direction(int x, int y)
{
    if (abs(x) >= MOVE_THRESHOLD && abs(x) - abs(y) >= AXIS_MARGIN) {
        return x > 0 ? PANEL_DIRECTION_RIGHT : PANEL_DIRECTION_LEFT;
    }
    if (abs(y) >= MOVE_THRESHOLD && abs(y) - abs(x) >= AXIS_MARGIN) {
        return y > 0 ? PANEL_DIRECTION_DOWN : PANEL_DIRECTION_UP;
    }
    return PANEL_DIRECTION_NONE;
}

panel_direction_t joystick_motion_update(joystick_motion_t *motion, joystick_position_t position)
{
    if (motion->calibrated && position.x <= DISCONNECTED_MAX && position.y <= DISCONNECTED_MAX) {
        // A disconnected joystick leaves both pulled-down inputs low.
        *motion = (joystick_motion_t){0};
    }
    if (!motion->calibrated) {
        calibrate_center(motion, position);
        return PANEL_DIRECTION_NONE;
    }

    int x = (position.x - motion->center.x) * BOARD_JOYSTICK_X_SIGN;
    int y = (position.y - motion->center.y) * BOARD_JOYSTICK_Y_SIGN;
    if (!motion->armed) {
        if (abs(x) > RETURN_THRESHOLD || abs(y) > RETURN_THRESHOLD) {
            motion->stable_samples = 0;
        } else if (++motion->stable_samples == RETURN_SAMPLES) {
            motion->armed = true;
            motion->stable_samples = 0;
        }
        return PANEL_DIRECTION_NONE;
    }

    panel_direction_t direction = detect_direction(x, y);
    if (direction != motion->candidate) {
        motion->candidate = direction;
        motion->stable_samples = 0;
    }
    if (direction == PANEL_DIRECTION_NONE || ++motion->stable_samples < MOVE_SAMPLES) {
        return PANEL_DIRECTION_NONE;
    }
    motion->armed = false;
    motion->candidate = PANEL_DIRECTION_NONE;
    motion->stable_samples = 0;
    return direction;
}
