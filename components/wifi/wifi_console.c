#include "panel_wifi.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "esp_console.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "panel_serial.h"

enum { PASSWORD_CAPACITY = 65 };

static int wifi_command(int argc, char **argv)
{
    if (argc == 1 || (argc == 2 && strcmp(argv[1], "status") == 0)) {
        char status[24];
        panel_wifi_status_text(status, sizeof(status));
        puts(status);
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "scan") == 0) {
        uint16_t count = 0;
        esp_err_t err = panel_wifi_scan(&count);
        if (err == ESP_OK) {
            printf("Wi-Fi scan complete. Access points: %u\n", (unsigned)count);
        } else {
            printf("Wi-Fi scan failed: %s\n", esp_err_to_name(err));
        }
        return err == ESP_OK ? 0 : 1;
    }
    if (argc == 2 && strcmp(argv[1], "forget") == 0) {
        esp_err_t err = panel_wifi_forget_network();
        printf("Saved Wi-Fi: %s\n", err == ESP_OK ? "removed" : esp_err_to_name(err));
        return err == ESP_OK ? 0 : 1;
    }
    if (argc == 3 && strcmp(argv[1], "join") == 0) {
        char password[PASSWORD_CAPACITY] = {0};
        bool entered = panel_serial_read_secret("Wi-Fi password (hidden, Enter for open Wi-Fi, Ctrl+C to cancel): ",
                                               password, sizeof(password));
        esp_err_t err = entered ? panel_wifi_save_network(argv[2], password) : ESP_ERR_INVALID_STATE;
        explicit_bzero(password, sizeof(password));
        if (!entered) {
            return 1;
        }
        if (err != ESP_OK) {
            printf("Wi-Fi settings could not be saved: %s\n", esp_err_to_name(err));
            return 1;
        }
        puts("Wi-Fi settings saved. Restarting to connect.");
        fflush(stdout);
        vTaskDelay(pdMS_TO_TICKS(300));
        esp_restart();
    }
    puts("Usage: wifi status | wifi scan | wifi join \"SSID\" | wifi forget");
    return 1;
}

esp_err_t panel_wifi_register_console(void)
{
    const esp_console_cmd_t command = {
        .command = "wifi",
        .help = "wifi status | wifi scan | wifi join \"SSID\" | wifi forget",
        .func = wifi_command,
    };
    return esp_console_cmd_register(&command);
}
