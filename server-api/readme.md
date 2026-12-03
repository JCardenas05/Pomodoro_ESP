# server-api

Backend FastAPI que conecta el dispositivo (Focus_ESP) con la base de tareas de Notion.

```bash
python -m venv venv && source venv/bin/activate
pip install -r requirements.txt
uvicorn app.main:app --host 0.0.0.0 --port 8000 --reload
```

## Configuración (`.env`, fuera de git)

| Variable | Para qué |
|---|---|
| `NOTION_TOKEN` | Token de la integración de Notion |
| `NOTION_DB_ID` | Id de la base de tareas |
| `DEVICE_TOKEN` | Secreto compartido con el dispositivo para **escribir** en Notion. Sin él la API solo lee. Generar con `python -c "import secrets; print(secrets.token_urlsafe(32))"` y poner el mismo valor en `CONFIG_FOCUS_API_TOKEN` del firmware (`secrets.sdkconfig`). |

## Base de Notion

Propiedades que lee: `Tarea`, `Estado` (status; "Completada" = hecha), `Prioridad`, `Pomodoros Estimados`,
`Pomodoros Completados`, `Fecha Límite`, `Categoría`. Opcionales: `Recordatorio` (fecha con hora) y
`Usa Pomodoro` (checkbox). Si `Recordatorio` no existe, posponer desde el dispositivo se rechaza.

## API

| | |
|---|---|
| `WS /ws` | Al conectar envía las tareas pendientes (aunque la lista esté vacía) y luego cada cambio. Con la cabecera `Authorization: Bearer <DEVICE_TOKEN>` acepta cambios: `{"t":"upd","id":"…","rev":1,"done":true,"cmp":2,"rem":"2026-12-03T20:40:00Z"}` → `{"t":"ack","id":"…","rev":1,"ok":true}` (o `"ok":false,"err":"not_found"\|"invalid"\|"unauthorized"\|"notion"`). |
| `PATCH /tasks/{id}` | Lo mismo por HTTP (`done`, `cmp` absoluto 0-255, `rem` ISO 8601 o `null`). Requiere el token. |
| `GET /tasks` | Relee Notion y difunde si cambió. |
| `POST /notion-webhook` | Igual que `GET /tasks`, para el webhook de Notion. |
| `GET /summary-tasks` | Resumen (conteos y categorías principales). |
| `GET /conections` | Clientes WebSocket conectados. |

Cada tarea enviada al dispositivo: `id`, `tsk` (título), `sts`, `pri`, `est`, `cmp`, `dl` (fecha límite ISO 8601),
`cat`, `rem` (recordatorio ISO 8601 o `null`), `pom` (1 = usa pomodoro).

## Pruebas

```bash
pip install pytest httpx
python -m pytest tests -q        # Notion simulado: no toca la base real
```

La colección de Postman está en `postman/` (el token va en la variable `deviceToken` del entorno, sin guardarlo en git).
