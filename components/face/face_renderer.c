#include "face_renderer.h"

#include <stdlib.h>
#include <string.h>

#include "board_pins.h"
#include "panel_display.h"

enum {
    PIXEL_SCALE = 2,
    SCREEN_WIDTH = BOARD_LCD_WIDTH / PIXEL_SCALE,
    SCREEN_HEIGHT = BOARD_LCD_HEIGHT / PIXEL_SCALE,
    STRIP_WIDTH = SCREEN_WIDTH / 2,
    STRIP_ROWS = 6,
    LOCAL_LEFT = 10,
    LOCAL_TOP = 14,
    LOCAL_WIDTH = 100,
    LOCAL_HEIGHT = 86,
};

_Static_assert(BOARD_LCD_WIDTH == 240 && BOARD_LCD_HEIGHT == 240, "Face art requires a 240x240 display");

enum ink {
    BACKGROUND,
    EDGE,
    LENS,
    PUPIL,
    GLINT,
    BROW,
};

static const uint16_t palette[] = {
    [BACKGROUND] = PANEL_RGB565(8, 12, 24),
    [EDGE] = PANEL_RGB565(42, 125, 127),
    [LENS] = PANEL_RGB565(105, 234, 198),
    [PUPIL] = PANEL_RGB565(13, 36, 52),
    [GLINT] = PANEL_RGB565(220, 255, 239),
    [BROW] = PANEL_RGB565(75, 169, 166),
};

// Unit quarter circle, sampled at 1/16 steps for rounded pixel silhouettes.
static const uint8_t circle_height[] = {16, 16, 16, 16, 15, 15, 15, 14, 14, 13, 12, 12, 11, 9, 8, 6, 0};

// Store palette indices at the art resolution. Expand only changed pixels
// to RGB565 for the LCD transfer.
static uint8_t local_pixels[LOCAL_HEIGHT][LOCAL_WIDTH];
static uint8_t shown[SCREEN_HEIGHT][SCREEN_WIDTH];
static uint16_t output_pixels[STRIP_WIDTH * STRIP_ROWS * PIXEL_SCALE * PIXEL_SCALE];
static bool screen_known;

static int min_int(int a, int b) { return a < b ? a : b; }
static int max_int(int a, int b) { return a > b ? a : b; }

static int rounded_divide(int numerator, int denominator)
{
    int half = denominator / 2;
    return (numerator + (numerator < 0 ? -half : half)) / denominator;
}

static int curved_center(int center, int tilt, int curve, int offset, int width)
{
    return center + rounded_divide(offset * (tilt * width + curve * offset), width * width);
}

static int rounded_height(int distance, int width, int height, int corner)
{
    int radius_x = min_int(width, max_int(1, corner));
    int at_corner = distance - (width - radius_x);
    if (at_corner <= 0) {
        return height;
    }
    int sample = rounded_divide(at_corner * 16, radius_x);
    int cut = (16 - circle_height[sample]) * min_int(height, corner);
    return height - rounded_divide(cut, 16);
}

static void paint_span(int column, int top, int bottom, enum ink color)
{
    const int first = max_int(0, top - LOCAL_TOP);
    const int last = min_int(LOCAL_HEIGHT - 1, bottom - LOCAL_TOP);
    for (int row = first; row <= last; ++row) {
        local_pixels[row][column] = color;
    }
}

static void raster_eye(const int8_t eye[EYE_FIELDS], uint8_t blink)
{
    const face_eyelid_pose_t lids = face_rig_eyelids(eye, blink);
    const int width = max_int(1, eye[EYE_WIDTH]);
    const int brow_width = max_int(1, eye[BROW_WIDTH]);
    const int pupil_width = max_int(1, eye[PUPIL_WIDTH]);
    const int pupil_height = min_int(pupil_width + 2, eye[EYE_HEIGHT] - 3);
    const int pupil_y = eye[EYE_Y] + eye[PUPIL_Y] - 1;
    const int span = max_int(width, brow_width);

    for (int offset = -span; offset <= span; ++offset) {
        const int column = eye[EYE_X] + offset - LOCAL_LEFT;
        if ((unsigned)column >= LOCAL_WIDTH) {
            continue;
        }
        const int distance = abs(offset);
        if (distance <= brow_width) {
            const int y = curved_center(eye[BROW_Y], eye[BROW_TILT], eye[BROW_CURVE], offset, brow_width);
            const int thickness = distance == brow_width ? 0 : 1;
            paint_span(column, y - thickness, y + thickness, BROW);
        }
        if (distance > width) {
            continue;
        }

        const int y = curved_center(lids.center_y, eye[EYE_TILT], eye[EYE_CURVE], offset, width);
        const int radius = rounded_height(distance, width, lids.aperture, max_int(1, eye[EYE_CORNER]));
        int top = y - radius;
        int bottom = y + radius;
        if (lids.aperture <= 3) {
            paint_span(column, top, bottom, LENS);
            continue;
        }

        paint_span(column, top, bottom, EDGE);
        if (distance == width) {
            continue;
        }
        ++top;
        bottom -= 2;
        paint_span(column, top, bottom, LENS);

        const int pupil_offset = offset - eye[PUPIL_X];
        if (pupil_height > 0 && abs(pupil_offset) <= pupil_width) {
            const int pupil_radius = rounded_height(abs(pupil_offset), pupil_width, pupil_height, pupil_width);
            const int pupil_top = max_int(top, pupil_y - pupil_radius);
            const int pupil_bottom = min_int(bottom, pupil_y + pupil_radius);
            paint_span(column, pupil_top, pupil_bottom, PUPIL);
            if (pupil_height >= 3 && (pupil_offset == -1 || pupil_offset == 0)) {
                paint_span(column, max_int(pupil_top, pupil_y - 3), min_int(pupil_bottom, pupil_y - 2), GLINT);
            }
        }
    }
}

static void raster_mouth(const int8_t mouth[MOUTH_FIELDS], unsigned jaw_down)
{
    const int width = max_int(1, mouth[MOUTH_WIDTH]);
    const int opening = max_int(0, mouth[MOUTH_OPEN]);
    for (int offset = -width; offset <= width; ++offset) {
        const int column = mouth[MOUTH_X] + offset - LOCAL_LEFT;
        if ((unsigned)column >= LOCAL_WIDTH) {
            continue;
        }
        const int distance = abs(offset);
        const int contour = circle_height[16 * distance / width];
        const int height = distance == width ? 0 : 1 + rounded_divide(opening * contour, 16);
        const int center = curved_center(mouth[MOUTH_Y], mouth[MOUTH_TILT], mouth[MOUTH_CURVE], offset, width);
        // Jaw movement falls off at the fixed corners of the lips.
        const int drop = rounded_divide((int)jaw_down * contour, 16);
        const int top = center - height + drop / 3;
        const int bottom = center + height + drop;
        paint_span(column, top, bottom, LENS);
        if (bottom - top > 4 && distance <= width - 2) {
            paint_span(column, top + 2, bottom - 2, PUPIL);
            paint_span(column, bottom - 2, bottom - 2, EDGE);
        }
    }
}

static uint8_t sample_local(int32_t x, int32_t y)
{
    const int column = (x + HEAD_TRANSFORM_UNIT / 2) / HEAD_TRANSFORM_UNIT - LOCAL_LEFT;
    const int row = (y + HEAD_TRANSFORM_UNIT / 2) / HEAD_TRANSFORM_UNIT - LOCAL_TOP;
    if ((unsigned)column >= LOCAL_WIDTH || (unsigned)row >= LOCAL_HEIGHT) {
        return BACKGROUND;
    }
    return local_pixels[row][column];
}

static esp_err_t draw_strip(const face_head_transform_t *head, int x, int y, int rows)
{
    int left = x + STRIP_WIDTH;
    int right = x - 1;
    int top = y + rows;
    int bottom = y - 1;
    for (int row = y; row < y + rows; ++row) {
        int32_t source_x = head->source_x_at_origin + head->cosine * x + head->sine * row;
        int32_t source_y = head->source_y_at_origin - head->sine * x + head->cosine * row;
        for (int col = x; col < x + STRIP_WIDTH; ++col) {
            const uint8_t sample = sample_local(source_x, source_y);
            source_x += head->cosine;
            source_y -= head->sine;
            if (shown[row][col] != sample) {
                shown[row][col] = sample;
                left = min_int(left, col);
                right = max_int(right, col);
                top = min_int(top, row);
                bottom = max_int(bottom, row);
            }
        }
    }
    if (right < left) {
        return ESP_OK;
    }

    const int width = PIXEL_SCALE * (right - left + 1);
    for (int row = top; row <= bottom; ++row) {
        const uint8_t *src = &shown[row][left];
        uint16_t *dest = output_pixels + (row - top) * PIXEL_SCALE * width;
        for (int col = 0; col < width; col += PIXEL_SCALE) {
            const uint16_t color = palette[*src++];
            dest[col] = dest[col + 1] = color;
        }
        memcpy(dest + width, dest, width * sizeof(*dest));
    }
    return panel_display_draw(PIXEL_SCALE * left, PIXEL_SCALE * top, width, PIXEL_SCALE * (bottom - top + 1),
                              output_pixels);
}

esp_err_t face_renderer_clear(void)
{
    const esp_err_t result = panel_display_fill(0, 0, BOARD_LCD_WIDTH, BOARD_LCD_HEIGHT, palette[BACKGROUND]);
    screen_known = result == ESP_OK;
    if (screen_known) {
        memset(shown, BACKGROUND, sizeof(shown));
    }
    return result;
}

esp_err_t face_renderer_draw(const face_rig_frame_t *frame)
{
    if (!screen_known) {
        const esp_err_t result = face_renderer_clear();
        if (result != ESP_OK) {
            return result;
        }
    }
    memset(local_pixels, BACKGROUND, sizeof(local_pixels));
    for (unsigned side = 0; side < 2; ++side) {
        raster_eye(frame->local.eyes[side], frame->blink);
    }
    raster_mouth(frame->local.mouth, frame->jaw_down);

    const face_head_transform_t head = face_rig_head_transform(frame->head);
    for (int y = 0; y < SCREEN_HEIGHT; y += STRIP_ROWS) {
        const int rows = min_int(STRIP_ROWS, SCREEN_HEIGHT - y);
        for (int x = 0; x < SCREEN_WIDTH; x += STRIP_WIDTH) {
            const esp_err_t result = draw_strip(&head, x, y, rows);
            if (result != ESP_OK) {
                // A failed partial transfer leaves the LCD contents unknown.
                screen_known = false;
                return result;
            }
        }
    }
    return ESP_OK;
}
