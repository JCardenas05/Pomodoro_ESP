#include "websocket_client.h"
#include "esp_websocket_client.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/timers.h"
#include "freertos/semphr.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "esp_crt_bundle.h"

static const char *TAG = "WS_CLIENT";

static TimerHandle_t s_shutdown_timer;
static SemaphoreHandle_t s_shutdown_sema;
static ws_client_config_t s_config;
static esp_websocket_client_handle_t s_client;      // solo mientras websocket_app_start corre
static SemaphoreHandle_t s_client_mutex;

/* Reensamblado: esp_websocket_client entrega los mensajes más grandes que su búfer en trozos
 * (payload_offset / payload_len), y data_ptr nunca termina en '\0'. */
static char *s_msg;
static size_t s_msg_len;

static void notify_net_error(const char *message, bool is_error)
{
    if (s_config.ws_error_callback) s_config.ws_error_callback(message, is_error);
}

static void log_error_if_nonzero(const char *message, int error_code)
{
    if (error_code != 0) ESP_LOGE(TAG, "Last error %s: 0x%x", message, error_code);
}

static void shutdown_signaler(TimerHandle_t timer)
{
    ESP_LOGW(TAG, "Sin datos durante %d s: se cierra la conexión", s_config.timeout_sec);
    xSemaphoreGive(s_shutdown_sema);
}

static void discard_message(void)
{
    free(s_msg);
    s_msg = NULL;
    s_msg_len = 0;
}

static void handle_text_chunk(const esp_websocket_event_data_t *data)
{
    size_t total = (size_t)data->payload_len;
    size_t offset = (size_t)data->payload_offset;

    if (offset == 0) {
        discard_message();
        if (total > WS_MAX_MESSAGE_BYTES) {
            ESP_LOGE(TAG, "Mensaje de %u B demasiado grande, se descarta", (unsigned)total);
            return;
        }
        s_msg = heap_caps_malloc(total + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!s_msg) {
            ESP_LOGE(TAG, "Sin memoria para un mensaje de %u B", (unsigned)total);
            return;
        }
        s_msg_len = total;
    }
    if (!s_msg || offset + data->data_len > s_msg_len) return;   // trozo de un mensaje descartado

    memcpy(s_msg + offset, data->data_ptr, data->data_len);
    if (offset + data->data_len < s_msg_len) return;              // faltan trozos

    s_msg[s_msg_len] = '\0';
    ESP_LOGI(TAG, "Mensaje de %u B", (unsigned)s_msg_len);
    ESP_LOGD(TAG, "%s", s_msg);
    if (s_config.message_callback) s_config.message_callback(s_msg, s_msg_len);
    discard_message();
}

static void websocket_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data)
{
    esp_websocket_client_handle_t client = (esp_websocket_client_handle_t)handler_args;
    esp_websocket_event_data_t *data = (esp_websocket_event_data_t *)event_data;

    switch (event_id) {
    case WEBSOCKET_EVENT_CONNECTED: {
        ESP_LOGI(TAG, "Conectado");
        static const char hello[] = "ESP32_CLIENT";              // el servidor solo lo registra
        esp_websocket_client_send_text(client, hello, sizeof(hello) - 1, pdMS_TO_TICKS(1000));
        xTimerReset(s_shutdown_timer, 0);
        break;
    }
    case WEBSOCKET_EVENT_DISCONNECTED:
    case WEBSOCKET_EVENT_ERROR:
        ESP_LOGW(TAG, "%s", event_id == WEBSOCKET_EVENT_ERROR ? "Error" : "Desconectado");
        discard_message();
        log_error_if_nonzero("HTTP status code", data->error_handle.esp_ws_handshake_status_code);
        if (data->error_handle.error_type == WEBSOCKET_ERROR_TYPE_TCP_TRANSPORT) {
            log_error_if_nonzero("reported from esp-tls", data->error_handle.esp_tls_last_esp_err);
            log_error_if_nonzero("reported from tls stack", data->error_handle.esp_tls_stack_err);
            log_error_if_nonzero("captured as transport's socket errno", data->error_handle.esp_transport_sock_errno);
            notify_net_error("Error de conexión con el servidor", true);
        }
        break;

    case WEBSOCKET_EVENT_DATA:
        xTimerReset(s_shutdown_timer, 0);                       // cualquier trama mantiene viva la conexión
        switch (data->op_code) {
        case 0x1:                                                // texto (o trozo de texto)
            handle_text_chunk(data);
            break;
        case 0x8:                                                // cierre
            if (data->data_len >= 2) {
                ESP_LOGW(TAG, "El servidor cerró la conexión (código %d)",
                         256 * (uint8_t)data->data_ptr[0] + (uint8_t)data->data_ptr[1]);
            }
            xSemaphoreGive(s_shutdown_sema);
            break;
        case 0x9:                                                // ping / pong
        case 0xA:
            break;
        default:
            ESP_LOGW(TAG, "Trama ignorada (opcode %d, %d B)", data->op_code, data->data_len);
            break;
        }
        break;

    case WEBSOCKET_EVENT_FINISH:
        ESP_LOGI(TAG, "Conexión terminada");
        notify_net_error("Se cerró la conexión con el servidor", false);
        break;
    default:
        break;
    }
}

void websocket_app_start(const ws_client_config_t *config)
{
    memcpy(&s_config, config, sizeof(s_config));
    if (s_client_mutex == NULL) s_client_mutex = xSemaphoreCreateMutex();
    if (s_shutdown_timer == NULL) {   // se reutilizan entre llamadas
        s_shutdown_timer = xTimerCreate("ws_shutdown", pdMS_TO_TICKS(s_config.timeout_sec * 1000),
                                        pdFALSE, NULL, shutdown_signaler);
        s_shutdown_sema = xSemaphoreCreateBinary();
    }
    xSemaphoreTake(s_shutdown_sema, 0);   // descarta una señal pendiente de la conexión anterior

    static char full_url[sizeof(s_config.base_url) + sizeof(s_config.endpoint)];
    snprintf(full_url, sizeof(full_url), "%s%s", s_config.base_url, s_config.endpoint);

    static char headers[sizeof(s_config.auth_token) + 32];
    headers[0] = '\0';
    if (s_config.auth_token[0]) {
        snprintf(headers, sizeof(headers), "Authorization: Bearer %s\r\n", s_config.auth_token);
    }

    esp_websocket_client_config_t websocket_cfg = {
        .uri = full_url,
        .buffer_size = 2048,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .reconnect_timeout_ms = 10000,
        .network_timeout_ms = 10000,
        .task_stack = 8192,           // los callbacks (parseo JSON, escritura en NVS) corren aquí
        .headers = headers[0] ? headers : NULL,
    };
    ESP_LOGI(TAG, "Conectando a %s", full_url);

    esp_websocket_client_handle_t client = esp_websocket_client_init(&websocket_cfg);
    esp_websocket_register_events(client, WEBSOCKET_EVENT_ANY, websocket_event_handler, (void *)client);
    esp_websocket_client_start(client);
    xSemaphoreTake(s_client_mutex, portMAX_DELAY);
    s_client = client;
    xSemaphoreGive(s_client_mutex);
    xTimerStart(s_shutdown_timer, portMAX_DELAY);

    xSemaphoreTake(s_shutdown_sema, portMAX_DELAY);

    xSemaphoreTake(s_client_mutex, portMAX_DELAY);
    s_client = NULL;
    xSemaphoreGive(s_client_mutex);

    xTimerStop(s_shutdown_timer, portMAX_DELAY);
    esp_websocket_client_close(client, pdMS_TO_TICKS(5000));
    esp_websocket_unregister_events(client, WEBSOCKET_EVENT_ANY, websocket_event_handler);
    esp_websocket_client_destroy(client);
    discard_message();
    ESP_LOGI(TAG, "Cliente detenido");
}

esp_err_t websocket_send_text(const char *text, size_t len, int timeout_ms)
{
    if (s_client_mutex == NULL) return ESP_ERR_INVALID_STATE;
    esp_err_t err = ESP_ERR_INVALID_STATE;
    xSemaphoreTake(s_client_mutex, portMAX_DELAY);
    if (s_client && esp_websocket_client_is_connected(s_client)) {
        int sent = esp_websocket_client_send_text(s_client, text, (int)len, pdMS_TO_TICKS(timeout_ms));
        err = sent == (int)len ? ESP_OK : ESP_FAIL;
    }
    xSemaphoreGive(s_client_mutex);
    return err;
}

bool websocket_is_connected(void)
{
    if (s_client_mutex == NULL) return false;
    xSemaphoreTake(s_client_mutex, portMAX_DELAY);
    bool connected = s_client && esp_websocket_client_is_connected(s_client);
    xSemaphoreGive(s_client_mutex);
    return connected;
}
