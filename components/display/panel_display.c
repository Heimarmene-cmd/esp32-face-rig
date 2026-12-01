#include "panel_display.h"

#include <stddef.h>

#include "board_pins.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_lcd_io_spi.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_st7789.h"

#define LCD_SPI_HOST SPI3_HOST

enum {
    LCD_SPI_HZ = 10 * 1000 * 1000,
    TRANSFER_ROWS = 12,
};

static const char *TAG = "panel_display";
static esp_lcd_panel_io_handle_t panel_io;
static esp_lcd_panel_handle_t panel;
static DMA_ATTR uint16_t transfer_pixels[BOARD_LCD_WIDTH * TRANSFER_ROWS];

esp_err_t panel_display_init(void)
{
    ESP_RETURN_ON_FALSE(!panel, ESP_ERR_INVALID_STATE, TAG, "display already initialized");

    const gpio_config_t backlight = {
        .pin_bit_mask = 1ULL << BOARD_LCD_BACKLIGHT,
        .mode = GPIO_MODE_OUTPUT,
    };
    const spi_bus_config_t bus = {
        .mosi_io_num = BOARD_LCD_DATA,
        .miso_io_num = -1,
        .sclk_io_num = BOARD_LCD_CLOCK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = sizeof(transfer_pixels),
    };
    const esp_lcd_panel_io_spi_config_t io_config = {
        .cs_gpio_num = BOARD_LCD_CS,
        .dc_gpio_num = BOARD_LCD_DC,
        .spi_mode = 0,
        .pclk_hz = LCD_SPI_HZ,
        .trans_queue_depth = 1,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    const esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = BOARD_LCD_RESET,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
    };

    esp_lcd_panel_handle_t new_panel = NULL;
    esp_lcd_panel_io_handle_t new_io = NULL;
    esp_err_t ret;

    ESP_RETURN_ON_ERROR(gpio_config(&backlight), TAG, "configure backlight GPIO");
    ESP_GOTO_ON_ERROR(gpio_set_level(BOARD_LCD_BACKLIGHT, 0), release_backlight, TAG, "disable backlight");
    ESP_GOTO_ON_ERROR(spi_bus_initialize(LCD_SPI_HOST, &bus, SPI_DMA_CH_AUTO), release_backlight, TAG, "initialize SPI bus");
    ESP_GOTO_ON_ERROR(esp_lcd_new_panel_io_spi(LCD_SPI_HOST, &io_config, &new_io), release_bus, TAG, "create SPI panel IO");
    ESP_GOTO_ON_ERROR(esp_lcd_new_panel_st7789(new_io, &panel_config, &new_panel), release_io, TAG, "create ST7789 panel");
    ESP_GOTO_ON_ERROR(esp_lcd_panel_reset(new_panel), release_panel, TAG, "reset ST7789");
    ESP_GOTO_ON_ERROR(esp_lcd_panel_init(new_panel), release_panel, TAG, "initialize ST7789");
    ESP_GOTO_ON_ERROR(esp_lcd_panel_mirror(new_panel, true, true), release_panel, TAG, "set panel orientation");
    ESP_GOTO_ON_ERROR(esp_lcd_panel_set_gap(new_panel, BOARD_LCD_X_OFFSET, BOARD_LCD_Y_OFFSET),
                      release_panel, TAG, "set panel address offset");
    ESP_GOTO_ON_ERROR(esp_lcd_panel_invert_color(new_panel, true), release_panel, TAG, "set panel inversion");
    ESP_GOTO_ON_ERROR(esp_lcd_panel_disp_on_off(new_panel, true), release_panel, TAG, "turn display on");
    ESP_GOTO_ON_ERROR(gpio_set_level(BOARD_LCD_BACKLIGHT, 1), release_panel, TAG, "turn backlight on");

    panel = new_panel;
    panel_io = new_io;
    ESP_LOGI(TAG, "ST7789 initialized, %d x %d", BOARD_LCD_WIDTH, BOARD_LCD_HEIGHT);
    return ESP_OK;

release_panel:
    esp_lcd_panel_del(new_panel);
release_io:
    esp_lcd_panel_io_del(new_io);
release_bus:
    spi_bus_free(LCD_SPI_HOST);
release_backlight:
    gpio_reset_pin(BOARD_LCD_BACKLIGHT);
    return ret;
}

static esp_err_t draw_rectangle(int x, int y, int width, int height, const uint16_t *pixels, uint16_t color)
{
    ESP_RETURN_ON_FALSE(panel, ESP_ERR_INVALID_STATE, TAG, "display not initialized");
    ESP_RETURN_ON_FALSE(x >= 0 && y >= 0 && width > 0 && height > 0 &&
                       width <= BOARD_LCD_WIDTH - x && height <= BOARD_LCD_HEIGHT - y,
                       ESP_ERR_INVALID_ARG, TAG, "rectangle is outside the display");

    if (!pixels) {
        uint16_t wire_color = __builtin_bswap16(color);
        for (int i = 0; i < width * TRANSFER_ROWS; ++i) {
            transfer_pixels[i] = wire_color;
        }
    }

    for (int row = 0; row < height; row += TRANSFER_ROWS) {
        int rows = height - row;
        if (rows > TRANSFER_ROWS) {
            rows = TRANSFER_ROWS;
        }
        if (pixels) {
            const uint16_t *source = pixels + row * width;
            for (int i = 0; i < width * rows; ++i) {
                transfer_pixels[i] = __builtin_bswap16(source[i]);
            }
        }

        ESP_RETURN_ON_ERROR(esp_lcd_panel_draw_bitmap(panel, x, y + row, x + width, y + row + rows, transfer_pixels),
                            TAG, "queue color data");
        // A parameter transfer with no command waits for the queued color data.
        ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(panel_io, -1, NULL, 0), TAG, "wait for color data");
    }

    return ESP_OK;
}

esp_err_t panel_display_fill(int x, int y, int width, int height, uint16_t color)
{
    return draw_rectangle(x, y, width, height, NULL, color);
}

esp_err_t panel_display_draw(int x, int y, int width, int height, const uint16_t *pixels)
{
    ESP_RETURN_ON_FALSE(pixels, ESP_ERR_INVALID_ARG, TAG, "pixel data is required");
    return draw_rectangle(x, y, width, height, pixels, 0);
}
