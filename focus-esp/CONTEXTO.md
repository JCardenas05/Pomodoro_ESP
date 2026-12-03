# Focus_ESP: contexto y visión del proyecto

> Léelo antes de trabajar aquí. Describe **qué queremos construir y por qué**.
> `CLAUDE.md` describe el código heredado tal como está hoy.

## 1. Origen

Focus_ESP es una **copia aislada** de `~/Documentos/Pomodoro_ESP`, hecha el 2026-12-03 desde la rama `feat/soporte-esp32-s3` (commit `4418c1e` más los cambios sin commit de ese momento).

- El proyecto original sigue intacto como referencia y respaldo. Aquí podemos romper cosas.
- Repositorio git nuevo, sin historia ni remoto. No sube nada al repo original.
- Se dejaron fuera `build/`, `managed_components/`, `venv/`, `backup_flash/`, los `sdkconfig.<placa>` generados y el proyecto EEZ (`pomodoro-ui-eez/`).
- `server-api/.env` sí se copió: tiene el token de Notion y está en `.gitignore`. **No subirlo nunca.**

## 2. Qué queremos

Hoy el dispositivo es un pomodoro con una lista de tareas de Notion, y la UI se ve **rústica y genérica**.
Queremos un **dispositivo de escritorio para gestionar tareas y mantener el enfoque**:

1. **Organizador que evita olvidar lo importante.** Muestra qué toca hoy, qué vence pronto y qué está atrasado.
2. **Recordatorios y notificaciones.** El dispositivo avisa a la hora indicada aunque esté en otra pantalla o en reposo.
3. **Enfoque.** Una "tarea actual" clara, con la menor fricción posible para empezar a trabajar en ella.
4. **Pomodoro opcional por tarea.** No toda tarea requiere pomodoro: hay tareas rápidas (marcar hecho), recordatorios puntuales ("llamar a X a las 3pm") y tareas de trabajo profundo (pomodoros).
5. **Interfaz sobria y elegante, estilo iOS:** colores con intención, iconos, animaciones suaves y tipografía cuidada.

## 3. Hardware objetivo

**Principal: Waveshare ESP32-S3-Touch-LCD-2**

| | |
|---|---|
| Pantalla | ST7789, 320×240 en horizontal |
| Touch | Capacitivo CST816D |
| Memoria | 16 MB flash, 8 MB PSRAM octal |
| CPU | Dual core a 240 MHz |
| Otros en placa | IMU QMI8658, ranura SD, medición de batería y conector de cámara |
| Entradas actuales | Touch, botón BOOT (GPIO0) y potenciómetro opcional (GPIO3) |

- Pines y orientación en `pomodoro-firmware/main/board/board_s3_touch_lcd_2.h`, ya verificados en hardware: imagen correcta y scroll táctil corregido.
- La placa **no trae buzzer ni motor de vibración**. Las notificaciones serán visuales (encender la pantalla, banner animado, pulso del backlight) salvo que agreguemos hardware (ver §9).
- La placa **no trae RTC con batería**: la hora se obtiene por SNTP al conectar el WiFi.
- **Solo esta placa.** La C6 se quitó del proyecto (decidido el 2026-12-03); sigue viva en el proyecto original.

## 4. Lo que se reutiliza del proyecto original

- **Capa de placas:**
  - `main/board/*.h`, `Kconfig.projbuild` y `board.sh`.
  - Compilar con `./board.sh s3 -p /dev/ttyACM0 flash monitor`.
  - Antes, cargar ESP-IDF 5.3.1 con el alias `get_idf`.
- **Drivers:**
  - LCD: `LCD_Driver/`.
  - LVGL y touch: `LVGL_Driver/`. Incluye la detección de swipe y de arrastre.
- **Red:**
  - WiFi: `components/Wifi_Connect`.
  - HTTP: `components/HTTPClient`.
  - WebSocket: `components/WebSocketClient`.
- **Lógica:**
  - Máquina de estados del pomodoro: `main/Pomodoro/pomotask.c`, con pausa y reanudación correctas.
  - Patrón de UI de un solo hilo: todo cambio de UI pasa por `ui_event_queue` y solo `lvgl_task` toca objetos LVGL; `ui_mutex` protege el estado compartido.
- **Backend FastAPI + Notion:** `server-api/`. Incluye la corrección de campos vacíos (`docs/incidencias/2026-12-03-error-500-campos-vacios-notion.md`) y la colección de Postman.

## 5. Lo que cambia: la UI se escribe a mano

- **Se abandona EEZ Studio.** La UI se escribe directamente en C con LVGL en una carpeta nueva, por ejemplo `main/gui/`, organizada por:
  - tema: colores, tipografías, estilos, radios y sombras;
  - componentes reutilizables: tarjeta, celda de lista, chip de categoría, anillo de progreso, banner, botón;
  - pantallas.
- `main/ui/`, `main/ui_s3/`, `vars_ui.c` y `actions.h` son código generado por EEZ: se reemplazan y luego se borran.
- La UI no debe depender de los nombres `objects.*` de EEZ.
- **Separar modelo y vista:** un "store" de tareas y recordatorios en C, independiente de LVGL. La red escribe en el store y la UI se suscribe a cambios mediante la cola de eventos.

### Decisiones técnicas

- **LVGL 9.2** (hecho, fase 1). Fijado en `~9.2.0`: en 9.3 cambian nombres como `LV_LABEL_LONG_DOT` y `playback_*` → `reverse_*`. Driver propio en `LVGL_Driver/` (sin `esp_lvgl_port`) para mantener el patrón de una sola tarea de UI.
- **Búferes de dibujo:** dos búferes parciales de 40 líneas en RAM interna con DMA (25 KB cada uno), porque el SPI no puede hacer DMA directo desde PSRAM.
- **Memoria de LVGL en PSRAM (fase 2):** asignador propio `main/LVGL_Driver/lv_mem_psram.c` (`CONFIG_LV_USE_CUSTOM_MALLOC`). Con el `malloc` de ESP-IDF (`CLIB_MALLOC`) solo los bloques ≥ 16 KB iban a PSRAM: los objetos LVGL, que son pequeños, llenaban la RAM interna (con la pantalla de muestra quedaban 2,8 KB libres, sin margen para WiFi/TLS). Ahora la RAM interna se mantiene en ~62 KB libres.
- **Tipografía (hecho, fase 2):** **Inter 4.1** (OFL; SF Pro es de Apple y no se puede usar), generada con `tools/fonts/gen_fonts.sh` (`lv_font_conv` 1.5.2, 4 bpp sin compresión: con 16 MB de flash sobra espacio y se dibuja más rápido).
  - Tamaños: 12 Medium, 14 Regular, 16 SemiBold, 20 SemiBold, 28 Bold (Inter Display) y 48 Medium (Inter Display) solo con dígitos y ":" para el temporizador.
  - Glifos: ASCII, Latin-1 (tildes, ñ, ü, ¿, ¡, ·), – — ‘ ’ “ ” • … €.
  - El temporizador usa dígitos **tabulares** y ":" centrado (`prep_fonts.py` remapea `tnum`/`colon.case`), así no "baila" al cambiar los números. En el texto normal los dígitos son proporcionales, como en iOS.
- **Iconos (hecho, fase 2):** **Lucide** (licencia ISC, con la parte heredada de Feather en MIT), subconjunto de 28 iconos en 14, 16, 20 y 32 px. Macros `TH_ICON_*` en `theme.h`; las fuentes Inter tienen la de iconos como *fallback*, así que un icono también puede ir dentro de un texto. No usar SF Symbols (licencia de Apple).

## 6. Lenguaje visual (estilo iOS, sobrio)

- **Fondo oscuro por defecto,** al estilo del modo oscuro de iOS:
  - fondo `#000000`;
  - superficies agrupadas `#1C1C1E` y `#2C2C2E`;
  - texto `#FFFFFF`, secundario `#8E8E93` y terciario `#48484A`.
  - Opcionalmente un tema claro después.
- **Color con significado,** no decorativo. Paleta tipo iOS:

  | Color | Valor | Uso |
  |---|---|---|
  | Azul | `#0A84FF` | Acción y foco |
  | Verde | `#30D158` | Completado y descanso |
  | Naranja | `#FF9F0A` | Vence pronto |
  | Rojo | `#FF453A` | Atrasado o prioridad alta |
  | Morado | `#BF5AF2` | Trabajo profundo o pomodoro |
  | Amarillo, índigo, teal, rosa | — | Categorías |

  Cada categoría (Estudios, Trabajo, Hogar, Personal, Salud, Ocio, Finanzas) tiene un color y un icono fijos.
- **Formas:** esquinas redondeadas (radio 12–16 en tarjetas), listas agrupadas (inset grouped), separadores finos, mucho espacio negativo y como máximo 1 o 2 acciones visibles por pantalla.
- **Jerarquía tipográfica clara:** título grande, cuerpo y subtítulo gris; números tabulares para tiempos.
- **Movimiento:**
  - animaciones cortas (150–300 ms) con curvas *ease-out* o tipo resorte;
  - transiciones de pantalla con desplazamiento lateral, siguiendo el swipe;
  - feedback al tocar (escala ~0.96 y oscurecer);
  - anillo de progreso animado;
  - check animado al completar una tarea;
  - banners que bajan desde arriba.
  - Nada que distraiga mientras hay un pomodoro activo.
- **Pantalla pequeña (2"):** objetivos táctiles de al menos 44 px, texto mínimo 12–14 px y como máximo 4 o 5 filas visibles en las listas.

## 7. Funcionalidad propuesta (borrador a validar)

### Pantallas

1. **Hoy (inicio).**
   - Arriba: hora, fecha, WiFi y batería.
   - Una tarjeta "Ahora" con la tarea en foco, o el siguiente recordatorio.
   - Abajo: lista corta de pendientes de hoy, ordenada por **atrasado → hora del recordatorio → prioridad**.
   - Un indicador del progreso del día, por ejemplo un anillo "3 de 7 hechas".
2. **Tareas.**
   - Lista agrupada (Atrasadas, Hoy, Próximas, Sin fecha), con chip de categoría y prioridad.
   - Un toque abre el detalle; deslizar sobre una fila la marca como hecha.
3. **Detalle de tarea.**
   - Título, categoría, fecha y hora, recordatorio y pomodoros (si aplica).
   - Acciones: **Hecha**, **Empezar enfoque** (solo si usa pomodoro), **Posponer** (+10 min, +1 h, mañana).
4. **Enfoque / Pomodoro.**
   - Anillo grande con el tiempo, el nombre de la tarea y los puntos de pomodoros (por ejemplo 2 de 4).
   - Tocar pausa o reanuda.
   - Mientras está activo se silencian los avisos no urgentes (modo concentración).
5. **Resumen** (heredado del dashboard actual): pomodoros y tareas completadas y categorías principales.
6. **Ajustes** (más adelante): brillo, duración de los pomodoros, volumen o aviso y WiFi.

### Tipos de tarea

| Tipo | Ejemplo | Acción principal |
|---|---|---|
| Rápida | "Pagar recibo" | Marcar hecha |
| Recordatorio | "Llamar al médico 3:00 pm" | Aviso a la hora; luego hecha o posponer |
| Enfoque | "Estudiar cap. 4" (4 🍅) | Empezar pomodoro |

Una tarea es "de enfoque" si tiene marcado `Usa Pomodoro` en Notion o `Pomodoros Estimados > 0`: entonces la acción principal del detalle es "Empezar". "Enfocar" está disponible en cualquier tarea.

### Recordatorios y notificaciones

- El **dispositivo** programa los avisos localmente: hora real por SNTP y temporizadores, para que funcionen aunque se caiga el WiFi.
- El backend envía `remind_at` en cada tarea.
- Al dispararse un aviso:
  - se enciende la pantalla si estaba atenuada;
  - baja un banner con la tarea y las acciones **Hecha** / **Posponer**;
  - el aviso queda en una lista hasta atenderse.
- Los recordatorios no atendidos se vuelven a mostrar periódicamente (por ejemplo cada 10 min), hasta un máximo.
- Durante un pomodoro: los avisos se encolan y se muestran en el descanso, salvo los de prioridad alta.
- La pantalla se atenúa tras inactividad y se despierta con el touch o con un aviso.

### Sincronización con Notion (cambios al backend)

- **Campos nuevos sugeridos en la base de Notion:**

  | Campo | Tipo |
  |---|---|
  | `Recordatorio` | Fecha con hora |
  | `Usa Pomodoro` | Checkbox |
  | `Hora` | Para tareas con hora en la fecha límite: usar la hora que ya trae el campo fecha de Notion |

- **Hacia Notion (escribir desde el dispositivo):**
  - marcar Completada;
  - incrementar Pomodoros Completados;
  - posponer (mover Recordatorio o Fecha Límite).

  Hecho en la fase 6: por WebSocket (`upd` / `ack`) y `PATCH /tasks/{id}`, con token.
- **Formato de respuesta:** el actual usa claves de 2–3 letras y `uint8_t`. Al agregar campos hay que actualizar los structs del firmware en `components/HTTPClient/include/`.
- **Robustez:** cualquier propiedad de Notion puede venir `null`; ver la incidencia en `docs/incidencias/`.
- **Caché local:** guardar en NVS (o SD) la última lista de tareas y recordatorios, para que el dispositivo funcione sin red al arrancar.

## 8. Plan de trabajo sugerido

1. **Base — HECHO (2026-12-03):**
   - Proyecto renombrado a `focus-esp`; quitados la C6, EEZ y la UI vieja.
   - LVGL 9.2.2 con driver propio; WiFi y host en `menuconfig` (credenciales en `secrets.sdkconfig`, fuera de git).
   - Hora por SNTP (zona `CONFIG_FOCUS_TIMEZONE`).
   - Pantalla "Hoy" de prueba con el tema nuevo (`main/gui/`): reloj, estado WiFi, tarjeta "Ahora", lista de tareas por WebSocket y banner animado. Probado en la placa.
2. **Sistema de diseño — HECHO (2026-12-03), pendiente de validar el look en la placa:**
   - Fuentes Inter e iconos Lucide (ver §5) en `main/gui/fonts/`, regenerables con `tools/fonts/gen_fonts.sh`.
   - Tema ampliado (`theme.h`): tokens de color de categorías, opacidad de tinte, métricas (filas y botones de 44 px), `TH_ANIM_SLOW_MS`, icono por categoría y `th_make_pressable()` (escala 96 % desde el centro, animada al presionar y al soltar).
   - Componentes en `main/gui/components/`: tarjeta y rótulo de sección, lista agrupada (icono teñido, texto, detalle, chevron/check y separadores con sangría), chip, anillo de progreso animado, botón principal/secundario, check animado, toast y notificación con acciones Hecha / Posponer.
   - Pantalla "Hoy" reescrita con los componentes y textos con tildes.
   - Pantalla de muestra temporal (`gui_showcase.c`), usada para validar los componentes en la placa; se quitó en la fase 4.
   - Memoria de LVGL movida a PSRAM (ver §5).
3. **Store de tareas — HECHO (2026-12-03):**
   - `main/store/`: modelo `task_t` (id, título de 63 bytes UTF-8, estado, prioridad, categoría, pomodoros estimados/hechos, fecha límite con hora opcional), protegido con mutex e independiente de LVGL.
   - El parseo del JSON del backend pasó del componente WebSocket al store (`task_json.c`). Tolera `null` en cualquier campo y descarta las tareas sin id o sin título (antes, una tarea sin id tumbaba el dispositivo).
   - Solo guarda pendientes: descarta las completadas, ordena por urgencia (atrasadas → hoy por hora → prioridad → fecha) y se queda con las 20 más urgentes.
   - Caché en NVS: se guarda solo cuando la lista cambia y se carga al arrancar, antes que la red. Las tareas aparecen al segundo aunque no haya WiFi.
   - `WebSocketClient` quedó como transporte puro: reensambla los mensajes que llegan en trozos (antes, una lista de más de 2 KB fallaba con "Invalid JSON") y ya no lee fuera del búfer. La tarea WebSocket reconecta en bucle: antes, tras un cierre o 120 s sin datos, no volvía a sincronizar hasta reiniciar.
   - "Hoy" lee del store. Cada fila muestra a la derecha "Atrasada", la hora o "Hoy", "Mañana", "Alta" o la fecha, y la lista se reordena al cambiar el día o al llegar la hora por SNTP.
   - `HTTPClient` sigue sin compilarse; se adaptará al store cuando se use `/summary-tasks`.
4. **Pantallas — HECHO (2026-12-03), recorrido probado con autotest; falta probar el touch en la placa:**
   - Navegación con pila (`main/gui/nav.c`): las pantallas entran deslizándose desde la derecha (280 ms) y deslizar a la derecha vuelve atrás. Encabezado con "‹ Atrás" y título (`ui_nav_header_create`).
   - **Hoy:** las 5 tareas más urgentes y una fila "Todas las tareas" con el total. Tocar una fila abre el detalle; deslizar a la izquierda abre Tareas. Con un enfoque en curso, la tarjeta "Ahora" pasa a "EN ENFOQUE" con el tiempo restante y lleva a la pantalla de enfoque.
   - **Tareas:** grupos Atrasadas / Hoy / Próximas / Sin fecha. Deslizar una fila a la izquierda la completa: se ve el fondo verde con el check, la fila sale y el hueco se cierra. Si no hay pendientes: "Todo al día".
   - **Detalle:** título, chips de categoría y prioridad, fecha larga ("lunes 7 de diciembre, 15:00") y pomodoros. Dos acciones: si la tarea tiene pomodoros estimados, la principal es "Empezar" (enfoque) y la otra "Hecha"; si no, al revés ("Hecha" principal y "Enfocar"). "Hecha" muestra un check grande animado y vuelve atrás.
   - **Enfoque:** anillo de 168 px con el tiempo, la fase ("Enfoque", "Descanso", "En pausa"), la tarea, su categoría, los puntos de pomodoros, pausa/reanudar (también tocando el anillo) y detener. Volver atrás no detiene la sesión. Al terminar un pomodoro se suma a la tarea y aparece un toast; los avisos de red no se muestran mientras se está en enfoque.
   - **Hecha y pomodoros se guardan en el dispositivo** (en el store y en NVS) y quedan en una cola de cambios pendientes, que se reaplica sobre cada lista que llega del servidor hasta que la fase 6 los envíe a Notion. Si la tarea desaparece del servidor, su cambio pendiente se descarta.
   - Pendientes de esta fase: **Posponer** pasa a la fase 5 (necesita el motor de recordatorios) y el anillo de progreso del día se pospone hasta tener el número de tareas hechas hoy.
5. **Motor de recordatorios — HECHO (2026-12-03), probado con autotest; falta probar el touch en la placa:**
   - `main/store/reminders.c` (sin LVGL): cada tarea pendiente con hora avisa a esa hora. Hasta que el backend mande `remind_at` (fase 6), la hora del aviso es la de la fecha límite; las tareas sin hora solo avisan si se posponen.
   - Al ver por primera vez una tarea cuya hora pasó hace más de 30 min no se avisa (ya sale "Atrasada"). Un aviso que nunca sonó y venció hace más de 12 h (equipo apagado) tampoco.
   - Banner con el título, "A las 15:00 · Categoría" y Hecha / Posponer; rojo si la prioridad es alta. Tocar el cuerpo abre la tarea. Se oculta solo a los 45 s o deslizándolo hacia arriba; en ese caso se repite cada 10 min, hasta 3 veces.
   - Atender = abrir la tarea desde el aviso, marcarla hecha o posponerla. Los avisos sin atender se cuentan en una campana naranja en "Hoy"; tocarla vuelve a mostrar el último.
   - **Posponer** (desde el banner, el botón de la cabecera del detalle o la fila "Aviso"): hoja con "10 min", "1 hora" y "Mañana" (mañana a la hora de la tarea, o a las 9:00). Solo mueve el aviso, no la fecha límite; si la fecha cambia en Notion, el aviso se recalcula y lo pospuesto se olvida.
   - Durante un pomodoro de enfoque solo avisan las tareas de prioridad alta; el resto espera al descanso (o a la pausa).
   - El estado de los avisos se guarda en NVS (clave `remind`): tras reiniciar no se repiten los ya atendidos.
   - Los avisos encienden la pantalla (fase 7).
6. **Sincronización con Notion — HECHO (2026-12-03); backend en `main` de Pomodoro_ESP. Desplegado y probado en producción con la placa: posponer y marcar hecha llegan a Notion y el servidor los confirma.**
   - Backend (`server-api`, fuente en el repo Pomodoro_ESP): el dispositivo escribe por el WebSocket que ya tiene abierto (`{"t":"upd",...}` → `{"t":"ack",...}`), sin abrir una segunda conexión TLS. El mismo cambio por HTTP: `PATCH /tasks/{id}` (para Postman). Marcar hecha, pomodoros completados (valor absoluto: reenviar no suma dos veces) y Recordatorio.
   - Las escrituras exigen `DEVICE_TOKEN` (cabecera `Authorization: Bearer`). Sin él la API solo lee, como antes. El firmware lo lleva en `CONFIG_FOCUS_API_TOKEN` (`secrets.sdkconfig`); vacío = no envía nada y los cambios quedan en la cola.
   - Campos nuevos: `rem` (Recordatorio) y `pom` (Usa Pomodoro). El aviso usa el Recordatorio si existe y, si no, la hora de la fecha límite. Posponer escribe el Recordatorio en Notion.
   - Arreglos del backend: títulos con tildes, `/ws` envía la lista aunque el servidor acabe de arrancar (y aunque esté vacía), el webhook manda solo pendientes, un error de Notion ya no reenvía la lista vieja, consulta paginada. 15 pruebas con Notion simulado (`server-api/tests`) y colección de Postman con escrituras.
   - Firmware: cola con revisiones (cada entrada sale solo cuando el servidor confirma esa revisión), `sync_task` envía una a la vez, reintenta a los 30 s ante fallos temporales y descarta los rechazos definitivos. Las fechas con desfase horario se convierten a hora local.
   - Al actualizar a esta versión se descartan la caché y la cola anteriores (cambió el formato): lo marcado como hecho en el dispositivo antes de la fase 6 no se envía a Notion.

7. **Pulido — HECHO (2026-12-03), probado en la placa:** la pantalla se atenúa (1 min) y se apaga (10 min; en enfoque solo se atenúa); el toque que la despierta no llega a la UI; avisos y fin de intervalo la encienden. Boca abajo pausa el enfoque y apaga; boca arriba enciende y reanuda. Batería en la barra de Hoy. Hoy sin título: notch centrado con hora y fecha corta ("10:42 · jue 3 dic") y temperatura de la ciudad (Open-Meteo) arriba a la izquierda; la tarjeta "Ahora" y la lista suben. Pantalla Ajustes (toque en los iconos de estado): brillo, atenuar/apagar, voltear, duraciones del pomodoro, batería; guardado en NVS.

## 9. Decisiones y preguntas abiertas

**Decidido (2026-12-03):**
- Solo la S3; la C6 queda en el proyecto original.
- Sin buzzer ni vibración: los avisos son visuales (pantalla, banner, backlight).
- LVGL 9.

**Abierto:**
- ¿El **potenciómetro** sigue en el diseño nuevo, o todo pasa a touch y el botón queda para "volver" o "despertar"?
- ¿**Notion** sigue siendo la fuente de verdad, o el dispositivo puede crear tareas propias (por ejemplo, recordatorios rápidos)?
- ¿Tema **solo oscuro**, o también claro?
- ¿Idioma de la UI: solo español?
- **Batería:** el porcentaje sale de la tensión (curva LiPo típica); no hay pin de carga, así que no se distingue "cargando" y con USB y batería llena marca 100 %.
- **Lectura pública:** `/ws` y `/summary-tasks` siguen sin token (como antes): cualquiera con la URL puede leer las tareas. Solo las escrituras están protegidas.
- **Firmware viejo (C6/S3 del proyecto original):** ahora recibe títulos con tildes, que su fuente no tiene.

## 10. Reglas para trabajar aquí

- Respetar el patrón de UI de un solo hilo: solo `lvgl_task` toca LVGL.
- Nada de pines hardcodeados: todo va en `main/board/*.h`.
- Ningún secreto en el código: WiFi va en `pomodoro-firmware/secrets.sdkconfig` y el token de Notion en `server-api/.env`; ninguno de los dos va al repo.
- Probar cada fase en la placa real y validar el look en hardware, no solo que compile.
