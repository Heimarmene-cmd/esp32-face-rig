#include <assert.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#include "board_pins.h"
#include "panel_display.h"
#include "panel_face.h"
#include "../face_clip.h"

enum { FRAME_MS = 30 };

static uint16_t screen[BOARD_LCD_HEIGHT][BOARD_LCD_WIDTH];
#ifndef PANEL_FACE_SYNC_DLL
static uint16_t partial_frame[BOARD_LCD_HEIGHT][BOARD_LCD_WIDTH];
static unsigned update_bytes;
static int fail_after = -1;
#endif

esp_err_t panel_display_fill(int x, int y, int width, int height, uint16_t color)
{
    assert(x == 0 && y == 0 && width == BOARD_LCD_WIDTH && height == BOARD_LCD_HEIGHT);
    for (int row = 0; row < height; ++row) {
        for (int column = 0; column < width; ++column) {
            screen[y + row][x + column] = color;
        }
    }
    return ESP_OK;
}

esp_err_t panel_display_draw(int x, int y, int width, int height, const uint16_t *pixels)
{
    assert(x >= 0 && width > 0 && x + width <= BOARD_LCD_WIDTH);
    assert(y >= 0 && height > 0 && y + height <= BOARD_LCD_HEIGHT);
    assert(height <= 12);
    assert((x | y | width | height) % 2 == 0);
#ifndef PANEL_FACE_SYNC_DLL
    update_bytes += (unsigned)width * height * sizeof(*pixels);
#endif
    for (int row = 0; row < height; ++row) {
        memcpy(&screen[y + row][x], pixels + row * width, (size_t)width * sizeof(*pixels));
#ifndef PANEL_FACE_SYNC_DLL
        if (fail_after == 0) {
            fail_after = -1;
            return ESP_FAIL;
        }
#endif
    }
#ifndef PANEL_FACE_SYNC_DLL
    if (fail_after > 0) {
        --fail_after;
    }
#endif
    return ESP_OK;
}

#ifdef PANEL_FACE_SYNC_DLL
__declspec(dllexport) int panel_face_sync_render_rig(const uint8_t *pose, uint8_t *rgb)
{
    esp_err_t result = panel_face_draw_snapshot(pose);
    if (result != ESP_OK) {
        return result;
    }
    for (int y = 0; y < BOARD_LCD_HEIGHT; ++y) {
        for (int x = 0; x < BOARD_LCD_WIDTH; ++x) {
            uint16_t color = screen[y][x];
            *rgb++ = ((color >> 11) & 31) * 255 / 31;
            *rgb++ = ((color >> 5) & 63) * 255 / 63;
            *rgb++ = (color & 31) * 255 / 31;
        }
    }
    return ESP_OK;
}

__declspec(dllexport) int panel_face_sync_render(const uint8_t *local, uint8_t *rgb)
{
    uint8_t snapshot[PANEL_FACE_SNAPSHOT_SIZE] = {0};
    memcpy(snapshot, local, PANEL_FACE_LEGACY_SNAPSHOT_SIZE);
    return panel_face_sync_render_rig(snapshot, rgb);
}

#else
static void verify_frame(int64_t now_us)
{
    memcpy(partial_frame, screen, sizeof(screen));
    uint8_t pose[PANEL_FACE_SNAPSHOT_SIZE];
    panel_face_expression_t expression;
    assert(panel_face_snapshot(pose, &expression));
    assert(panel_face_draw_snapshot(pose) == ESP_OK);
    assert(memcmp(partial_frame, screen, sizeof(screen)) == 0);
    assert(panel_face_tick(now_us) == ESP_OK);
    assert(memcmp(partial_frame, screen, sizeof(screen)) == 0);
}

static void write_frame(void)
{
    uint8_t wire_row[BOARD_LCD_WIDTH * sizeof(uint16_t)];
    for (int y = 0; y < BOARD_LCD_HEIGHT; ++y) {
        for (int x = 0; x < BOARD_LCD_WIDTH; ++x) {
            wire_row[2 * x] = (uint8_t)screen[y][x];
            wire_row[2 * x + 1] = (uint8_t)(screen[y][x] >> 8);
        }
        assert(fwrite(wire_row, sizeof(wire_row), 1, stdout) == 1);
    }
}

static int first_lit_row(int x)
{
    for (int y = 0; y < BOARD_LCD_HEIGHT; ++y) {
        if (screen[y][x] != screen[0][0]) {
            return y;
        }
    }
    return BOARD_LCD_HEIGHT;
}

static void verify_shared_rig(void)
{
    face_rig_frame_t frame = { .local = expression_art[PANEL_FACE_IDLE] };
    assert(panel_face_draw_snapshot((const uint8_t *)&frame) == ESP_OK);
    memcpy(partial_frame, screen, sizeof(screen));

    // Every feature, including the jaw and brows, inherits the same root.
    frame.head[HEAD_X] = 3 * HEAD_STEPS_PER_UNIT;
    frame.head[HEAD_Y] = -2 * HEAD_STEPS_PER_UNIT;
    assert(panel_face_draw_snapshot((const uint8_t *)&frame) == ESP_OK);
    for (int y = 0; y < BOARD_LCD_HEIGHT; ++y) {
        for (int x = 0; x < BOARD_LCD_WIDTH; ++x) {
            const uint16_t expected = x >= 6 && y < BOARD_LCD_HEIGHT - 4
                                     ? partial_frame[y + 4][x - 6] : partial_frame[0][0];
            assert(screen[y][x] == expected);
        }
    }

    frame.head[HEAD_X] = frame.head[HEAD_Y] = 0;
    frame.blink = 255;
    assert(panel_face_draw_snapshot((const uint8_t *)&frame) == ESP_OK);
    assert(memcmp(screen, partial_frame, 80 * sizeof(screen[0])) == 0);
    assert(memcmp(&screen[140], &partial_frame[140], (BOARD_LCD_HEIGHT - 140) * sizeof(screen[0])) == 0);
    assert(memcmp(screen, partial_frame, sizeof(screen)) != 0);

    frame.blink = 0;
    assert(panel_face_draw_snapshot((const uint8_t *)&frame) == ESP_OK);
    const int left_brow = first_lit_row(76);
    const int right_brow = first_lit_row(162);
    frame.head[HEAD_ROLL] = 8 * HEAD_STEPS_PER_UNIT;
    assert(panel_face_draw_snapshot((const uint8_t *)&frame) == ESP_OK);
    assert(first_lit_row(76) <= left_brow - 2 && first_lit_row(162) >= right_brow + 2);

    frame.head[HEAD_ROLL] = 0;
    frame.local.mouth[MOUTH_OPEN] = 6;
    assert(panel_face_draw_snapshot((const uint8_t *)&frame) == ESP_OK);
    memcpy(partial_frame, screen, sizeof(screen));
    frame.jaw_down = 4;
    assert(panel_face_draw_snapshot((const uint8_t *)&frame) == ESP_OK);
    assert(memcmp(screen, partial_frame, 132 * sizeof(screen[0])) == 0);
    assert(screen[144][120] == partial_frame[144][120] && screen[174][120] != partial_frame[174][120]);
    fprintf(stderr, "Shared root, separate lid motion and jaw motion verified\n");
}

static void write_catalog(void)
{
    const int hold_ms = 4530;
    unsigned peak_bytes = 0;
    for (int expression = 0; expression < PANEL_FACE_COUNT; ++expression) {
        panel_face_set((panel_face_expression_t)expression);
        for (int ms = 0; ms < hold_ms; ms += FRAME_MS) {
            int64_t now_us = 1000LL * (expression * hold_ms + ms);
            update_bytes = 0;
            assert(panel_face_tick(now_us) == ESP_OK);
            if (now_us != 0 && update_bytes > peak_bytes) {
                peak_bytes = update_bytes;
            }
            verify_frame(now_us);
            if (ms == 720) {
                write_frame();
            }
        }
    }
    fprintf(stderr, "%d expressions verified, peak partial update %u bytes\n", PANEL_FACE_COUNT, peak_bytes);
}

static int64_t verify_reactions(int64_t now_us)
{
    static const struct {
        panel_face_reaction_t reaction;
        size_t count;
        panel_face_expression_t phases[6];
    } cases[] = {
        {PANEL_FACE_REACTION_STARTLE_RECOVER, 6, {PANEL_FACE_STARTLED, PANEL_FACE_SURPRISED,
            PANEL_FACE_LOOK_LEFT, PANEL_FACE_LOOK_RIGHT, PANEL_FACE_RELIEVED, PANEL_FACE_IDLE}},
        {PANEL_FACE_REACTION_STARTLE_ALERT, 5, {PANEL_FACE_STARTLED, PANEL_FACE_FEAR_SURPRISE,
            PANEL_FACE_SCANNING, PANEL_FACE_SCARED, PANEL_FACE_ATTENTIVE}},
        {PANEL_FACE_REACTION_STARTLE_LAUGH, 6, {PANEL_FACE_STARTLED, PANEL_FACE_SURPRISED,
            PANEL_FACE_AWKWARD, PANEL_FACE_GIGGLING, PANEL_FACE_RELIEVED, PANEL_FACE_IDLE}},
        {PANEL_FACE_REACTION_GOOD_NEWS, 4, {PANEL_FACE_SURPRISED, PANEL_FACE_JOY_SURPRISE,
            PANEL_FACE_EXCITED, PANEL_FACE_SMILING}},
        {PANEL_FACE_REACTION_AWKWARD_RECOVER, 5, {PANEL_FACE_AWKWARD, PANEL_FACE_EMBARRASSED,
            PANEL_FACE_LOOK_DOWN, PANEL_FACE_SMILING, PANEL_FACE_LISTENING}},
        {PANEL_FACE_REACTION_REALIZATION, 5, {PANEL_FACE_THINKING, PANEL_FACE_REALIZING,
            PANEL_FACE_JOY_SURPRISE, PANEL_FACE_NODDING, PANEL_FACE_ATTENTIVE}},
        {PANEL_FACE_REACTION_DISAPPOINTMENT, 4, {PANEL_FACE_SAD_SURPRISE, PANEL_FACE_DISAPPOINTED,
            PANEL_FACE_SIGHING, PANEL_FACE_DEJECTED}},
        {PANEL_FACE_REACTION_BITTERSWEET, 4, {PANEL_FACE_CRYING, PANEL_FACE_JOY_SAD,
            PANEL_FACE_RELIEVED, PANEL_FACE_IDLE}},
        {PANEL_FACE_REACTION_FALL_ASLEEP, 3, {PANEL_FACE_SLEEPY, PANEL_FACE_YAWNING, PANEL_FACE_ASLEEP}},
    };
    const size_t count = sizeof(cases) / sizeof(cases[0]);
    _Static_assert(sizeof(cases) / sizeof(cases[0]) == PANEL_FACE_REACTION_COUNT - 1,
                   "Every reaction needs an expected sequence");
    for (size_t scenario = 0; scenario < count; ++scenario) {
        assert(panel_face_play_reaction(cases[scenario].reaction, 100) == ESP_OK);
        size_t phase = 0;
        panel_face_expression_t previous = PANEL_FACE_COUNT;
        for (int ms = 0; ms < 4500; ms += FRAME_MS, now_us += 1000 * FRAME_MS) {
            assert(panel_face_tick(now_us) == ESP_OK);
            face_rig_frame_t pose;
            panel_face_expression_t current;
            assert(panel_face_snapshot((uint8_t *)&pose, &current));
            if (ms > 0 && current != previous) {
                assert(phase < cases[scenario].count && current == cases[scenario].phases[phase]);
                previous = current;
                ++phase;
            }
            if (cases[scenario].phases[0] == PANEL_FACE_STARTLED) {
                if (ms == 90) {
                    assert(pose.local.eyes[0][EYE_HEIGHT] <= 2 && pose.local.eyes[1][EYE_HEIGHT] <= 2);
                }
                if (ms == 390) {
                    assert(pose.local.eyes[0][EYE_HEIGHT] >= 10 && pose.local.eyes[1][EYE_HEIGHT] >= 10);
                }
            }
            verify_frame(now_us);
        }
        assert(phase == cases[scenario].count);
    }

    assert(panel_face_play_reaction(PANEL_FACE_REACTION_STARTLE_LAUGH, 100) == ESP_OK);
    assert(panel_face_tick(now_us) == ESP_OK);
    assert(panel_face_tick(now_us + 150000) == ESP_OK);
    assert(panel_face_play_reaction(PANEL_FACE_REACTION_STARTLE_LAUGH, 100) == ESP_OK);
    assert(panel_face_tick(now_us + 180000) == ESP_OK);
    assert(panel_face_tick(now_us + 270000) == ESP_OK);
    face_rig_frame_t pose;
    panel_face_expression_t expression;
    assert(panel_face_snapshot((uint8_t *)&pose, &expression));
    assert(expression == PANEL_FACE_STARTLED && pose.local.eyes[0][EYE_HEIGHT] <= 2);

    assert(panel_face_set_intensity(PANEL_FACE_TALKING, 50) == ESP_OK);
    assert(panel_face_tick(now_us + 300000) == ESP_OK);
    assert(panel_face_tick(now_us + 3000000) == ESP_OK);
    assert(panel_face_snapshot(NULL, &expression) && expression == PANEL_FACE_TALKING);
    verify_frame(now_us + 3000000);
    fprintf(stderr, "%u reactions verified, including replay and interruption\n", (unsigned)count);
    return now_us + 3030000;
}

static void verify_intensities(int64_t now_us)
{
    assert(panel_face_set_intensity(PANEL_FACE_IDLE, 101) == ESP_ERR_INVALID_ARG);
    assert(panel_face_play_reaction(PANEL_FACE_REACTION_NONE, 100) == ESP_ERR_INVALID_ARG);
    int8_t previous_opening = -1;
    for (unsigned intensity = 0; intensity <= 100; intensity += 50) {
        assert(panel_face_set_intensity(PANEL_FACE_SURPRISED, intensity) == ESP_OK);
        for (int ms = 0; ms <= 720; ms += FRAME_MS, now_us += 1000 * FRAME_MS) {
            assert(panel_face_tick(now_us) == ESP_OK);
            verify_frame(now_us);
        }
        face_rig_frame_t pose;
        panel_face_expression_t expression;
        assert(panel_face_snapshot((uint8_t *)&pose, &expression));
        assert(expression == (intensity ? PANEL_FACE_SURPRISED : PANEL_FACE_IDLE));
        assert(pose.local.mouth[MOUTH_OPEN] > previous_opening);
        assert(intensity || (pose.head[HEAD_X] == 0 && pose.head[HEAD_Y] == 0 && pose.head[HEAD_ROLL] == 0));
        previous_opening = pose.local.mouth[MOUTH_OPEN];
    }
}

static void verify_custom_clip(int64_t now_us)
{
    const panel_face_clip_t clip = {
        .count = 3,
        .loop = true,
        .frames = {
            {.ms = 0},
            {.ms = 600, .channels = {[PANEL_CHANNEL_HEAD_ROLL] = -100, [PANEL_CHANNEL_JAW_OPEN] = 100}},
            {.ms = 1200},
        },
    };
    const face_rig_target_t halfway = face_clip_sample(&clip, 300000);
    assert(halfway.head[HEAD_ROLL] == -5 && halfway.local.mouth[MOUTH_OPEN] == 4);
    const face_rig_target_t repeated = face_clip_sample(&clip, 1500000);
    assert(repeated.head[HEAD_ROLL] == halfway.head[HEAD_ROLL]);

    panel_face_clip_t invalid = clip;
    invalid.frames[2].channels[PANEL_CHANNEL_SMILE] = 1;
    assert(panel_face_play_clip(&invalid) == ESP_ERR_INVALID_ARG);
    assert(panel_face_clip_decode("010101", &invalid) == ESP_ERR_INVALID_ARG);
    assert(panel_face_play_clip(&clip) == ESP_OK);
    for (int ms = 0; ms <= 600; ms += FRAME_MS) {
        assert(panel_face_tick(now_us + 1000LL * ms) == ESP_OK);
        verify_frame(now_us + 1000LL * ms);
    }
    panel_face_expression_t label;
    face_rig_frame_t frame;
    assert(panel_face_snapshot((uint8_t *)&frame, &label));
    assert(label == PANEL_FACE_CUSTOM && frame.head[HEAD_ROLL] < -24 && frame.jaw_down >= 2);

    panel_face_set(PANEL_FACE_IDLE);
    assert(panel_face_tick(now_us + 630000) == ESP_OK);
    assert(panel_face_tick(now_us + 660000) == ESP_OK);
    assert(panel_face_snapshot((uint8_t *)&frame, &label));
    assert(label == PANEL_FACE_IDLE && frame.head[HEAD_ROLL] < -12);
    fprintf(stderr, "Custom clip interpolation, loop, rejection and interruption verified\n");
}

int main(int argc, char **argv)
{
#ifdef _WIN32
    assert(_setmode(_fileno(stdout), _O_BINARY) != -1);
#endif
    assert(panel_face_tick(0) == ESP_ERR_INVALID_STATE);
    assert(panel_face_open() == ESP_OK);
    if (argc == 2 && strcmp(argv[1], "catalog") == 0) {
        write_catalog();
        return 0;
    }
    verify_shared_rig();

    panel_face_clip_t preview_clip;
    const bool custom = argc == 3 && strcmp(argv[1], "clip") == 0;
    if (custom) {
        assert(panel_face_clip_decode(argv[2], &preview_clip) == ESP_OK);
    }
    static const struct {
        int ms;
        panel_face_reaction_t reaction;
        panel_face_expression_t expression;
    } events[] = {
        { .ms = 780, .expression = PANEL_FACE_SLACKING },
        { .ms = 6420, .expression = PANEL_FACE_SPACING_OUT },
        { .ms = 11220, .reaction = PANEL_FACE_REACTION_FALL_ASLEEP },
        { .ms = 18000, .reaction = PANEL_FACE_REACTION_STARTLE_RECOVER },
        { .ms = 20820, .reaction = PANEL_FACE_REACTION_STARTLE_ALERT },
        { .ms = 24000, .reaction = PANEL_FACE_REACTION_STARTLE_LAUGH },
        { .ms = 27300, .reaction = PANEL_FACE_REACTION_BITTERSWEET },
        { .ms = 30870, .expression = PANEL_FACE_TALKING },
        { .ms = 32520, .expression = PANEL_FACE_JOY_FEAR },
        { .ms = 34470, .expression = PANEL_FACE_IDLE },
    };

    static uint16_t opening_frame[BOARD_LCD_HEIGHT][BOARD_LCD_WIDTH];
    const size_t event_count = sizeof(events) / sizeof(events[0]);
    const int clip_start = 600;
    const int idle_at = custom
        ? FRAME_MS * ((clip_start + preview_clip.frames[preview_clip.count - 1].ms + 500 + FRAME_MS - 1) / FRAME_MS)
        : events[event_count - 1].ms;
    size_t event = 0;
    unsigned peak_bytes = 0;
    unsigned unchanged_frames = 0;
    int ms = 0;
    for (; ms < idle_at + 4500; ms += FRAME_MS) {
        if (custom) {
            if (ms == clip_start) {
                assert(panel_face_play_clip(&preview_clip) == ESP_OK);
            } else if (ms == idle_at) {
                panel_face_set(PANEL_FACE_IDLE);
            }
        } else if (event < event_count && events[event].ms == ms) {
            if (events[event].reaction) {
                assert(panel_face_play_reaction(events[event].reaction, 100) == ESP_OK);
            } else {
                panel_face_set(events[event].expression);
            }
            ++event;
        }
        int64_t now_us = 1000LL * ms;
        update_bytes = 0;
        assert(panel_face_tick(now_us) == ESP_OK);
        if (ms > 0 && update_bytes > peak_bytes) {
            peak_bytes = update_bytes;
        }
        if (update_bytes == 0) {
            ++unchanged_frames;
        }
        verify_frame(now_us);
        write_frame();
        if (ms == 0) {
            memcpy(opening_frame, screen, sizeof(screen));
        } else if (ms >= idle_at + 900 && memcmp(opening_frame, screen, sizeof(screen)) == 0) {
            break;
        }
    }
    assert(ms < idle_at + 4500);

    // A failed strip can leave pixels on the display. Repaint even if a new
    // target arrives before the retry, and compare it with a cleared screen.
    int64_t next_us = 1000LL * (ms + FRAME_MS);
    panel_face_set(PANEL_FACE_SURPRISED);
    assert(panel_face_tick(next_us) == ESP_OK);
    fail_after = 1;
    assert(panel_face_tick(next_us + 30000) == ESP_FAIL);
    panel_face_set(PANEL_FACE_SAD);
    assert(panel_face_tick(next_us + 40000) == ESP_OK);
    verify_frame(next_us + 40000);

    const int64_t after_reactions = verify_reactions(next_us + 70000);
    verify_intensities(after_reactions);
    verify_custom_clip(after_reactions + 3000000);
    fprintf(stderr, "%d frames, %u unchanged, peak partial update %u bytes\n",
            ms / FRAME_MS + 1, unchanged_frames, peak_bytes);
    return 0;
}
#endif
