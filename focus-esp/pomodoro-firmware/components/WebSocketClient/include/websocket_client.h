#ifndef WEBSOCKET_CLIENT_H
#define WEBSOCKET_CLIENT_H
/*
 * Cliente WebSocket de Focus_ESP: solo transporte. Entrega cada mensaje de texto completo
 * (reensamblado si llegó en trozos y terminado en '\0'); el parseo lo hace quien lo recibe
 * (main/store/task_store.c).
 */
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

#define WS_MAX_MESSAGE_BYTES (16 * 1024)   // mensajes más grandes se descartan

typedef void (*ws_message_cb_t)(const char *text, size_t len);
typedef void (*ws_net_error_cb_t)(const char *message, bool is_error);

typedef struct {
    char base_url[64];                 // p. ej. "wss://servidor"
    char endpoint[30];                 // p. ej. "/ws"
    char auth_token[64];               // si no está vacío: cabecera "Authorization: Bearer …"
    int timeout_sec;                   // sin datos (ni ping) durante este tiempo: se cierra
    ws_message_cb_t message_callback;  // llamado desde la tarea interna del cliente (pila 8 KB)
    ws_net_error_cb_t ws_error_callback;
} ws_client_config_t;

/* Conecta y bloquea hasta que la conexión termina (cierre del servidor o timeout sin datos).
 * Mientras tanto el cliente se reconecta solo ante cortes de red. Para mantener la
 * sincronización, llamarla en bucle. */
void websocket_app_start(const ws_client_config_t *config);

/* Envía un mensaje de texto si hay conexión (seguro desde cualquier tarea). */
esp_err_t websocket_send_text(const char *text, size_t len, int timeout_ms);

/* Hay una conexión abierta con el servidor. */
bool websocket_is_connected(void);

#endif
