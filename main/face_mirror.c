#include "face_mirror.h"

#include <stdio.h>
#include <string.h>

#include "esp_console.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "panel_face.h"

enum {
    FACE_PAGE_MARKER = 2,
    FACE_FRAME_SIZE = 2 + PANEL_FACE_SNAPSHOT_SIZE,
};

_Static_assert(PANEL_FACE_COUNT <= PANEL_FACE_CUSTOM, "Reserve the last expression ID for custom clips");

typedef struct {
    uint8_t bytes[FACE_FRAME_SIZE];
} mirror_frame_t;

static portMUX_TYPE lease_lock = portMUX_INITIALIZER_UNLOCKED;
static bool lease_enabled;
static TickType_t lease_start;
static StaticQueue_t frame_queue_storage;
static uint8_t frame_queue_data[sizeof(mirror_frame_t)];
static QueueHandle_t frame_queue;

static bool mirror_is_enabled(void)
{
    portENTER_CRITICAL(&lease_lock);
    bool active = lease_enabled && xTaskGetTickCount() - lease_start < pdMS_TO_TICKS(9000);
    portEXIT_CRITICAL(&lease_lock);
    return active;
}

static void send_frames(void *arg)
{
    (void)arg;
    const char hex[] = "0123456789abcdef";
    const char prefix[] = "@FACE2 ";
    mirror_frame_t frame;
    for (;;) {
        if (xQueueReceive(frame_queue, &frame, portMAX_DELAY) != pdTRUE || !mirror_is_enabled()) {
            continue;
        }
        char line[sizeof(prefix) + 2 * FACE_FRAME_SIZE];
        memcpy(line, prefix, sizeof(prefix) - 1);
        char *cursor = line + sizeof(prefix) - 1;
        for (size_t i = 0; i < sizeof(frame.bytes); ++i) {
            *cursor++ = hex[frame.bytes[i] >> 4];
            *cursor++ = hex[frame.bytes[i] & 15];
        }
        *cursor = '\0';
        puts(line);
    }
}

esp_err_t panel_mirror_init(void)
{
    frame_queue = xQueueCreateStatic(1, sizeof(mirror_frame_t), frame_queue_data, &frame_queue_storage);
    if (xTaskCreate(send_frames, "panel_mirror", 2304, NULL, 1, NULL) != pdPASS) {
        frame_queue = NULL;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

void panel_mirror_publish(void)
{
    static mirror_frame_t previous;
    static int64_t previous_at;
    if (!frame_queue || !mirror_is_enabled()) {
        previous_at = 0;
        return;
    }

    mirror_frame_t frame = {.bytes = {FACE_PAGE_MARKER}};
    panel_face_expression_t expression;
    if (!panel_face_snapshot(frame.bytes + 2, &expression)) {
        return;
    }
    frame.bytes[1] = expression;

    int64_t now = esp_timer_get_time();
    if (!previous_at || memcmp(previous.bytes, frame.bytes, sizeof(frame.bytes)) != 0 ||
        now - previous_at >= 500000) {
        previous = frame;
        previous_at = now;
        xQueueOverwrite(frame_queue, &frame);
    }
}

static int mirror_command(int argc, char **argv)
{
    if (argc != 2 || (strcmp(argv[1], "on") && strcmp(argv[1], "off"))) {
        puts("Usage: mirror on|off");
        return 1;
    }
    if (!frame_queue) {
        puts("Screen mirror unavailable.");
        return 1;
    }

    portENTER_CRITICAL(&lease_lock);
    lease_enabled = strcmp(argv[1], "on") == 0;
    lease_start = xTaskGetTickCount();
    portEXIT_CRITICAL(&lease_lock);
    return 0;
}

esp_err_t panel_mirror_register_console(void)
{
    const esp_console_cmd_t command = {
        .command = "mirror",
        .help = "Enable a short screen-sync session over USB",
        .func = mirror_command,
    };
    return esp_console_cmd_register(&command);
}
