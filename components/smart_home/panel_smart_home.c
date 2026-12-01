#include "panel_smart_home.h"

#include <inttypes.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "board_pins.h"
#include "driver/gpio.h"
#include "driver/rmt_rx.h"
#include "esp_check.h"
#include "esp_console.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "ir_nec.h"
#include "nvs.h"
#include "panel_input.h"

enum { RX_SYMBOLS = 64, REPEAT_GAP_MS = 170, LEARN_WINDOW_MS = 15000 };

static const char *TAG = "panel_ir";
static const char *NVS_NAMESPACE = "panel_ir";
static const char *CODE_KEY = "button";
static StaticQueue_t rx_queue_storage;
static uint8_t rx_queue_bytes[sizeof(rmt_rx_done_event_data_t)];
static QueueHandle_t rx_queue;
static atomic_bool listening;
static atomic_uint_least32_t learned_code;
static atomic_uint_least32_t learn_started;
static atomic_uint received_count;
static atomic_uint decoded_count;
static atomic_uint last_symbol_count;
static atomic_uint_least32_t last_leader;
static atomic_uint input_edges;
static int weak_pulldown_level;
static bool edge_counter_ready;

static void count_input_edge(void *context)
{
    (void)context;
    atomic_fetch_add_explicit(&input_edges, 1, memory_order_relaxed);
}

static esp_err_t start_edge_counter(void)
{
    esp_err_t result = gpio_install_isr_service(0);
    if (result != ESP_OK && result != ESP_ERR_INVALID_STATE) {
        return result;
    }
    ESP_RETURN_ON_ERROR(gpio_set_intr_type(BOARD_IR_RX, GPIO_INTR_ANYEDGE), TAG, "watch IR input");
    return gpio_isr_handler_add(BOARD_IR_RX, count_input_edge, NULL);
}

static void load_code(void)
{
    nvs_handle_t storage;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &storage) == ESP_OK) {
        uint32_t code;
        if (nvs_get_u32(storage, CODE_KEY, &code) == ESP_OK) {
            atomic_store(&learned_code, code);
        }
        nvs_close(storage);
    }
}

static esp_err_t save_code(uint32_t code)
{
    nvs_handle_t storage;
    ESP_RETURN_ON_ERROR(nvs_open(NVS_NAMESPACE, NVS_READWRITE, &storage), TAG, "open IR settings");
    esp_err_t result = nvs_set_u32(storage, CODE_KEY, code);
    if (result == ESP_OK) {
        result = nvs_commit(storage);
    }
    nvs_close(storage);
    return result;
}

static bool receive_done(rmt_channel_handle_t channel, const rmt_rx_done_event_data_t *event, void *context)
{
    (void)channel;
    BaseType_t wake = pdFALSE;
    xQueueSendFromISR((QueueHandle_t)context, event, &wake);
    return wake == pdTRUE;
}

static void trigger_face(uint32_t code, TickType_t now)
{
    uint_least32_t started = atomic_load(&learn_started);
    if (started && now - started < pdMS_TO_TICKS(LEARN_WINDOW_MS) &&
        atomic_compare_exchange_strong(&learn_started, &started, 0)) {
        esp_err_t result = save_code(code);
        if (result != ESP_OK) {
            ESP_LOGW(TAG, "Could not save learned IR button: %s", esp_err_to_name(result));
            return;
        }
        atomic_store(&learned_code, code);
        ESP_LOGI(TAG, "Learned IR button 0x%08" PRIX32, code);
    }

    uint32_t selected = atomic_load(&learned_code);
    if (!selected || selected == code) {
        if (panel_input_request_face_change()) {
            ESP_LOGI(TAG, "NEC button 0x%08" PRIX32, code);
        }
    }
}

static void receive_ir(void *context)
{
    rmt_channel_handle_t receiver = context;
    const rmt_receive_config_t config = {
        .signal_range_min_ns = 1250,
        .signal_range_max_ns = 12000000,
    };
    rmt_symbol_word_t symbols[RX_SYMBOLS];
    uint32_t last_code = 0;
    TickType_t last_at = 0;
    for (;;) {
        esp_err_t result = rmt_receive(receiver, symbols, sizeof(symbols), &config);
        atomic_store(&listening, result == ESP_OK);
        if (result != ESP_OK) {
            ESP_LOGW(TAG, "IR receive: %s", esp_err_to_name(result));
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }
        rmt_rx_done_event_data_t received;
        if (xQueueReceive(rx_queue, &received, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        if (received.num_symbols) {
            atomic_store(&last_leader, received.received_symbols[0].val);
            atomic_store(&last_symbol_count, received.num_symbols);
            atomic_fetch_add(&received_count, 1);
        }

        uint32_t code;
        ir_nec_frame_t kind = ir_nec_decode(received.received_symbols, received.num_symbols, &code);
        TickType_t now = xTaskGetTickCount();
        bool recent = last_code && now - last_at < pdMS_TO_TICKS(REPEAT_GAP_MS);
        if (kind == IR_NEC_REPEAT && recent) {
            last_at = now;
        } else if (kind == IR_NEC_PRESS) {
            atomic_fetch_add(&decoded_count, 1);
            bool held = recent && last_code == code;
            last_code = code;
            last_at = now;
            if (!held) {
                trigger_face(code, now);
            }
        }
    }
}

esp_err_t panel_smart_home_init(void)
{
    load_code();
    rx_queue = xQueueCreateStatic(1, sizeof(rmt_rx_done_event_data_t), rx_queue_bytes, &rx_queue_storage);
    const rmt_rx_channel_config_t config = {
        .gpio_num = BOARD_IR_RX,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 1000000,
        .mem_block_symbols = RX_SYMBOLS,
    };
    rmt_channel_handle_t receiver;
    ESP_RETURN_ON_ERROR(rmt_new_rx_channel(&config, &receiver), TAG, "create IR receiver");
    const rmt_rx_event_callbacks_t callbacks = {.on_recv_done = receive_done};
    esp_err_t ret;
    // The PZ-ESP32 receiver output has a 10 kΩ pull-up to 3.3 V.
    ESP_GOTO_ON_ERROR(gpio_set_pull_mode(BOARD_IR_RX, GPIO_PULLDOWN_ONLY),
                      release_channel, TAG, "check IR input bias");
    vTaskDelay(pdMS_TO_TICKS(20));
    weak_pulldown_level = gpio_get_level(BOARD_IR_RX);
    ESP_GOTO_ON_ERROR(gpio_set_pull_mode(BOARD_IR_RX, GPIO_PULLUP_ONLY),
                      release_channel, TAG, "pull up IR input");
    ESP_GOTO_ON_ERROR(rmt_rx_register_event_callbacks(receiver, &callbacks, rx_queue),
                      release_channel, TAG, "register IR callback");
    ESP_GOTO_ON_ERROR(rmt_enable(receiver), release_channel, TAG, "enable IR receiver");
    ESP_GOTO_ON_FALSE(xTaskCreate(receive_ir, "panel_ir", 3072, receiver, 4, NULL) == pdPASS,
                      ESP_ERR_NO_MEM, disable_channel, TAG, "start IR receiver task");
    esp_err_t counter = start_edge_counter();
    edge_counter_ready = counter == ESP_OK;
    if (!edge_counter_ready) {
        ESP_LOGW(TAG, "IR input edge counter: %s", esp_err_to_name(counter));
    }
    ESP_LOGI(TAG, "NEC receiver initialized on GPIO%d", BOARD_IR_RX);
    return ESP_OK;

disable_channel:
    rmt_disable(receiver);
release_channel:
    rmt_del_channel(receiver);
    return ret;
}

static int ir_command(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "status") == 0) {
        if (!atomic_load(&listening)) {
            puts("IR receiver unavailable.");
        } else {
            uint32_t code = atomic_load(&learned_code);
            if (code) {
                printf("IR ready on GPIO%d. Learned button: 0x%08" PRIX32 "\n", BOARD_IR_RX, code);
            } else {
                printf("IR ready on GPIO%d. Any NEC button can change the face.\n", BOARD_IR_RX);
            }
            rmt_symbol_word_t leader = {.val = atomic_load(&last_leader)};
            printf("IR frames: %u. NEC presses: %u. Last symbols: %u (%u:%u us, %u:%u us).\n",
                   atomic_load(&received_count), atomic_load(&decoded_count),
                   atomic_load(&last_symbol_count), leader.level0, leader.duration0,
                   leader.level1, leader.duration1);
            printf("IR input level: %d. With weak pulldown at boot: %d.",
                   gpio_get_level(BOARD_IR_RX), weak_pulldown_level);
            if (edge_counter_ready) {
                printf(" GPIO edges: %u.", atomic_load_explicit(&input_edges, memory_order_relaxed));
            }
            putchar('\n');
        }
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "learn") == 0) {
        if (!atomic_load(&listening)) {
            puts("IR receiver unavailable.");
            return 1;
        }
        atomic_store(&learn_started, xTaskGetTickCount());
        puts("IR learning started. Press one NEC button within 15 seconds.");
        return 0;
    }
    puts("Usage: ir status|learn");
    return 1;
}

esp_err_t panel_smart_home_register_console(void)
{
    const esp_console_cmd_t command = {
        .command = "ir",
        .help = "Show the NEC receiver status or learn a remote button",
        .func = ir_command,
    };
    return esp_console_cmd_register(&command);
}
