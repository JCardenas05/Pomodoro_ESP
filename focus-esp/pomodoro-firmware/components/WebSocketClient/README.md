# WebSocketClient

Transporte WebSocket de Focus_ESP: conecta a `base_url + endpoint` (TLS con el bundle de
certificados de ESP-IDF), reensambla cada mensaje de texto aunque llegue en trozos y lo entrega
completo, terminado en `'\0'`, a `message_callback`. No interpreta el contenido: el parseo de
las tareas está en `main/store/task_json.c`.

```c
static void on_message(const char *text, size_t len)
{
    task_store_set_from_json(text, len);
}

static ws_client_config_t cfg = {
    .base_url = "wss://servidor",
    .endpoint = "/ws",
    .timeout_sec = 120,              // sin datos ni pings: se cierra
    .message_callback = on_message,
    .ws_error_callback = on_error,
};

for (;;) {
    websocket_app_start(&cfg);       // bloquea mientras la conexión sigue viva
    vTaskDelay(pdMS_TO_TICKS(5000));
}
```

Ante cortes de red el propio `esp_websocket_client` reconecta cada 10 s; `websocket_app_start`
solo vuelve cuando el servidor cierra la conexión o pasan `timeout_sec` sin recibir nada.
