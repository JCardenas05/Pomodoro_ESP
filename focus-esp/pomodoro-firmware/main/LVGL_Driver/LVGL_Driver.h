#pragma once
#include "lvgl.h"

/* Crea el display LVGL 9 sobre el panel (llamar después de LCD_Init) y registra el touch.
 * Todo el uso de LVGL debe ocurrir en la misma tarea que llama a lv_timer_handler(). */
lv_display_t *LVGL_Init(void);

/* Bus I2C del touch, compartido con el IMU (válido después de LVGL_Init). */
#include "driver/i2c_master.h"
i2c_master_bus_handle_t LVGL_get_i2c_bus(void);

/* Filtro de toques: se llama en cada lectura con el estado del dedo; si devuelve true el toque
 * no llega a LVGL (p. ej. el que despierta la pantalla). Se ejecuta en lvgl_task. */
typedef bool (*lvgl_touch_filter_t)(bool pressed);
void LVGL_set_touch_filter(lvgl_touch_filter_t filter);
