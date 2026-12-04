/*
 * Focus_ESP — firmware (fase 6: cambios del dispositivo sincronizados con Notion).
 *
 * Regla de hilos: solo lvgl_task toca LVGL. Las demás tareas (WiFi, WebSocket, pomodoro)
 * escriben en el store o guardan sus datos aquí y publican un ui_message_t en ui_event_queue.
 *
 * Flujo de tareas: WebSocket → task_store_set_from_json() → callback del store →
 * UI_EVENT_TASKS_UPDATED → lvgl_task → gui_tasks_changed() lee del store.
 *
 * Sincronización: los cambios hechos en el dispositivo quedan en la cola del store. sync_task
 * envía uno a la vez por el WebSocket ({"t":"upd",...}) y espera el {"t":"ack",...} del
 * servidor, que llega a on_ws_message y pasa a sync_task por s_ack_queue.
 */
#include <string.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "esp_heap_caps.h"
#include "nvs_flash.h"
#include "cJSON.h"

#include "ST7789.h"
#include "LVGL_Driver.h"
#include "gui.h"
#include "theme.h"
#include "ui_events.h"
#include "task_store.h"
#include "settings.h"
#include "system/weather.h"
#include "wifi_connect.h"
#include "websocket_client.h"
#include "Pomodoro/pomotask.h"

static const char *TAG = "MAIN";

#define WS_ENDPOINT          "/ws"
#define WS_NO_DATA_TIMEOUT_S 120
#define WS_RETRY_DELAY_MS    5000
#define SYNC_ACK_TIMEOUT_MS  15000   // sin respuesta: se reenvía
#define SYNC_RETRY_MS        30000   // tras un fallo temporal (Notion caído, token rechazado)

QueueHandle_t ui_event_queue;

/* Último error de red (escrito por la tarea WebSocket, leído por lvgl_task) */
static SemaphoreHandle_t s_data_mutex;
static char s_net_error[64];

static void post_event(ui_event_type_t type, int value)
{
    ui_message_t msg = { .type = type, .data.value = value };
    if (xQueueSend(ui_event_queue, &msg, 0) != pdPASS) {
        ESP_LOGW(TAG, "Cola de UI llena, evento %d descartado", type);
    }
}

static void post_net_error(const char *message)
{
    xSemaphoreTake(s_data_mutex, portMAX_DELAY);
    strlcpy(s_net_error, message ? message : "Error de red", sizeof(s_net_error));
    xSemaphoreGive(s_data_mutex);
    post_event(UI_EVENT_NET_ERROR, 0);
}

/* ---------------- Sincronización ---------------- */

typedef struct {
    char id[TASK_ID_LEN];
    uint32_t rev;
    bool ok;
    bool permanent;            // rechazo definitivo (tarea inexistente, datos inválidos)
} sync_ack_t;

static QueueHandle_t s_ack_queue;

/* {"t":"ack","id":"…","rev":3,"ok":true} o {..., "ok":false,"err":"not_found"} */
static void handle_ack(const char *text, size_t len)
{
    if (!s_ack_queue) return;                  // sin token no se envían cambios
    cJSON *root = cJSON_ParseWithLength(text, len);
    const cJSON *t = cJSON_GetObjectItemCaseSensitive(root, "t");
    if (!cJSON_IsString(t) || strcmp(t->valuestring, "ack") != 0) {
        cJSON_Delete(root);
        return;
    }
    sync_ack_t ack = { 0 };
    const cJSON *id = cJSON_GetObjectItemCaseSensitive(root, "id");
    const cJSON *rev = cJSON_GetObjectItemCaseSensitive(root, "rev");
    const cJSON *err = cJSON_GetObjectItemCaseSensitive(root, "err");
    if (cJSON_IsString(id)) strlcpy(ack.id, id->valuestring, sizeof(ack.id));
    if (cJSON_IsNumber(rev)) ack.rev = (uint32_t)rev->valuedouble;
    ack.ok = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "ok"));
    ack.permanent = cJSON_IsString(err) && (strcmp(err->valuestring, "not_found") == 0 ||
                                            strcmp(err->valuestring, "invalid") == 0);
    if (!ack.ok) ESP_LOGW(TAG, "El servidor rechazó el cambio de %s: %s", ack.id,
                          cJSON_IsString(err) ? err->valuestring : "?");
    cJSON_Delete(root);
    xQueueSend(s_ack_queue, &ack, 0);
}

static void sync_task(void *arg)
{
    char msg[200];
    char inflight_id[TASK_ID_LEN] = "";
    uint32_t inflight_rev = 0;
    TickType_t sent_at = 0, retry_at = 0;

    while (1) {
        sync_ack_t ack;
        if (xQueueReceive(s_ack_queue, &ack, pdMS_TO_TICKS(1000)) == pdTRUE) {
            if (inflight_id[0] && strcmp(ack.id, inflight_id) == 0 && ack.rev == inflight_rev) {
                task_store_outbox_ack(ack.id, ack.rev, ack.ok || ack.permanent);
                if (!ack.ok && !ack.permanent) retry_at = xTaskGetTickCount() + pdMS_TO_TICKS(SYNC_RETRY_MS);
                inflight_id[0] = '\0';
            }
            continue;                          // puede haber más respuestas en cola
        }

        TickType_t now = xTaskGetTickCount();
        if (!websocket_is_connected()) {
            inflight_id[0] = '\0';             // se reenviará al reconectar
            continue;
        }
        if (inflight_id[0] && now - sent_at < pdMS_TO_TICKS(SYNC_ACK_TIMEOUT_MS)) continue;
        if ((int32_t)(retry_at - now) > 0) continue;

        uint32_t rev;
        char id[TASK_ID_LEN];
        if (!task_store_outbox_next(msg, sizeof(msg), id, &rev)) continue;
        if (websocket_send_text(msg, strlen(msg), 2000) == ESP_OK) {
            ESP_LOGI(TAG, "Sincronizando: %s", msg);
            strlcpy(inflight_id, id, sizeof(inflight_id));
            inflight_rev = rev;
            sent_at = now;
        }
    }
}

/* ---------------- Callbacks (otras tareas) ---------------- */

static void on_store_changed(task_source_t source)
{
    post_event(UI_EVENT_TASKS_UPDATED, source);
}

static void on_ws_message(const char *text, size_t len)
{
    while (len && (*text == ' ' || *text == '\n' || *text == '\r' || *text == '\t')) {
        text++;
        len--;
    }
    if (len && *text == '{') {                 // respuesta a un cambio enviado
        handle_ack(text, len);
        return;
    }
    if (task_store_set_from_json(text, len) == ESP_ERR_INVALID_RESPONSE) {
        post_net_error("Respuesta inválida del servidor");
    }
}

static void on_ws_error(const char *message, bool is_error)
{
    ESP_LOGW(TAG, "WebSocket: %s", message ? message : "?");
    post_net_error(message);
}

static void wifi_event_handler(uint32_t event_id)
{
    switch (event_id) {
    case WIFI_EVENT_STA_START:        post_event(UI_EVENT_WIFI, GUI_WIFI_CONNECTING);   break;
    case WIFI_EVENT_STA_CONNECTED:    post_event(UI_EVENT_WIFI, GUI_WIFI_CONNECTED);    break;
    case WIFI_EVENT_STA_DISCONNECTED: post_event(UI_EVENT_WIFI, GUI_WIFI_DISCONNECTED); break;
    default: break;
    }
}

/* ---------------- Tarea de UI ---------------- */

static void handle_ui_message(const ui_message_t *msg)
{
    switch (msg->type) {
    case UI_EVENT_WIFI:
        gui_set_wifi((gui_wifi_t)msg->data.value);
        break;
    case UI_EVENT_TASKS_UPDATED:
        gui_tasks_changed((task_source_t)msg->data.value);
        break;
    case UI_EVENT_NET_ERROR: {
        char text[sizeof(s_net_error)];
        xSemaphoreTake(s_data_mutex, portMAX_DELAY);
        strlcpy(text, s_net_error, sizeof(text));
        xSemaphoreGive(s_data_mutex);
        gui_show_banner(TH_ICON_ALERT, TH_COLOR_ORANGE, text);
        break;
    }
    case UI_EVENT_WEATHER:
        gui_weather_changed();
        break;
    case UI_EVENT_INTERVAL_END:
        gui_pomodoro_interval_end(msg->data.pomo_state);
        break;
    }
}

static void lvgl_task(void *arg)
{
    LCD_Init();
    lv_display_t *disp = LVGL_Init();
    gui_init(disp);
    lv_timer_handler();       // primer frame antes de encender la luz
    gui_start();

    ui_message_t msg;
    uint32_t wait_ms = 5;
    while (1) {
        while (xQueueReceive(ui_event_queue, &msg, pdMS_TO_TICKS(wait_ms)) == pdTRUE) {
            handle_ui_message(&msg);
            wait_ms = 0;      // vaciar la cola sin esperar
        }
        wait_ms = lv_timer_handler();
        if (wait_ms > 30) wait_ms = 30;
        if (wait_ms < 1) wait_ms = 1;
    }
}

/* ---------------- Red ---------------- */

static void websocket_task(void *arg)
{
    const ws_client_config_t *config = arg;
    while (1) {
        websocket_app_start(config);   // vuelve si el servidor cierra o no llega nada en 120 s
        ESP_LOGI(TAG, "Reconectando WebSocket en %d s", WS_RETRY_DELAY_MS / 1000);
        vTaskDelay(pdMS_TO_TICKS(WS_RETRY_DELAY_MS));
    }
}

static void start_time_sync(void)
{
    esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    ESP_ERROR_CHECK(esp_netif_sntp_init(&config));
}

static void init_nvs(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS sin espacio o de otra versión: se borra");
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
}

void app_main(void)
{
    ui_event_queue = xQueueCreate(16, sizeof(ui_message_t));
    s_data_mutex = xSemaphoreCreateMutex();

    // Zona horaria antes que nada: el store convierte fechas a hora local
    setenv("TZ", CONFIG_FOCUS_TIMEZONE, 1);
    tzset();

    // El store carga la caché antes que la UI: su evento queda en la cola para gui_init
    init_nvs();
    task_store_init(on_store_changed);
    settings_init();

    xTaskCreatePinnedToCore(lvgl_task, "lvgl", 8192, NULL, 4, NULL, 1);

    const settings_t *cfg = settings_get();
    const pomodoro_config_t pomo_config = {
        .focus_duration_sec = cfg->focus_min * 60,
        .short_break_sec = cfg->short_break_min * 60,
        .long_break_sec = cfg->long_break_min * 60,
        .cycles_before_long_break = 4,
    };
    pomodoro_init(&pomo_config, ui_event_queue);

    if (strlen(CONFIG_FOCUS_WIFI_SSID) == 0) {
        ESP_LOGE(TAG, "Sin WiFi configurado: crea pomodoro-firmware/secrets.sdkconfig (ver secrets.sdkconfig.example)");
        post_event(UI_EVENT_WIFI, GUI_WIFI_DISCONNECTED);
        return;
    }
    if (wifi_connect_sta(CONFIG_FOCUS_WIFI_SSID, CONFIG_FOCUS_WIFI_PASSWORD, wifi_event_handler) != ESP_OK) {
        ESP_LOGE(TAG, "No se pudo conectar al WiFi");
        return;
    }
    start_time_sync();
    weather_start(CONFIG_FOCUS_WEATHER_LAT, CONFIG_FOCUS_WEATHER_LON);

    static ws_client_config_t ws_config = {
        .timeout_sec = WS_NO_DATA_TIMEOUT_S,
        .message_callback = on_ws_message,
        .ws_error_callback = on_ws_error,
    };
    // "host" → wss://host; también acepta "ws://host:puerto" para probar con un servidor local
    const char *host = CONFIG_FOCUS_SERVER_HOST;
    bool has_scheme = strncmp(host, "ws://", 5) == 0 || strncmp(host, "wss://", 6) == 0;
    snprintf(ws_config.base_url, sizeof(ws_config.base_url), "%s%s", has_scheme ? "" : "wss://", host);
    snprintf(ws_config.endpoint, sizeof(ws_config.endpoint), "%s", WS_ENDPOINT);
    strlcpy(ws_config.auth_token, CONFIG_FOCUS_API_TOKEN, sizeof(ws_config.auth_token));
    xTaskCreate(websocket_task, "websocket", 4096, &ws_config, 5, NULL);

    if (strlen(CONFIG_FOCUS_API_TOKEN) > 0) {
        s_ack_queue = xQueueCreate(4, sizeof(sync_ack_t));
        xTaskCreate(sync_task, "sync", 4096, NULL, 4, NULL);
    } else {
        ESP_LOGW(TAG, "Sin CONFIG_FOCUS_API_TOKEN: los cambios del dispositivo no se envían a Notion");
    }

    ESP_LOGI(TAG, "Heap libre: interna %u B, PSRAM %u B",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}
