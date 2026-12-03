# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

Focus_ESP is a desk device for task management, reminders and focus (optional pomodoro per task), built on the Waveshare ESP32-S3-Touch-LCD-2 and synced with Notion. **Read `CONTEXTO.md` first**: it holds the product vision, visual language, decisions and phase plan.

- `pomodoro-firmware/` — ESP-IDF 5.3 (C) firmware, LVGL 9.2, hand-written UI (no EEZ Studio)
- `server-api/` — FastAPI backend bridging the device and Notion (REST + WebSocket). **Mirror**: the source of truth is `~/Documentos/Pomodoro_ESP/server-api` (repo `JCardenas05/Pomodoro_ESP`, pushed to `main`; that checkout usually sits on a feature branch, so commit backend changes on `main` via a worktree). Copy changes here with rsync (excluding `.env`, `venv`).
- `docs/incidencias/` — write-ups of production incidents

## Firmware (`pomodoro-firmware/`)

Single board: Waveshare ESP32-S3-Touch-LCD-2 (ST7789 320×240 landscape, CST816D touch, 16 MB flash, 8 MB PSRAM). Target `esp32s3` comes from `sdkconfig.defaults`.

```bash
get_idf                     # alias: loads ESP-IDF 5.3.1 with the py3.12 env
cd pomodoro-firmware
idf.py build
idf.py -p /dev/ttyACM0 flash monitor
idf.py menuconfig           # "Focus device": WiFi, server host, timezone
```

- WiFi credentials and `CONFIG_FOCUS_API_TOKEN` (= backend `DEVICE_TOKEN`; empty = read-only, changes stay queued) live in `secrets.sdkconfig` (gitignored, see `secrets.sdkconfig.example`), merged into the defaults by the top-level `CMakeLists.txt`. Defaults only apply when `sdkconfig` is generated: after editing secrets, delete `sdkconfig` or use menuconfig.
- Persistent config goes in `sdkconfig.defaults`; `sdkconfig` itself is gitignored.
- Pins, resolution, orientation and touch flags: `main/board/board_s3_touch_lcd_2.h` (verified on hardware). Use `BOARD_*` macros, never raw GPIOs.
- LVGL is pinned to `~9.2.0` (9.3 renames APIs such as `LV_LABEL_LONG_DOT`, `lv_anim_set_playback_*`).
- `get_idf` is an interactive alias; in a non-interactive shell run `export IDF_PATH=$HOME/esp/v5.3.1/esp-idf IDF_PYTHON_ENV_PATH=$HOME/.espressif/python_env/idf5.3_py3.12_env && . $IDF_PATH/export.sh`.

### Architecture

- `main/main.c` — app entry. Owns `ui_event_queue` (`ui_message_t`, see `ui_events.h`) and `lvgl_task`, **the only task allowed to call LVGL**. Inits NVS and the task store before the UI, then WiFi, SNTP and a `websocket_task` that reconnects in a loop. Network callbacks write into the store (or a mutex-guarded snapshot for errors) and post an event; `lvgl_task` drains the queue and calls into `gui/`.
- `main/store/` — task model, independent of LVGL. `task_store.c|h`: `task_t`, mutex-guarded list of up to `STORE_MAX_TASKS` pending tasks sorted by urgency, NVS cache (namespace `focus`, key `tasks`; **bump `CACHE_VERSION` when `task_t` changes**), an outbox of local changes (`task_store_complete`, `task_store_add_pomodoro`) persisted in NVS and re-applied over every server list until phase 6 syncs them to Notion, change callback → `UI_EVENT_TASKS_UPDATED` (value = `task_source_t`), date helpers (`task_today`, `task_due_state`). `task_json.c`: parses the backend's short-key JSON (`id`, `tsk`, `sts`, `pri`, `est`, `cmp`, `dl`, `cat`, `rem`, `pom`); every field may be `null`; ISO dates with an offset are converted to local time (TZ is set first thing in `app_main`). The UI only reads copies (`task_store_get_pending`). `reminders.c|h`: reminder engine (no LVGL, call only from `lvgl_task`): one entry per pending task with a time or a snooze, state WAITING/RINGING/ATTENDED persisted in NVS key `remind` (bump `REMIND_VERSION` when `rem_entry_t` changes); `reminders_poll()` returns the reminder to show, deferring non-high-priority ones during focus.
- `main/gui/theme.c|h` — design system: iOS-dark color tokens (`TH_COLOR_*`), fonts (`TH_FONT_*`), Lucide icon glyphs (`TH_ICON_*`, UTF-8 strings), metrics (`TH_PAD_*`, `TH_ROW_HEIGHT`…), animation durations, categories (`theme_category()` → name, icon, color; same order as backend `CategoryNum`), shared styles, `th_make_pressable()` and animation helpers. Screens and components must use these tokens, not literal colors, fonts or sizes.
- `main/gui/fonts/` — generated Inter (OFL) and Lucide (ISC/MIT) LVGL fonts. **Don't edit the `.c` files**: change and rerun `tools/fonts/gen_fonts.sh` (downloads sources to the gitignored `tools/fonts/.cache`, needs node + python3). Text fonts cover ASCII, Latin-1 and – — ‘ ’ “ ” • … €; `TH_FONT_TIMER` only has tabular 0-9 and ":". Adding an icon = add its codepoint to `ICONS` in the script, regenerate, add a `TH_ICON_*` macro.
- `main/gui/components/` — reusable widgets declared in `components.h`: card/section header, grouped list rows (`ui_row_enable_swipe()` adds swipe-left-to-act with a colored background and collapse), nav header with back button (`ui_nav_header_create`), category chip, progress ring, primary/secondary button, animated check, action sheet (`ui_sheet_show`), toast and notification banner with Hecha/Posponer actions (body tap = open, swipe up or 45 s = dismissed) (`ui_banner_init()` once, banners live on `lv_layer_top()`). Each returns its root `lv_obj_t`; callers add their own events.
- `main/gui/nav.c|h` — screen stack (`nav_push`/`nav_back`, slide animations). Every non-root screen calls `nav_register()`, which makes swipe-right go back. Screens are created once at boot and refreshed, never deleted.
- `main/gui/screens/` — Hoy (`scr_today.c`, root), Tareas, Detalle, Enfoque, plus `common.c` (date formatting, `screens_complete_task()` with the animated check). API in `screens.h`. The focus session (task id + `Pomodoro/` FSM) lives in `scr_focus.c`; `scr_focus_task_id()` is non-NULL while one runs.
- `main/gui/reminder_ui.c` — polls the reminder engine every 5 s from the gui tick (only when no banner or sheet is open), shows the notification banner and the "Posponer" sheet (`ui_sheet_show`).
- `main/gui/power.c|h` — screen power (only `lvgl_task`): dims/turns off the backlight after the `settings` idle times (`lv_display_get_inactive_time`; during focus it only dims), swallows the touch that wakes a dark screen (touch filter in `LVGL_Driver`), `power_wake()` for reminders and interval ends, face-down via the IMU pauses focus + turns off (resumes on face-up), reads the battery every 30 s → `scr_today_set_battery`.
- `main/store/settings.c|h` — device settings (brightness, dim/off seconds, pomodoro minutes, flip-to-pause) in NVS key `settings` (bump `SETTINGS_VERSION` when `settings_t` changes). Edited from `scr_settings.c` (opened by tapping the status icons on Hoy); pomodoro durations go through `pomodoro_set_config` (next interval).
- `main/system/weather.c|h` — own task fetching Open-Meteo (`current=temperature_2m,weather_code`) every 15 min over plain **HTTP** on purpose (a second TLS session next to the WSS would starve internal RAM); coordinates from `CONFIG_FOCUS_WEATHER_LAT/LON` in `secrets.sdkconfig` (empty = disabled); posts `UI_EVENT_WEATHER`, UI reads `weather_get()` (stale after 2 h).
- `main/system/` — `battery.c` (ADC1 ch4/GPIO5, divider ×3, LiPo curve; < 2.5 V = no battery) and `imu.c` (QMI8658 accelerometer on the touch I2C bus, `LVGL_get_i2c_bus()`; screen axis = +Z, verified: face up +1 g, standing Y +1 g).
- `main/gui/gui.c|h` — glue for `main.c`: creates the screens, `gui_start()` after the first frame (starts `power`), a 1 s tick (clock, focus timer), and fans out `gui_tasks_changed()` / `gui_pomodoro_interval_end()` to every screen. Network banners are suppressed during a focus session.
- `main/LVGL_Driver/` — LVGL 9 display (two 40-line internal DMA buffers, RGB565 byte swap in flush), touch indev, and `lv_mem_psram.c`: LVGL's allocator (`CONFIG_LV_USE_CUSTOM_MALLOC`) that puts all LVGL objects in PSRAM. Don't switch back to `CLIB_MALLOC`: ESP-IDF's malloc keeps blocks < 16 KB in internal RAM and the UI starves WiFi/TLS.
- `main/LCD_Driver/` — SPI bus, ST7789 panel, LEDC backlight (`BK_Light`).
- `main/Pomodoro/pomotask.c|h` — pomodoro FSM (STOPPED/FOCUS/SHORT_BREAK/LONG_BREAK/PAUSED); posts `UI_EVENT_INTERVAL_END`; `pomodoro_get_time_str`/`pomodoro_get_progress` for the UI.
- `components/` — `Wifi_Connect` (blocking STA connect), `WebSocketClient` (transport only: reassembles chunked text messages and hands the full `'\0'`-terminated text to `message_callback`, which runs on the client's internal task with an 8 KB stack; returns when the server closes or after `timeout_sec` without data), `HTTPClient` and `ADC_Lib` (legacy, not built into main currently).
- `managed_components/` — fetched by `idf.py` from `main/idf_component.yml`; don't edit.

- Sync: `sync_task` in `main.c` sends the store's outbox one entry at a time over the WebSocket (`{"t":"upd","id","rev","done","cmp","rem"}`, absolute values) and waits for `{"t":"ack",...}`; acks reach it through `s_ack_queue` from `on_ws_message` (`{` = ack, `[` = task list). `ok` or `err` `not_found`/`invalid` drop the entry; other errors retry after 30 s. `CONFIG_FOCUS_SERVER_HOST` may be a full `ws://host:port` to test against a local backend.

When changing the backend `/tasks` or WebSocket payload, update `main/store/task_json.c` and `task_t` in `task_store.h` (and bump the cache version); `HTTPClient` if used — field sizes are sized for the device.

## Backend (`server-api/`)

FastAPI app bridging the device and Notion.

```bash
cd server-api
python -m venv venv && source venv/bin/activate
pip install -r requirements.txt
uvicorn app.main:app --host 0.0.0.0 --port 8000 --reload
```

Requires a `.env` with `NOTION_TOKEN`, `NOTION_DB_ID` and (for writes) `DEVICE_TOKEN` (loaded via `app/core/config.py`'s `Config`). **Never commit `.env`** — it holds a live Notion integration token. Tests: `pip install pytest httpx && python -m pytest tests -q` (Notion is faked, the real database is never touched). Postman collection in `postman/`.

### Architecture

- `app/main.py` — FastAPI app, mounts `app/api/routes.py`'s router.
- `app/api/routes.py` — all HTTP/WebSocket endpoints:
  - `GET /tasks` — triggers a Notion refresh and broadcasts updated tasks to connected WebSocket clients
  - `WS /ws` — pushes the pending task list on connect (loading Notion first after a restart, even if empty); with `Authorization: Bearer <DEVICE_TOKEN>` accepts `{"t":"upd",...}` changes and replies `{"t":"ack",...}`, then broadcasts the new list
  - `PATCH /tasks/{id}` — same change over HTTP (`done`, `cmp`, `rem`), requires the token
  - `GET /conections` — lists active WebSocket client IDs
  - `POST /notion-webhook` — Notion webhook receiver; refreshes and broadcasts pending tasks on change
  - `GET /summary-tasks` — returns the aggregated `ResumeTasks` summary (counts, top categories) consumed by the firmware dashboard
- `app/services/notion.py` — `Notion` class: queries the Notion database (`Property` enum maps Notion field names like "Tarea", "Estado", "Categoría"), exposes `get_tasks_api()`, `pending_tasks()`, `update_task()` (PATCHes the page and updates the cache from Notion's response instead of re-querying), `get_task(limit, sort)` and `summary()` (aggregates counts/top categories via `Counter`).
- `app/core/ws_manager.py` — `ConnectionManager`: tracks active WebSocket clients and broadcasts JSON payloads.
- `app/core/config.py` — `Config` loads `NOTION_TOKEN`/`NOTION_DB_ID` from environment.
- `app/models/tasks.py` — Pydantic models, including `ResumeTasks` (the `/summary-tasks` response shape — keep in sync with the firmware's `api_task_summary_t` in `components/HTTPClient/include/`).
- `app/tools/encoding.py` — status/priority/category name → number mapping (same order as the firmware's `theme_category()`).

When changing the `/tasks` or `/summary-tasks` response shape, also update the matching C structs in `pomodoro-firmware/components/HTTPClient/include/` so the firmware keeps parsing correctly (the field sizes there, e.g. `uint8_t` counts and fixed `top[3]`, are sized for the embedded target — don't widen them casually).

## Deployment

`example_nginx.conf` shows the production reverse-proxy setup (TLS via Cloudflare Origin certs, `/api` proxied to the local `uvicorn` instance on `127.0.0.1:8000` with WebSocket upgrade support, `rewrite ^/api/(.*)$ /$1 break` to strip the `/api` prefix before proxying).
