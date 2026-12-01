#pragma once

#include "panel_face.h"

typedef enum {
#define PANEL_FACE_CHANNEL(id, name, bone, minimum, maximum, description) PANEL_CHANNEL_##id,
#include "panel_face_channels.def"
#undef PANEL_FACE_CHANNEL
    PANEL_CHANNEL_COUNT,
} panel_face_channel_t;

enum {
    PANEL_FACE_CLIP_VERSION = 1,
    PANEL_FACE_CLIP_MAX_FRAMES = 16,
    PANEL_FACE_CLIP_MAX_MS = 10000,
    PANEL_FACE_CLIP_MAX_HEX = 2 * (3 + PANEL_FACE_CLIP_MAX_FRAMES * (2 + PANEL_CHANNEL_COUNT)),
};

typedef struct {
    uint16_t ms;
    int8_t channels[PANEL_CHANNEL_COUNT];
} panel_face_keyframe_t;

typedef struct {
    uint8_t count;
    bool loop;
    panel_face_keyframe_t frames[PANEL_FACE_CLIP_MAX_FRAMES];
} panel_face_clip_t;

#ifdef __cplusplus
extern "C" {
#endif

// Decode an ASCII hex packet into a validated clip. The output is usable
// only on success.
esp_err_t panel_face_clip_decode(const char *hex, panel_face_clip_t *clip);

// Queue a copy from the display task. A later selection interrupts it.
esp_err_t panel_face_play_clip(const panel_face_clip_t *clip);

#ifdef __cplusplus
}
#endif
