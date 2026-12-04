#include "ST7789.h"
#include "esp_lcd_panel_vendor.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_log.h"

static const char *TAG = "LCD";

#define LCD_CMD_BITS    8
#define LCD_PARAM_BITS  8

#define BK_LEDC_TIMER   LEDC_TIMER_0
#define BK_LEDC_MODE    LEDC_LOW_SPEED_MODE
#define BK_LEDC_CHANNEL LEDC_CHANNEL_0
#define BK_LEDC_RES     LEDC_TIMER_13_BIT
#define BK_MAX_DUTY     ((1 << 13) - 1)

esp_lcd_panel_handle_t panel_handle = NULL;
esp_lcd_panel_io_handle_t panel_io_handle = NULL;

static void bk_init(void)
{
    const ledc_timer_config_t timer = {
        .duty_resolution = BK_LEDC_RES,
        .freq_hz = 5000,
        .speed_mode = BK_LEDC_MODE,
        .timer_num = BK_LEDC_TIMER,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer));
    const ledc_channel_config_t channel = {
        .channel = BK_LEDC_CHANNEL,
        .duty = 0,
        .gpio_num = BOARD_LCD_BL_GPIO,
        .speed_mode = BK_LEDC_MODE,
        .timer_sel = BK_LEDC_TIMER,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&channel));
}

void BK_Light(uint8_t percent)
{
    if (percent > 100) percent = 100;
    uint32_t duty = (BK_MAX_DUTY * percent) / 100;
    ledc_set_duty(BK_LEDC_MODE, BK_LEDC_CHANNEL, duty);
    ledc_update_duty(BK_LEDC_MODE, BK_LEDC_CHANNEL);
}

void LCD_Init(void)
{
    ESP_LOGI(TAG, "SPI bus");
    const spi_bus_config_t buscfg = {
        .sclk_io_num = BOARD_LCD_PIN_SCLK,
        .mosi_io_num = BOARD_LCD_PIN_MOSI,
        .miso_io_num = BOARD_LCD_PIN_MISO,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = BOARD_LCD_H_RES * BOARD_LCD_V_RES * sizeof(uint16_t),
    };
    ESP_ERROR_CHECK(spi_bus_initialize(BOARD_LCD_HOST, &buscfg, SPI_DMA_CH_AUTO));

    const esp_lcd_panel_io_spi_config_t io_config = {
        .dc_gpio_num = BOARD_LCD_PIN_DC,
        .cs_gpio_num = BOARD_LCD_PIN_CS,
        .pclk_hz = BOARD_LCD_PIXEL_CLOCK_HZ,
        .lcd_cmd_bits = LCD_CMD_BITS,
        .lcd_param_bits = LCD_PARAM_BITS,
        .spi_mode = 0,
        .trans_queue_depth = 10,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)BOARD_LCD_HOST, &io_config, &panel_io_handle));

    const esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = BOARD_LCD_PIN_RST,
        .rgb_ele_order = BOARD_LCD_BGR ? LCD_RGB_ELEMENT_ORDER_BGR : LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
    };
    ESP_LOGI(TAG, "Panel ST7789 (%s)", BOARD_NAME);
    ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(panel_io_handle, &panel_config, &panel_handle));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel_handle));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel_handle));
#if BOARD_LCD_INVERT_COLOR
    ESP_ERROR_CHECK(esp_lcd_panel_invert_color(panel_handle, true));
#endif
    ESP_ERROR_CHECK(esp_lcd_panel_swap_xy(panel_handle, BOARD_LCD_SWAP_XY));
    ESP_ERROR_CHECK(esp_lcd_panel_mirror(panel_handle, BOARD_LCD_MIRROR_X, BOARD_LCD_MIRROR_Y));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel_handle, true));

    // La luz se enciende cuando LVGL ya dibujó el primer frame (evita ver basura al arrancar)
    bk_init();
}
