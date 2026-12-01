#include "assistant.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_check.h"
#include "esp_console.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "face_mirror.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "panel_face.h"
#include "panel_face_clip.h"
#include "panel_input.h"
#include "panel_serial.h"
#include "panel_wifi.h"

static const char *TAG = "panel_assistant";

_Static_assert(PANEL_FACE_CLIP_MAX_HEX + sizeof("face clip ") <= PANEL_SERIAL_MAX_LINE,
               "Face clip command must fit in the console line");

typedef struct {
    panel_face_expression_t expression;
    panel_face_reaction_t reaction;
    unsigned intensity;
    bool use_clip;
    panel_face_clip_t clip;
} face_request_t;

static QueueHandle_t face_requests;
static StaticQueue_t face_queue;
static uint8_t face_queue_storage[sizeof(face_request_t)];

static const char *const expression_names[PANEL_FACE_COUNT] = {
#define PANEL_FACE(id, command, label, group, motion) [PANEL_FACE_##id] = command,
#include "panel_face_catalog.def"
#undef PANEL_FACE
};

static const char *const reaction_names[PANEL_FACE_REACTION_COUNT] = {
#define PANEL_REACTION(id, command, label, description) [PANEL_FACE_REACTION_##id] = #command,
#include "panel_face_reactions.def"
#undef PANEL_REACTION
};

static panel_face_expression_t random_expression(panel_face_expression_t current)
{
    const bool exclude_current = (unsigned)current < PANEL_FACE_COUNT;
    unsigned next = esp_random() % (PANEL_FACE_COUNT - exclude_current);
    if (exclude_current && next >= (unsigned)current) {
        ++next;
    }
    return (panel_face_expression_t)next;
}

static void print_names(const char *const *names, unsigned first, unsigned end)
{
    for (unsigned i = first; i < end; ++i) {
        printf("%s%c", names[i], (i - first) % 8 == 7 || i + 1 == end ? '\n' : ' ');
    }
}

static int face_command(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "list") == 0) {
        print_names(expression_names, 0, PANEL_FACE_COUNT);
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "reactions") == 0) {
        print_names(reaction_names, PANEL_FACE_REACTION_NONE + 1, PANEL_FACE_REACTION_COUNT);
        return 0;
    }
    if (argc == 3 && strcmp(argv[1], "clip") == 0) {
        face_request_t request = { .use_clip = true };
        if (panel_face_clip_decode(argv[2], &request.clip) != ESP_OK) {
            puts("Invalid face clip.");
            return 1;
        }
        xQueueOverwrite(face_requests, &request);
        puts("Clip queued");
        return 0;
    }

    bool reaction = argc > 1 && strcmp(argv[1], "react") == 0;
    int name_index = reaction ? 2 : 1;
    if (argc == name_index + 1 || argc == name_index + 2) {
        long intensity = 100;
        if (argc == name_index + 2) {
            const char *text = argv[name_index + 1];
            char *end;
            intensity = strtol(text, &end, 10);
            if (end == text || *end != '\0' || intensity < 0 || intensity > 100) {
                puts("Intensity must be an integer from 0 to 100.");
                return 1;
            }
        }

        const char *const *names = reaction ? reaction_names : expression_names;
        unsigned first = reaction ? PANEL_FACE_REACTION_NONE + 1 : 0;
        unsigned count = reaction ? PANEL_FACE_REACTION_COUNT : PANEL_FACE_COUNT;
        for (unsigned i = first; i < count; ++i) {
            if (strcmp(argv[name_index], names[i]) == 0) {
                face_request_t request = { .intensity = (unsigned)intensity };
                if (reaction) {
                    request.reaction = (panel_face_reaction_t)i;
                } else {
                    request.expression = (panel_face_expression_t)i;
                }
                xQueueOverwrite(face_requests, &request);
                printf("%s queued: %s\n", reaction ? "Reaction" : "Face", names[i]);
                return 0;
            }
        }
    }
    puts("Usage: face list | face <expression> [0-100] | face reactions | face react <reaction> [0-100] | face clip <hex>");
    return 1;
}

esp_err_t panel_assistant_register_console(void)
{
    face_requests = xQueueCreateStatic(1, sizeof(face_request_t), face_queue_storage, &face_queue);
    ESP_RETURN_ON_FALSE(face_requests != NULL, ESP_ERR_NO_MEM, TAG, "create face update queue");
    const esp_console_cmd_t command = {
        .command = "face",
        .help = "List or play expressions, reactions and custom clips",
        .func = face_command,
    };
    return esp_console_cmd_register(&command);
}

static esp_err_t play_face(const face_request_t *request)
{
    if (request->use_clip) {
        return panel_face_play_clip(&request->clip);
    }
    if (request->reaction != PANEL_FACE_REACTION_NONE) {
        return panel_face_play_reaction(request->reaction, request->intensity);
    }
    if (request->expression == PANEL_FACE_STARTLED) {
        return panel_face_play_reaction(PANEL_FACE_REACTION_STARTLE_RECOVER, request->intensity);
    }
    return panel_face_set_intensity(request->expression, request->intensity);
}

esp_err_t panel_assistant_run(void)
{
    int64_t wifi_poll_at = 0;
    for (;;) {
        int64_t now = esp_timer_get_time();
        if (now >= wifi_poll_at) {
            panel_wifi_poll();
            wifi_poll_at = now + 1000000;
        }

        if (panel_input_take_face_change()) {
            panel_face_expression_t current = PANEL_FACE_IDLE;
            panel_face_snapshot(NULL, &current);
            face_request_t request = { .expression = random_expression(current), .intensity = 100 };
            ESP_RETURN_ON_ERROR(play_face(&request), TAG, "choose random face");
            ESP_LOGI(TAG, "Random face: %s", expression_names[request.expression]);
        }

        face_request_t preview;
        if (face_requests && xQueueReceive(face_requests, &preview, 0) == pdTRUE) {
            ESP_RETURN_ON_ERROR(play_face(&preview), TAG, "apply face request");
        }

        ESP_RETURN_ON_ERROR(panel_face_tick(esp_timer_get_time()), TAG, "draw face frame");
        panel_mirror_publish();
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
