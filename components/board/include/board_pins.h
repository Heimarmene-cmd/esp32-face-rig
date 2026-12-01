#pragma once

enum {
    BOARD_LCD_WIDTH = 240,
    BOARD_LCD_HEIGHT = 240,
    BOARD_LCD_CLOCK = 18,
    BOARD_LCD_DATA = 23,
    BOARD_LCD_RESET = 17,
    BOARD_LCD_DC = 16,
    BOARD_LCD_CS = 14,
    BOARD_LCD_BACKLIGHT = 27,
};

// P2 analog inputs for a joystick powered from 3V3.
enum {
    BOARD_JOYSTICK_X = 32,
    BOARD_JOYSTICK_Y = 33,
    BOARD_JOYSTICK_X_SIGN = 1, // Positive displacement is right.
    BOARD_JOYSTICK_Y_SIGN = 1, // Positive displacement is down.
};

// Jumper the powered 3V3 receiver's J2 IR output to P2 GPIO26.
enum { BOARD_IR_RX = 26 };

// Address window for a 240x240 ST7789 in this portrait orientation.
enum {
    BOARD_LCD_X_OFFSET = 0,
    BOARD_LCD_Y_OFFSET = 80,
};
