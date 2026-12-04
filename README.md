# Focus_ESP

Dispositivo de escritorio para gestionar tareas, recordatorios y enfoque (pomodoro opcional por tarea), sincronizado con Notion.

- **Hardware:** Waveshare ESP32-S3-Touch-LCD-2 (pantalla táctil de 2", 320×240).
- **Firmware** (`pomodoro-firmware/`): ESP-IDF 5.3 + LVGL 9.2, interfaz estilo iOS escrita a mano (Inter + iconos Lucide).
- **Backend** (`server-api/`): FastAPI que conecta el dispositivo con una base de datos de Notion (REST + WebSocket).

## Uso rápido

```bash
# Firmware
cd pomodoro-firmware
cp secrets.sdkconfig.example secrets.sdkconfig   # WiFi y token del dispositivo
idf.py build
idf.py -p /dev/ttyACM0 flash monitor

# Backend
cd server-api
python -m venv venv && source venv/bin/activate
pip install -r requirements.txt
uvicorn app.main:app --host 0.0.0.0 --port 8000
```

El backend necesita un `.env` con `NOTION_TOKEN`, `NOTION_DB_ID` y, para que el dispositivo pueda escribir en Notion, `DEVICE_TOKEN`.

## Documentación

- `CONTEXTO.md`: visión del producto, estilo visual, decisiones y fases.
- `CLAUDE.md`: estructura del código y convenciones.
- `docs/incidencias/`: incidentes de producción.
- `example_nginx.conf`: proxy inverso de producción.
