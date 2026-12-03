#pragma once
/*
 * Waveshare ESP32-S3-Touch-LCD-2 — ST7789T3 240x320 + touch CST816D, usado en horizontal 320x240.
 * Pines tomados de los ejemplos ESP-IDF oficiales (github.com/waveshareteam/ESP32-S3-Touch-LCD-2).
 *
 * IMU QMI8658 en el mismo I2C que el touch (0x6B): system/imu.c
 * Batería: ADC1 canal 4 (GPIO5), divisor 1/3: system/battery.c
 * No usados: tarjeta SD (mismo bus SPI, CS = GPIO41)
 *   - Cámara: GPIO 2, 4, 6-17, 21
 */

#define BOARD_NAME                "ESP32-S3-Touch-LCD-2"

#define BOARD_LCD_HOST            SPI2_HOST
#define BOARD_LCD_PIXEL_CLOCK_HZ  (80 * 1000 * 1000)
#define BOARD_LCD_PIN_SCLK        39
#define BOARD_LCD_PIN_MOSI        38
#define BOARD_LCD_PIN_MISO        40
#define BOARD_LCD_PIN_CS          45
#define BOARD_LCD_PIN_DC          42
#define BOARD_LCD_PIN_RST         (-1)

/* Resolución tal como la ve LVGL (horizontal) */
#define BOARD_LCD_H_RES           320
#define BOARD_LCD_V_RES           240
#define BOARD_LCD_OFFSET_X        0
#define BOARD_LCD_OFFSET_Y        0

/* Controlador: driver ST7789 incluido en ESP-IDF (esp_lcd_new_panel_st7789) */
#define BOARD_LCD_BGR             0
#define BOARD_LCD_INVERT_COLOR    1
/* Rotación a horizontal (verificada en hardware) */
#define BOARD_LCD_SWAP_XY         true
#define BOARD_LCD_MIRROR_X        true
#define BOARD_LCD_MIRROR_Y        false

#define BOARD_LCD_BL_GPIO         1

#define BOARD_TOUCH_I2C_NUM       I2C_NUM_0
#define BOARD_TOUCH_PIN_SDA       48
#define BOARD_TOUCH_PIN_SCL       47
#define BOARD_TOUCH_PIN_RST       (-1)
#define BOARD_TOUCH_PIN_INT       (-1)
/* Resolución nativa del touch (vertical) */
#define BOARD_TOUCH_X_MAX         240
#define BOARD_TOUCH_Y_MAX         320
/*
 * Debe coincidir con la rotación del LCD. La librería aplica primero el espejo (en ejes nativos)
 * y después el swap, así que MIRROR_X invierte el eje Y de LVGL y MIRROR_Y invierte el X.
 * Verificado en hardware: con MIRROR_X = 0 el scroll vertical salía invertido, y con
 * MIRROR_Y = 1 el horizontal (los toques en botones lado a lado caían en el de enfrente).
 */
#define BOARD_TOUCH_SWAP_XY       1
#define BOARD_TOUCH_MIRROR_X      1
#define BOARD_TOUCH_MIRROR_Y      0
