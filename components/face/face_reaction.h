#pragma once

#include "panel_face.h"

typedef struct {
    panel_face_expression_t expression;
    int64_t elapsed_us;
    bool flinch;
} face_reaction_sample_t;

face_reaction_sample_t face_reaction_sample(panel_face_reaction_t reaction, int64_t elapsed_us);
