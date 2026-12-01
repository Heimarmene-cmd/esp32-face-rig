#include "face_clip.h"

#include <math.h>
#include <string.h>

enum { CLIP_HEADER_BYTES = 3, CLIP_KEYFRAME_BYTES = 2 + PANEL_CHANNEL_COUNT };

typedef struct {
    int8_t minimum, maximum;
} channel_range_t;

static const channel_range_t ranges[PANEL_CHANNEL_COUNT] = {
#define PANEL_FACE_CHANNEL(id, name, bone, minimum, maximum, description) [PANEL_CHANNEL_##id] = { minimum, maximum },
#include "panel_face_channels.def"
#undef PANEL_FACE_CHANNEL
};

bool face_clip_valid(const panel_face_clip_t *clip)
{
    if (!clip || clip->count == 0 || clip->count > PANEL_FACE_CLIP_MAX_FRAMES || clip->frames[0].ms != 0) {
        return false;
    }
    for (unsigned i = 0; i < clip->count; ++i) {
        const panel_face_keyframe_t *frame = &clip->frames[i];
        if (frame->ms > PANEL_FACE_CLIP_MAX_MS || (i > 0 && frame->ms <= clip->frames[i - 1].ms)) {
            return false;
        }
        for (unsigned channel = 0; channel < PANEL_CHANNEL_COUNT; ++channel) {
            if (frame->channels[channel] < ranges[channel].minimum ||
                frame->channels[channel] > ranges[channel].maximum) {
                return false;
            }
        }
    }
    return !clip->loop || (clip->count >= 2 &&
           memcmp(clip->frames[0].channels, clip->frames[clip->count - 1].channels, PANEL_CHANNEL_COUNT) == 0);
}

static int hex_digit(char digit)
{
    if (digit >= '0' && digit <= '9') {
        return digit - '0';
    }
    if (digit >= 'a' && digit <= 'f') {
        return digit - 'a' + 10;
    }
    if (digit >= 'A' && digit <= 'F') {
        return digit - 'A' + 10;
    }
    return -1;
}

esp_err_t panel_face_clip_decode(const char *hex, panel_face_clip_t *clip)
{
    if (!hex || !clip) {
        return ESP_ERR_INVALID_ARG;
    }
    const size_t length = strlen(hex);
    if (length % 2 != 0 || length < 2 * CLIP_HEADER_BYTES || length > PANEL_FACE_CLIP_MAX_HEX) {
        return ESP_ERR_INVALID_ARG;
    }
    uint8_t bytes[PANEL_FACE_CLIP_MAX_HEX / 2];
    for (size_t i = 0; i < length / 2; ++i) {
        const int hi = hex_digit(hex[2 * i]);
        const int lo = hex_digit(hex[2 * i + 1]);
        if (hi < 0 || lo < 0) {
            return ESP_ERR_INVALID_ARG;
        }
        bytes[i] = (hi << 4) | lo;
    }
    const unsigned count = bytes[2];
    if (bytes[0] != PANEL_FACE_CLIP_VERSION || bytes[1] > 1 || count > PANEL_FACE_CLIP_MAX_FRAMES ||
        length / 2 != CLIP_HEADER_BYTES + count * CLIP_KEYFRAME_BYTES) {
        return ESP_ERR_INVALID_ARG;
    }

    *clip = (panel_face_clip_t){ .count = count, .loop = bytes[1] == 1 };
    const uint8_t *cursor = bytes + CLIP_HEADER_BYTES;
    for (unsigned i = 0; i < count; ++i) {
        panel_face_keyframe_t *frame = &clip->frames[i];
        frame->ms = cursor[0] | ((uint16_t)cursor[1] << 8);
        cursor += 2;
        for (unsigned channel = 0; channel < PANEL_CHANNEL_COUNT; ++channel) {
            const int packed = *cursor++;
            frame->channels[channel] = packed <= INT8_MAX ? packed : packed - 256;
        }
    }
    return face_clip_valid(clip) ? ESP_OK : ESP_ERR_INVALID_ARG;
}

face_rig_target_t face_clip_sample(const panel_face_clip_t *clip, int64_t elapsed_us)
{
    int64_t ms = elapsed_us / 1000;
    if (clip->loop) {
        ms %= clip->frames[clip->count - 1].ms;
    }
    unsigned next = 1;
    while (next < clip->count && ms >= clip->frames[next].ms) {
        ++next;
    }
    const panel_face_keyframe_t *from = &clip->frames[next - 1];
    const panel_face_keyframe_t *to = next < clip->count ? &clip->frames[next] : from;
    const float t = from == to ? 0.0f : (float)(ms - from->ms) / (to->ms - from->ms);
    const float eased = t * t * (3.0f - 2.0f * t);
    float position[PANEL_CHANNEL_COUNT];
    for (unsigned channel = 0; channel < PANEL_CHANNEL_COUNT; ++channel) {
        position[channel] = (from->channels[channel] + (to->channels[channel] - from->channels[channel]) * eased) / 100.0f;
    }

    face_rig_target_t pose = {
        .local = expression_art[PANEL_FACE_IDLE],
        .head = {
            lroundf(6 * position[PANEL_CHANNEL_HEAD_X]),
            lroundf(6 * position[PANEL_CHANNEL_HEAD_Y]),
            lroundf(10 * position[PANEL_CHANNEL_HEAD_ROLL]),
        },
    };
    for (unsigned side = 0; side < 2; ++side) {
        int8_t *eye = pose.local.eyes[side];
        const float closure = position[side == 0 ? PANEL_CHANNEL_LID_LEFT : PANEL_CHANNEL_LID_RIGHT];
        const float brow = position[side == 0 ? PANEL_CHANNEL_BROW_LEFT : PANEL_CHANNEL_BROW_RIGHT];
        eye[EYE_HEIGHT] = lroundf(eye[EYE_HEIGHT] * (1.0f - closure));
        eye[BROW_Y] -= lroundf(6 * brow);
        eye[PUPIL_X] += lroundf(6 * position[PANEL_CHANNEL_LOOK_X]);
        eye[PUPIL_Y] += lroundf(4 * position[PANEL_CHANNEL_LOOK_Y]);
    }
    pose.local.mouth[MOUTH_OPEN] += lroundf(8 * position[PANEL_CHANNEL_JAW_OPEN]);
    pose.local.mouth[MOUTH_CURVE] -= lroundf(7 * position[PANEL_CHANNEL_SMILE]);
    return pose;
}
