#pragma once
#include <stdint.h>
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "board.h"

extern esp_lcd_panel_handle_t panel_handle;
extern esp_lcd_panel_io_handle_t panel_io_handle;

void LCD_Init(void);              // SPI + panel ST7789 + retroiluminación (apagada)
void BK_Light(uint8_t percent);   // 0..100
