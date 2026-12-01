#pragma once

#include "panel_input.h"

typedef struct {
    int x;
    int y;
} joystick_position_t;

typedef struct {
    joystick_position_t center;
    joystick_position_t reference;
    joystick_position_t center_sum;
    unsigned center_samples;
    unsigned stable_samples;
    panel_direction_t candidate;
    bool calibrated;
    bool armed;
} joystick_motion_t;

// Start with a zeroed motion state. Update once per 10 ms sample.
panel_direction_t joystick_motion_update(joystick_motion_t *motion, joystick_position_t position);
