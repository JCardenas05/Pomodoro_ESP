#include "weather.h"
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_http_client.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "cJSON.h"
#include "ui_events.h"

static const char *TAG = "WEATHER";

#define WEATHER_EVERY_MS    (15 * 60 * 1000)
#define WEATHER_RETRY_MS    (60 * 1000)
#define WEATHER_STALE_US    (2LL * 3600 * 1000000)
#define RESPONSE_MAX        1024

static char s_url[192];
static volatile int s_temp_x10;
static volatile int s_code;
static volatile int64_t s_updated_us;        // 0 = sin lectura

bool weather_get(float *temp_c, int *wmo_code)
{
    int64_t at = s_updated_us;
    if (at == 0 || esp_timer_get_time() - at > WEATHER_STALE_US) return false;
    if (temp_c) *temp_c = s_temp_x10 / 10.0f;
    if (wmo_code) *wmo_code = s_code;
    return true;
}

/* Petición en texto plano (HTTP): evita una segunda sesión TLS junto al WebSocket, que dejaría
 * sin RAM interna; solo viajan las coordenadas y la temperatura. */
static bool fetch(void)
{
    static char body[RESPONSE_MAX];
    esp_http_client_config_t cfg = { .url = s_url, .timeout_ms = 10000 };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) return false;

    bool ok = false;
    if (esp_http_client_open(client, 0) == ESP_OK) {
        esp_http_client_fetch_headers(client);
        int status = esp_http_client_get_status_code(client);
        int len = 0, n;
        while (len < RESPONSE_MAX - 1 && (n = esp_http_client_read(client, body + len, RESPONSE_MAX - 1 - len)) > 0) {
            len += n;
        }
        body[len] = '\0';
        if (status == 200) {
            cJSON *root = cJSON_Parse(body);
            cJSON *cur = cJSON_GetObjectItem(root, "current");
            cJSON *t = cJSON_GetObjectItem(cur, "temperature_2m");
            cJSON *c = cJSON_GetObjectItem(cur, "weather_code");
            if (cJSON_IsNumber(t)) {
                s_temp_x10 = (int)(t->valuedouble * 10 + (t->valuedouble >= 0 ? 0.5 : -0.5));
                s_code = cJSON_IsNumber(c) ? c->valueint : -1;
                s_updated_us = esp_timer_get_time();
                ok = true;
                ESP_LOGI(TAG, "%.1f °C (código %d)", s_temp_x10 / 10.0, s_code);
            }
            cJSON_Delete(root);
        } else {
            ESP_LOGW(TAG, "HTTP %d", status);
        }
    } else {
        ESP_LOGW(TAG, "Sin conexión con Open-Meteo");
    }
    esp_http_client_cleanup(client);
    return ok;
}

static void weather_task(void *arg)
{
    vTaskDelay(pdMS_TO_TICKS(3000));         // deja pasar primero al WebSocket
    while (1) {
        bool ok = fetch();
        if (ok) {
            ui_message_t msg = { .type = UI_EVENT_WEATHER };
            xQueueSend(ui_event_queue, &msg, pdMS_TO_TICKS(100));
        }
        vTaskDelay(pdMS_TO_TICKS(ok ? WEATHER_EVERY_MS : WEATHER_RETRY_MS));
    }
}

void weather_start(const char *lat, const char *lon)
{
    if (!lat[0] || !lon[0]) {
        ESP_LOGI(TAG, "Sin coordenadas: no se consulta la temperatura");
        return;
    }
    snprintf(s_url, sizeof(s_url),
             "http://api.open-meteo.com/v1/forecast?latitude=%s&longitude=%s"
             "&current=temperature_2m,weather_code", lat, lon);
    xTaskCreate(weather_task, "weather", 4096, NULL, 3, NULL);
}
