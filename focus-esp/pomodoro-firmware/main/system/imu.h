#pragma once
/*
 * IMU QMI8658 de la placa (solo el acelerómetro), en el bus I2C del touch.
 * Llamar desde una sola tarea (la UI lo consulta en un lv_timer).
 */
#include <stdbool.h>
#include "esp_err.h"
#include "driver/i2c_master.h"

esp_err_t imu_init(i2c_master_bus_handle_t bus);

/* Aceleración en g (±2 g). false si el IMU no respondió. */
bool imu_read_accel(float *x, float *y, float *z);

/* Pantalla boca abajo, con histéresis y ~1 s de confirmación. Llamar periódicamente
 * (cada ~200 ms); devuelve el estado confirmado. */
bool imu_poll_face_down(void);
