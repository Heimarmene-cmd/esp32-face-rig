#include "panel_face.h"

#include <stdbool.h>
#include <math.h>
#include <string.h>

#include "face_clip.h"
#include "face_motion.h"
#include "face_reaction.h"
#include "face_renderer.h"

enum {
    FRAME_INTERVAL_US = 30000,
    BLINK_CLOSE_US = 65000,
    BLINK_HOLD_US = 35000,
    BLINK_OPEN_US = 125000,
};

typedef struct {
    panel_face_expression_t expression;
    panel_face_reaction_t reaction;
    uint8_t intensity;
    bool use_clip;
} face_selection_t;

static struct {
    bool opened;
    bool started;
    bool screen_valid;
    bool selection_pending;
    face_selection_t requested;
    face_selection_t selection;
    panel_face_clip_t pending_clip;
    panel_face_clip_t clip;
    int64_t start_us;
    int64_t motion_us;
    int64_t frame_us;
    int64_t blink_base_us;
    int blink_wait_us;
    uint32_t blink_rng;
    float blink_weight;
    face_rig_controls_t position;
    face_rig_controls_t velocity;
    panel_face_expression_t animated_expression;
    face_rig_frame_t on_screen;
    panel_face_expression_t on_screen_expression;
} face = {
    .selection = { .expression = PANEL_FACE_IDLE, .intensity = 100 },
};

static float blink_amount(int64_t now_us)
{
    int64_t elapsed = now_us - face.blink_base_us - face.blink_wait_us;
    if (elapsed < 0) {
        return 0.0f;
    }
    if (elapsed >= BLINK_CLOSE_US + BLINK_HOLD_US + BLINK_OPEN_US) {
        face.blink_rng = 1664525U * face.blink_rng + 1013904223U;
        face.blink_wait_us = 2150000 + (int)(face.blink_rng >> 11) % 2150000;
        face.blink_base_us = now_us;
        return 0.0f;
    }
    if (elapsed >= BLINK_CLOSE_US && elapsed < BLINK_CLOSE_US + BLINK_HOLD_US) {
        return 1.0f;
    }
    float t = elapsed < BLINK_CLOSE_US ? (float)elapsed / BLINK_CLOSE_US
                                      : (float)(BLINK_CLOSE_US + BLINK_HOLD_US + BLINK_OPEN_US - elapsed) / BLINK_OPEN_US;
    return t * t * (3.0f - 2.0f * t);
}

typedef struct {
    float seconds;
    float rate;
    float decay;
    float intensity;
} motion_step_t;

// Exact critically damped motion for a fixed target over this time step.
// Keeping the velocity allows a new target to redirect the current pose.
static void move_fields(float *position, float *velocity, const int8_t *target, const int8_t *neutral,
                        size_t fields, motion_step_t step)
{
    for (size_t field = 0; field < fields; ++field) {
        const float destination = neutral[field] + (target[field] - neutral[field]) * step.intensity;
        const float offset = position[field] - destination;
        const float slope = velocity[field] + step.rate * offset;
        position[field] = destination + (offset + slope * step.seconds) * step.decay;
        velocity[field] = (velocity[field] - step.rate * slope * step.seconds) * step.decay;
    }
}

static void apply_selection(int64_t now_us)
{
    if (!face.selection_pending) {
        return;
    }
    if (face.requested.use_clip || face.selection.use_clip ||
        face.requested.reaction != PANEL_FACE_REACTION_NONE ||
        face.selection.reaction != PANEL_FACE_REACTION_NONE ||
        face.selection.expression != face.requested.expression ||
        face.selection.intensity != face.requested.intensity) {
        face.selection = face.requested;
        if (face.selection.use_clip) {
            face.clip = face.pending_clip;
        }
        face.start_us = now_us;
    }
    face.selection_pending = false;
}

static void advance_motion(int64_t now_us)
{
    bool first = !face.started;
    if (first) {
        face.started = true;
        face.start_us = now_us;
        apply_selection(now_us);
        face.blink_base_us = now_us;
        face.blink_wait_us = 850000;
        face.blink_rng = 0x7923a41d;
    }
    int64_t elapsed = now_us - face.motion_us;
    if (first || elapsed > 0) {
        face_reaction_sample_t sample = {
            .expression = face.selection.expression,
            .elapsed_us = now_us - face.start_us,
        };
        if (face.selection.reaction != PANEL_FACE_REACTION_NONE) {
            sample = face_reaction_sample(face.selection.reaction, sample.elapsed_us);
        }
        face_rig_target_t target;
        if (face.selection.use_clip) {
            target = face_clip_sample(&face.clip, sample.elapsed_us);
        } else if (sample.flinch) {
            target = (face_rig_target_t){ .local = face_flinch_pose, .head = {-2, -3, -6} };
        } else {
            target = face_motion_target(sample.expression, sample.elapsed_us);
        }
        static const int8_t neutral_head[HEAD_FIELDS];
        const face_pose_t *neutral = &expression_art[PANEL_FACE_IDLE];
        motion_step_t step = {
            .seconds = elapsed >= 1000000 ? 1.0f : (float)elapsed * 0.000001f,
            .rate = sample.flinch ? 62.0f : 19.0f,
            .intensity = face.selection.intensity / 100.0f,
        };
        step.decay = first ? 0.0f : expf(-step.rate * step.seconds);
        const float target_blink = sample.flinch || face.selection.use_clip
            ? 0.0f : face_motion_blink_weight(sample.expression);
        const float blink_weight = 1.0f + (target_blink - 1.0f) * step.intensity;
        face.blink_weight = blink_weight + (face.blink_weight - blink_weight) * step.decay;
        for (unsigned side = 0; side < 2; ++side) {
            move_fields(face.position.eyes[side], face.velocity.eyes[side], target.local.eyes[side],
                        neutral->eyes[side], EYE_FIELDS, step);
        }
        move_fields(face.position.mouth, face.velocity.mouth, target.local.mouth, neutral->mouth, MOUTH_FIELDS, step);
        move_fields(face.position.head, face.velocity.head, target.head, neutral_head, HEAD_FIELDS, step);
        face.animated_expression = face.selection.use_clip ? PANEL_FACE_CUSTOM
            : face.selection.intensity == 0 ? PANEL_FACE_IDLE : sample.expression;
        face.motion_us = now_us;
    }
    apply_selection(now_us);
}

esp_err_t panel_face_open(void)
{
    face.screen_valid = false;
    const esp_err_t result = face_renderer_clear();
    face.opened = result == ESP_OK;
    return result;
}

void panel_face_set(panel_face_expression_t expression)
{
    panel_face_set_intensity(expression, 100);
}

esp_err_t panel_face_set_intensity(panel_face_expression_t expression, unsigned intensity)
{
    if ((unsigned)expression >= PANEL_FACE_COUNT || intensity > 100) {
        return ESP_ERR_INVALID_ARG;
    }
    face.requested = (face_selection_t){ .expression = expression, .intensity = intensity };
    face.selection_pending = true;
    return ESP_OK;
}

esp_err_t panel_face_play_reaction(panel_face_reaction_t reaction, unsigned intensity)
{
    if (reaction <= PANEL_FACE_REACTION_NONE || reaction >= PANEL_FACE_REACTION_COUNT || intensity > 100) {
        return ESP_ERR_INVALID_ARG;
    }
    face.requested = (face_selection_t){ .reaction = reaction, .intensity = intensity };
    face.selection_pending = true;
    return ESP_OK;
}

esp_err_t panel_face_play_clip(const panel_face_clip_t *clip)
{
    if (!face_clip_valid(clip)) {
        return ESP_ERR_INVALID_ARG;
    }
    face.pending_clip = *clip;
    face.requested = (face_selection_t){ .use_clip = true, .intensity = 100 };
    face.selection_pending = true;
    return ESP_OK;
}

esp_err_t panel_face_tick(int64_t now_us)
{
    if (!face.opened) {
        return ESP_ERR_INVALID_STATE;
    }
    if (now_us < 0 || (face.started && now_us < face.motion_us)) {
        return ESP_ERR_INVALID_ARG;
    }

    advance_motion(now_us);
    if (face.screen_valid && now_us - face.frame_us < FRAME_INTERVAL_US) {
        return ESP_OK;
    }
    const float blink = blink_amount(now_us) * face.blink_weight;
    const face_rig_frame_t pose = face_rig_sample(&face.position, blink);
    if (!face.screen_valid || memcmp(&pose, &face.on_screen, sizeof(pose)) != 0) {
        face.screen_valid = false;
        const esp_err_t result = face_renderer_draw(&pose);
        if (result != ESP_OK) {
            return result;
        }
        face.on_screen = pose;
    }
    face.frame_us = now_us;
    face.on_screen_expression = face.animated_expression;
    face.screen_valid = true;
    return ESP_OK;
}

bool panel_face_snapshot(uint8_t pose[PANEL_FACE_SNAPSHOT_SIZE], panel_face_expression_t *expression)
{
    if (!face.screen_valid) {
        return false;
    }
    if (pose) {
        memcpy(pose, &face.on_screen, sizeof(face.on_screen));
    }
    if (expression) {
        *expression = face.on_screen_expression;
    }
    return true;
}

esp_err_t panel_face_draw_snapshot(const uint8_t pose[PANEL_FACE_SNAPSHOT_SIZE])
{
    face_rig_frame_t snapshot;
    memcpy(&snapshot, pose, sizeof(snapshot));
    esp_err_t result = panel_face_open();
    return result == ESP_OK ? face_renderer_draw(&snapshot) : result;
}
