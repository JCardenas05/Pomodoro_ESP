#include "LVGL_Driver.h"
#include "ST7789.h"
#include "board.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "driver/i2c_master.h"
#include "esp_lcd_touch_cst816s.h"

static const char *TAG = "LVGL";

/* Búferes parciales en RAM interna con DMA: el SPI los envía sin copias intermedias.
 * 40 líneas x 320 px x 2 B = 25 KB cada uno, doble búfer -> se dibuja mientras se envía. */
#define LVGL_BUF_LINES 40
#define LVGL_BUF_BYTES (BOARD_LCD_H_RES * LVGL_BUF_LINES * sizeof(uint16_t))

static esp_lcd_touch_handle_t s_touch;
static lv_point_t s_last_point;
static i2c_master_bus_handle_t s_i2c_bus;
static lvgl_touch_filter_t s_touch_filter;

i2c_master_bus_handle_t LVGL_get_i2c_bus(void)
{
    return s_i2c_bus;
}

void LVGL_set_touch_filter(lvgl_touch_filter_t filter)
{
    s_touch_filter = filter;
}

static uint32_t tick_get_cb(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static bool flush_ready_cb(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *edata, void *user_ctx)
{
    lv_display_flush_ready((lv_display_t *)user_ctx);
    return false;
}

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
    // El ST7789 espera RGB565 big-endian
    lv_draw_sw_rgb565_swap(px_map, lv_area_get_size(area));
    esp_lcd_panel_draw_bitmap(panel_handle,
                              area->x1 + BOARD_LCD_OFFSET_X, area->y1 + BOARD_LCD_OFFSET_Y,
                              area->x2 + 1 + BOARD_LCD_OFFSET_X, area->y2 + 1 + BOARD_LCD_OFFSET_Y,
                              px_map);
}

static void touch_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    esp_lcd_touch_point_data_t point = {0};
    uint8_t count = 0;

    esp_lcd_touch_read_data(s_touch);
    if (esp_lcd_touch_get_data(s_touch, &point, &count, 1) == ESP_OK && count > 0) {
        s_last_point.x = point.x;
        s_last_point.y = point.y;
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
    if (s_touch_filter && s_touch_filter(data->state == LV_INDEV_STATE_PRESSED)) {
        data->state = LV_INDEV_STATE_RELEASED;
    }
    data->point = s_last_point;
}

static void touch_init(void)
{
    const i2c_master_bus_config_t bus_config = {
        .i2c_port = BOARD_TOUCH_I2C_NUM,
        .sda_io_num = BOARD_TOUCH_PIN_SDA,
        .scl_io_num = BOARD_TOUCH_PIN_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    i2c_master_bus_handle_t i2c_bus = NULL;
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &i2c_bus));
    s_i2c_bus = i2c_bus;

    esp_lcd_panel_io_handle_t tp_io = NULL;
    esp_lcd_panel_io_i2c_config_t tp_io_config = ESP_LCD_TOUCH_IO_I2C_CST816S_CONFIG();
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_i2c(i2c_bus, &tp_io_config, &tp_io));

    const esp_lcd_touch_config_t tp_cfg = {
        .x_max = BOARD_TOUCH_X_MAX,
        .y_max = BOARD_TOUCH_Y_MAX,
        .rst_gpio_num = BOARD_TOUCH_PIN_RST,
        .int_gpio_num = BOARD_TOUCH_PIN_INT,
        .flags = {
            .swap_xy = BOARD_TOUCH_SWAP_XY,
            .mirror_x = BOARD_TOUCH_MIRROR_X,
            .mirror_y = BOARD_TOUCH_MIRROR_Y,
        },
    };
    ESP_LOGI(TAG, "Touch CST816");
    ESP_ERROR_CHECK(esp_lcd_touch_new_i2c_cst816s(tp_io, &tp_cfg, &s_touch));

    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, touch_read_cb);
}

lv_display_t *LVGL_Init(void)
{
    ESP_LOGI(TAG, "LVGL %d.%d.%d", LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR, LVGL_VERSION_PATCH);
    lv_init();
    lv_tick_set_cb(tick_get_cb);

    lv_display_t *disp = lv_display_create(BOARD_LCD_H_RES, BOARD_LCD_V_RES);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);

    void *buf1 = heap_caps_malloc(LVGL_BUF_BYTES, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    void *buf2 = heap_caps_malloc(LVGL_BUF_BYTES, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    assert(buf1 && buf2);
    lv_display_set_buffers(disp, buf1, buf2, LVGL_BUF_BYTES, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(disp, flush_cb);

    const esp_lcd_panel_io_callbacks_t cbs = {
        .on_color_trans_done = flush_ready_cb,
    };
    ESP_ERROR_CHECK(esp_lcd_panel_io_register_event_callbacks(panel_io_handle, &cbs, disp));

    touch_init();
    return disp;
}
