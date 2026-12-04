#include "imu.h"
#include <math.h>
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "IMU";

#define QMI_ADDR_PRIMARY   0x6B
#define QMI_ADDR_ALT       0x6A
#define QMI_WHO_AM_I       0x00
#define QMI_WHO_AM_I_VAL   0x05
#define QMI_CTRL1          0x02    // bit 6: auto-incremento de dirección
#define QMI_CTRL2          0x03    // acelerómetro: escala [6:4], ODR [3:0]
#define QMI_CTRL7          0x08    // bit 0: acelerómetro activo
#define QMI_AX_L           0x35
#define LSB_PER_G          16384.0f   // ±2 g

/* Eje perpendicular a la pantalla y su signo cuando la pantalla mira hacia arriba
 * (verificado en hardware: boca arriba z = +0,98 g, boca abajo -1,02 g, de pie y = +1,04 g). */
#define SCREEN_AXIS_SIGN   (+1.0f)
#define FACE_DOWN_G        (-0.75f)   // eje de la pantalla por debajo de esto: boca abajo
#define FACE_UP_G          (-0.40f)   // por encima: ya no (histéresis)
#define CONFIRM_US         (1000 * 1000)

static i2c_master_dev_handle_t s_dev;
static bool s_face_down;
static bool s_candidate;
static int64_t s_candidate_since;

static esp_err_t write_reg(uint8_t reg, uint8_t value)
{
    uint8_t buf[2] = { reg, value };
    return i2c_master_transmit(s_dev, buf, sizeof(buf), 50);
}

static esp_err_t read_regs(uint8_t reg, uint8_t *out, size_t len)
{
    return i2c_master_transmit_receive(s_dev, &reg, 1, out, len, 50);
}

static bool probe(i2c_master_bus_handle_t bus, uint8_t addr)
{
    if (i2c_master_probe(bus, addr, 50) != ESP_OK) return false;
    const i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = addr,
        .scl_speed_hz = 400000,
    };
    if (i2c_master_bus_add_device(bus, &cfg, &s_dev) != ESP_OK) return false;
    uint8_t who = 0;
    if (read_regs(QMI_WHO_AM_I, &who, 1) == ESP_OK && who == QMI_WHO_AM_I_VAL) return true;
    ESP_LOGW(TAG, "0x%02X respondió WHO_AM_I=0x%02X", addr, who);
    i2c_master_bus_rm_device(s_dev);
    s_dev = NULL;
    return false;
}

esp_err_t imu_init(i2c_master_bus_handle_t bus)
{
    if (!bus) return ESP_ERR_INVALID_ARG;
    if (!probe(bus, QMI_ADDR_PRIMARY) && !probe(bus, QMI_ADDR_ALT)) {
        ESP_LOGW(TAG, "QMI8658 no encontrado");
        return ESP_ERR_NOT_FOUND;
    }
    esp_err_t err = write_reg(QMI_CTRL1, 0x40);                // auto-incremento
    if (err == ESP_OK) err = write_reg(QMI_CTRL2, 0x06);       // ±2 g, ~125 Hz
    if (err == ESP_OK) err = write_reg(QMI_CTRL7, 0x01);       // solo acelerómetro
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "No se pudo configurar: %s", esp_err_to_name(err));
        return err;
    }
    ESP_LOGI(TAG, "QMI8658 listo");
    return ESP_OK;
}

bool imu_read_accel(float *x, float *y, float *z)
{
    if (!s_dev) return false;
    uint8_t d[6];
    if (read_regs(QMI_AX_L, d, sizeof(d)) != ESP_OK) return false;
    *x = (int16_t)(d[0] | d[1] << 8) / LSB_PER_G;
    *y = (int16_t)(d[2] | d[3] << 8) / LSB_PER_G;
    *z = (int16_t)(d[4] | d[5] << 8) / LSB_PER_G;
    return true;
}

bool imu_poll_face_down(void)
{
    float x, y, z;
    if (!imu_read_accel(&x, &y, &z)) return s_face_down;
    float screen = z * SCREEN_AXIS_SIGN;
    bool raw = s_face_down ? screen < FACE_UP_G : screen < FACE_DOWN_G;

    int64_t now = esp_timer_get_time();
    if (raw != s_candidate) {
        s_candidate = raw;
        s_candidate_since = now;
    } else if (raw != s_face_down && now - s_candidate_since >= CONFIRM_US) {
        s_face_down = raw;
        ESP_LOGI(TAG, "Pantalla %s (x %.2f, y %.2f, z %.2f g)", raw ? "boca abajo" : "boca arriba", x, y, z);
    }
    return s_face_down;
}
