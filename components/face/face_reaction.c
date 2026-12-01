#include "face_reaction.h"

typedef struct {
    panel_face_expression_t expression;
    uint16_t duration_ms;
    bool flinch;
} reaction_step_t;

#define STEP(id, ms) { .expression = PANEL_FACE_##id, .duration_ms = (ms) }
#define HOLD(id) STEP(id, 0)
#define FLINCH { .expression = PANEL_FACE_STARTLED, .duration_ms = 120, .flinch = true }

static const reaction_step_t startle_recover[] = {
    FLINCH,
    STEP(SURPRISED, 300),
    STEP(LOOK_LEFT, 300),
    STEP(LOOK_RIGHT, 330),
    STEP(RELIEVED, 880),
    HOLD(IDLE),
};

static const reaction_step_t startle_alert[] = {
    FLINCH,
    STEP(FEAR_SURPRISE, 450),
    STEP(SCANNING, 1020),
    STEP(SCARED, 750),
    HOLD(ATTENTIVE),
};

static const reaction_step_t startle_laugh[] = {
    FLINCH,
    STEP(SURPRISED, 330),
    STEP(AWKWARD, 570),
    STEP(GIGGLING, 960),
    STEP(RELIEVED, 660),
    HOLD(IDLE),
};

static const reaction_step_t good_news[] = {
    STEP(SURPRISED, 330),
    STEP(JOY_SURPRISE, 750),
    STEP(EXCITED, 840),
    HOLD(SMILING),
};

static const reaction_step_t awkward_recover[] = {
    STEP(AWKWARD, 390),
    STEP(EMBARRASSED, 570),
    STEP(LOOK_DOWN, 360),
    STEP(SMILING, 660),
    HOLD(LISTENING),
};

static const reaction_step_t realization[] = {
    STEP(THINKING, 450),
    STEP(REALIZING, 510),
    STEP(JOY_SURPRISE, 540),
    STEP(NODDING, 870),
    HOLD(ATTENTIVE),
};

static const reaction_step_t disappointment[] = {
    STEP(SAD_SURPRISE, 390),
    STEP(DISAPPOINTED, 630),
    STEP(SIGHING, 1440),
    HOLD(DEJECTED),
};

static const reaction_step_t bittersweet[] = {
    STEP(CRYING, 690),
    STEP(JOY_SAD, 1230),
    STEP(RELIEVED, 810),
    HOLD(IDLE),
};

static const reaction_step_t fall_asleep[] = {
    STEP(SLEEPY, 1380),
    STEP(YAWNING, 2160),
    HOLD(ASLEEP),
};

static const reaction_step_t *const reactions[PANEL_FACE_REACTION_COUNT] = {
#define PANEL_REACTION(id, command, label, description) [PANEL_FACE_REACTION_##id] = command,
#include "panel_face_reactions.def"
#undef PANEL_REACTION
};

face_reaction_sample_t face_reaction_sample(panel_face_reaction_t reaction, int64_t elapsed_us)
{
    const reaction_step_t *step = reactions[reaction];
    while (step->duration_ms && elapsed_us >= 1000LL * step->duration_ms) {
        elapsed_us -= 1000LL * step->duration_ms;
        ++step;
    }
    return (face_reaction_sample_t){
        .expression = step->expression,
        .elapsed_us = elapsed_us,
        .flinch = step->flinch,
    };
}
