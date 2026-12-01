#include "panel_serial.h"

#include <stdio.h>

#include "esp_check.h"
#include "esp_console.h"

bool panel_serial_read_secret(const char *prompt, char *value, size_t capacity)
{
    fputs(prompt, stdout);
    fflush(stdout);
    size_t length = 0;
    size_t excess = 0;
    for (;;) {
        int character = getchar();
        if (character == EOF || character == 3) {
            puts("\nCancelled.");
            return false;
        }
        if (character == '\n' || character == '\r') {
            putchar('\n');
            value[length] = '\0';
            if (excess) {
                puts("Input is too long.");
            }
            return excess == 0;
        }
        if (character == '\b' || character == 127) {
            if (excess) {
                --excess;
            } else if (length) {
                --length;
            }
        } else if (character >= 32 && character <= 126) {
            if (length + 1 < capacity) {
                value[length++] = (char)character;
            } else {
                ++excess;
            }
        }
    }
}

esp_err_t panel_serial_start(esp_err_t (*register_commands)(void))
{
    const char *tag = "panel_serial";
    esp_console_repl_config_t repl_config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    repl_config.prompt = "panel>";
    repl_config.max_cmdline_length = PANEL_SERIAL_MAX_LINE;
    const esp_console_dev_uart_config_t uart = ESP_CONSOLE_DEV_UART_CONFIG_DEFAULT();
    esp_console_repl_t *repl = NULL;
    esp_err_t ret;

    ESP_RETURN_ON_ERROR(esp_console_new_repl_uart(&uart, &repl_config, &repl), tag, "create UART console");
    ESP_GOTO_ON_ERROR(esp_console_register_help_command(), fail, tag, "register help");
    ESP_GOTO_ON_ERROR(register_commands(), fail, tag, "register project commands");
    ESP_GOTO_ON_ERROR(esp_console_start_repl(repl), fail, tag, "start UART console");
    return ESP_OK;

fail:
    repl->del(repl);
    return ret;
}
