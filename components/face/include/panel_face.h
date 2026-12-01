#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
#define PANEL_FACE(id, command, label, group, motion) PANEL_FACE_##id,
#include "panel_face_catalog.def"
#undef PANEL_FACE
    PANEL_FACE_COUNT,
    PANEL_FACE_CUSTOM = 255,
} panel_face_expression_t;

typedef enum {
    PANEL_FACE_REACTION_NONE,
#define PANEL_REACTION(id, command, label, description) PANEL_FACE_REACTION_##id,
#include "panel_face_reactions.def"
#undef PANEL_REACTION
    PANEL_FACE_REACTION_COUNT,
} panel_face_reaction_t;

// Use this API from the display task, after panel_display_init().
// Clear the screen and request a full face redraw on the next tick.
esp_err_t panel_face_open(void);

// Choose the next expression. A new target can redirect any transition.
void panel_face_set(panel_face_expression_t expression);

// 0 keeps a neutral face. 100 uses the full motion of the expression.
esp_err_t panel_face_set_intensity(panel_face_expression_t expression, unsigned intensity);

// Play once, then stay in that reaction's ending expression.
esp_err_t panel_face_play_reaction(panel_face_reaction_t reaction, unsigned intensity);

// Use a monotonic microsecond time, such as esp_timer_get_time().
esp_err_t panel_face_tick(int64_t now_us);

enum {
    PANEL_FACE_LEGACY_SNAPSHOT_SIZE = 34,
    PANEL_FACE_SNAPSHOT_SIZE = 39,
};

// Capture the last frame that finished drawing. Either output can be NULL.
bool panel_face_snapshot(uint8_t pose[PANEL_FACE_SNAPSHOT_SIZE], panel_face_expression_t *expression);

// Paint a complete frame using a captured pose and the same RGB565 renderer.
esp_err_t panel_face_draw_snapshot(const uint8_t pose[PANEL_FACE_SNAPSHOT_SIZE]);

#ifdef __cplusplus
}
#endif
