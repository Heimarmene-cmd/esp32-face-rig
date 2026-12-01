#include "panel_input.h"

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "board_pins.h"
#include "driver/rtc_io.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_check.h"
#include "esp_console.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "joystick_motion.h"

enum { EVENT_CAPACITY = 8, POLL_MS = 10, READS_PER_SAMPLE = 4 };

static const char *const direction_names[] = {
    [PANEL_DIRECTION_UP] = "up",
    [PANEL_DIRECTION_DOWN] = "down",
    [PANEL_DIRECTION_LEFT] = "left",
    [PANEL_DIRECTION_RIGHT] = "right",
};
static const char *TAG = "panel_input";
static StaticSemaphore_t face_change_storage;
static SemaphoreHandle_t face_changes;
static adc_oneshot_unit_handle_t joystick_adc;
static adc_channel_t channel_x;
static adc_channel_t channel_y;
static atomic_bool center_known;

static esp_err_t read_position(joystick_position_t *position)
{
    joystick_position_t sum = {0};
    for (unsigned i = 0; i < READS_PER_SAMPLE; ++i) {
        int x, y;
        esp_err_t err = adc_oneshot_read(joystick_adc, channel_x, &x);
        if (err == ESP_OK) {
            err = adc_oneshot_read(joystick_adc, channel_y, &y);
        }
        if (err != ESP_OK) {
            return err;
        }
        sum.x += x;
        sum.y += y;
    }
    *position = (joystick_position_t){sum.x / READS_PER_SAMPLE, sum.y / READS_PER_SAMPLE};
    return ESP_OK;
}

bool panel_input_request_face_change(void)
{
    return face_changes && xSemaphoreGive(face_changes) == pdTRUE;
}

static void poll_joystick(void *arg)
{
    (void)arg;
    joystick_motion_t motion = {0};
    TickType_t wake = xTaskGetTickCount();
    for (;;) {
        joystick_position_t position;
        if (read_position(&position) == ESP_OK) {
            bool was_calibrated = motion.calibrated;
            panel_direction_t direction = joystick_motion_update(&motion, position);
            if (was_calibrated != motion.calibrated) {
                atomic_store(&center_known, motion.calibrated);
                if (motion.calibrated) {
                    ESP_LOGI(TAG, "Joystick centered: X=%d Y=%d", motion.center.x, motion.center.y);
                }
            }
            if (direction != PANEL_DIRECTION_NONE) {
                if (panel_input_request_face_change()) {
                    ESP_LOGI(TAG, "Joystick moved %s", direction_names[direction]);
                } else {
                    ESP_LOGW(TAG, "Joystick event queue is full");
                }
            }
        } else {
            motion.stable_samples = 0;
            motion.center_samples = 0;
        }
        xTaskDelayUntil(&wake, pdMS_TO_TICKS(POLL_MS));
    }
}

static esp_err_t configure_axis(gpio_num_t pin, adc_channel_t *channel)
{
    adc_unit_t unit;
    ESP_RETURN_ON_ERROR(adc_oneshot_io_to_channel(pin, &unit, channel), TAG, "joystick pin is not analog");
    ESP_RETURN_ON_FALSE(unit == ADC_UNIT_1, ESP_ERR_INVALID_ARG, TAG, "joystick requires ADC1");
    const adc_oneshot_chan_cfg_t config = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
    };
    ESP_RETURN_ON_ERROR(adc_oneshot_config_channel(joystick_adc, *channel, &config), TAG, "configure ADC1 channel");
    return rtc_gpio_pulldown_en(pin);
}

esp_err_t panel_input_init(void)
{
    if (joystick_adc) {
        return ESP_OK;
    }
    if (!face_changes) {
        face_changes = xSemaphoreCreateCountingStatic(EVENT_CAPACITY, 0, &face_change_storage);
    }
    // USB direction commands stay available if the analog input cannot start.
    const adc_oneshot_unit_init_cfg_t config = {.unit_id = ADC_UNIT_1};
    ESP_RETURN_ON_ERROR(adc_oneshot_new_unit(&config, &joystick_adc), TAG, "start joystick ADC1");
    esp_err_t ret;
    ESP_GOTO_ON_ERROR(configure_axis(BOARD_JOYSTICK_X, &channel_x), release_adc, TAG, "configure joystick X");
    ESP_GOTO_ON_ERROR(configure_axis(BOARD_JOYSTICK_Y, &channel_y), release_adc, TAG, "configure joystick Y");
    ESP_GOTO_ON_FALSE(xTaskCreate(poll_joystick, "panel_joystick", 2560, NULL, 4, NULL) == pdPASS,
                      ESP_ERR_NO_MEM, release_adc, TAG, "start joystick task");
    ESP_LOGI(TAG, "Joystick ADC1 ready on GPIO%d (X), GPIO%d (Y)", BOARD_JOYSTICK_X, BOARD_JOYSTICK_Y);
    return ESP_OK;

release_adc:
    adc_oneshot_del_unit(joystick_adc);
    joystick_adc = NULL;
    return ret;
}

bool panel_input_take_face_change(void)
{
    return face_changes && xSemaphoreTake(face_changes, 0) == pdTRUE;
}

static int joystick_command(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "status") == 0) {
        joystick_position_t position;
        if (!joystick_adc || read_position(&position) != ESP_OK) {
            puts("Joystick ADC unavailable.");
            return 1;
        }
        printf("Joystick ADC: X=%d Y=%d, %s\n", position.x, position.y,
               atomic_load(&center_known) ? "centered" : "waiting for center");
        return 0;
    }
    if (argc == 2) {
        for (unsigned i = PANEL_DIRECTION_UP; i < sizeof(direction_names) / sizeof(direction_names[0]); ++i) {
            if (strcmp(argv[1], direction_names[i]) == 0) {
                if (panel_input_request_face_change()) {
                    return 0;
                }
                puts("Joystick input unavailable.");
                return 1;
            }
        }
    }
    puts("Usage: joystick up|down|left|right|status");
    return 1;
}

esp_err_t panel_input_register_console(void)
{
    const esp_console_cmd_t command = {
        .command = "joystick",
        .help = "Simulate a joystick direction or read ADC status",
        .func = joystick_command,
    };
    return esp_console_cmd_register(&command);
}
