#include "assistant.h"
#include "esp_check.h"
#include "esp_timer.h"
#include "face_mirror.h"
#include "nvs_flash.h"
#include "panel_ble.h"
#include "panel_display.h"
#include "panel_face.h"
#include "panel_input.h"
#include "panel_serial.h"
#include "panel_smart_home.h"
#include "panel_wifi.h"

static const char *TAG = "panel";

static void start_connections(void)
{
    ESP_RETURN_VOID_ON_ERROR(nvs_flash_init(), TAG, "initialize settings storage");

    esp_err_t wifi = panel_wifi_init();
    if (wifi != ESP_OK) {
        ESP_LOGE(TAG, "Wi-Fi startup: %s", esp_err_to_name(wifi));
    }

    esp_err_t ble = panel_ble_init();
    if (ble != ESP_OK) {
        ESP_LOGE(TAG, "BLE startup: %s", esp_err_to_name(ble));
    }
}

static esp_err_t register_commands(void)
{
    ESP_RETURN_ON_ERROR(panel_wifi_register_console(), TAG, "register wifi");
    ESP_RETURN_ON_ERROR(panel_input_register_console(), TAG, "register joystick");
    ESP_RETURN_ON_ERROR(panel_smart_home_register_console(), TAG, "register IR remote");
    ESP_RETURN_ON_ERROR(panel_mirror_register_console(), TAG, "register mirror");
    return panel_assistant_register_console();
}

void app_main(void)
{
    ESP_RETURN_VOID_ON_ERROR(panel_display_init(), TAG, "start display");
    ESP_RETURN_VOID_ON_ERROR(panel_face_open(), TAG, "open face display");
    ESP_RETURN_VOID_ON_ERROR(panel_face_tick(esp_timer_get_time()), TAG, "draw initial face");
    ESP_LOGI(TAG, "Face display ready");
    start_connections();
    ESP_ERROR_CHECK_WITHOUT_ABORT(panel_input_init());
    ESP_ERROR_CHECK_WITHOUT_ABORT(panel_smart_home_init());
    ESP_ERROR_CHECK_WITHOUT_ABORT(panel_mirror_init());
    ESP_ERROR_CHECK_WITHOUT_ABORT(panel_serial_start(register_commands));
    ESP_RETURN_VOID_ON_ERROR(panel_assistant_run(), TAG, "run face controls");
}
