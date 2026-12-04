#pragma once
/*
 * Componentes reutilizables de Focus_ESP (fase 2). Solo usan los tokens de theme.h.
 * Todas las funciones deben llamarse desde lvgl_task (theme_init() ya llamado).
 *
 * Los componentes devuelven el lv_obj_t raíz: el llamador lo posiciona/dimensiona como
 * cualquier objeto LVGL y le añade sus propios eventos (LV_EVENT_CLICKED, etc.).
 */
#include <stdbool.h>
#include "lvgl.h"
#include "theme.h"

/* ------------------------------------------------------------------ */
/* Tarjeta y encabezado de sección                                     */
/* ------------------------------------------------------------------ */

/* Superficie redondeada (SURFACE, radio 14, relleno TH_PAD_CARD), ancho 100 % y alto según el
 * contenido. Sin layout: el llamador elige flex o posiciones. */
lv_obj_t *ui_card_create(lv_obj_t *parent);

/* Rótulo en mayúsculas y gris sobre una tarjeta o lista ("AHORA", "HOY"…). */
lv_obj_t *ui_section_header_create(lv_obj_t *parent, const char *text);

/* ------------------------------------------------------------------ */
/* Lista agrupada (inset grouped)                                      */
/* ------------------------------------------------------------------ */

typedef enum {
    UI_ROW_NONE,
    UI_ROW_CHEVRON,     // ">" gris: abre un detalle
    UI_ROW_CHECK,       // check azul: seleccionado
} ui_row_accessory_t;

/* Contenedor redondeado con filas en columna. Alto según el contenido; si el llamador le fija
 * un alto, hace scroll vertical. */
lv_obj_t *ui_list_create(lv_obj_t *parent);

/* Añade una fila de TH_ROW_HEIGHT con feedback al tocar. icon (TH_ICON_*) va en una caja teñida
 * de icon_color; icon y detail pueden ser NULL. Devuelve la fila (para eventos y ui_row_set_*). */
lv_obj_t *ui_list_add_row(lv_obj_t *list, const char *icon, lv_color_t icon_color,
                          const char *text, const char *detail, ui_row_accessory_t accessory);

void ui_row_set_text(lv_obj_t *row, const char *text);
void ui_row_set_detail(lv_obj_t *row, const char *detail, lv_color_t color);   // NULL lo oculta
void ui_row_set_accessory(lv_obj_t *row, ui_row_accessory_t accessory, bool anim);

/* Deslizar la fila hacia la izquierda descubre una acción (icono sobre fondo de color).
 * Si se suelta pasado ~40 % del ancho, la fila sale, se pliega y se llama a cb (la fila sigue
 * existiendo: normalmente el llamador reconstruye la lista). Si no, vuelve a su sitio.
 * Mientras se arrastra se ignora el toque (no llega LV_EVENT_CLICKED). */
typedef void (*ui_row_swipe_cb_t)(lv_obj_t *row, void *user_data);
void ui_row_enable_swipe(lv_obj_t *row, const char *icon, lv_color_t color,
                         ui_row_swipe_cb_t cb, void *user_data);

/* ------------------------------------------------------------------ */
/* Cabecera de navegación                                              */
/* ------------------------------------------------------------------ */

/* Barra superior de pantalla: botón "< back_text" (azul, área táctil de 44 px) a la izquierda y
 * título centrado. on_back se llama al tocar el botón. Alto TH_NAV_HEIGHT, ancho 100 %. */
lv_obj_t *ui_nav_header_create(lv_obj_t *parent, const char *back_text, const char *title,
                               lv_event_cb_t on_back);

/* Botón de icono (azul, área táctil de 44 px) a la derecha de la cabecera. */
lv_obj_t *ui_nav_header_add_action(lv_obj_t *header, const char *icon, lv_event_cb_t cb, void *user_data);

/* ------------------------------------------------------------------ */
/* Chip (etiqueta de categoría)                                        */
/* ------------------------------------------------------------------ */

/* Pastilla teñida con icono opcional y texto del mismo color. */
lv_obj_t *ui_chip_create(lv_obj_t *parent, const char *icon, const char *text, lv_color_t color);
void ui_chip_set(lv_obj_t *chip, const char *icon, const char *text, lv_color_t color);

/* Atajos con el nombre, icono y color de theme_category(id). */
lv_obj_t *ui_chip_create_category(lv_obj_t *parent, uint8_t category);
void ui_chip_set_category(lv_obj_t *chip, uint8_t category);

/* ------------------------------------------------------------------ */
/* Anillo de progreso                                                  */
/* ------------------------------------------------------------------ */

/* Anillo que empieza arriba y avanza en sentido horario, con pista del mismo color teñida.
 * Se le pueden añadir hijos (p. ej. un label centrado con lv_obj_center). */
lv_obj_t *ui_ring_create(lv_obj_t *parent, int32_t diameter, int32_t thickness, lv_color_t color);
void ui_ring_set_progress(lv_obj_t *ring, int32_t permille, bool anim);   // 0..1000
void ui_ring_set_color(lv_obj_t *ring, lv_color_t color);

/* ------------------------------------------------------------------ */
/* Botones                                                             */
/* ------------------------------------------------------------------ */

typedef enum {
    UI_BUTTON_PRIMARY,      // relleno de color (azul por defecto), texto blanco
    UI_BUTTON_SECONDARY,    // relleno SURFACE_2, texto de color (azul por defecto)
} ui_button_kind_t;

/* Botón de TH_BUTTON_HEIGHT con icono y/o texto (cualquiera puede ser NULL). Ancho según el
 * contenido; para repartir una fila usar lv_obj_set_flex_grow(btn, 1). Al tocar se encoge
 * (~96 %) y se oscurece. */
lv_obj_t *ui_button_create(lv_obj_t *parent, ui_button_kind_t kind, const char *icon, const char *text);
void ui_button_set_color(lv_obj_t *btn, lv_color_t color);

/* ------------------------------------------------------------------ */
/* Check animado                                                       */
/* ------------------------------------------------------------------ */

/* Círculo vacío (sin completar) que al marcarse se rellena de verde y "salta" con el check. */
lv_obj_t *ui_check_create(lv_obj_t *parent, int32_t diameter);
void ui_check_set_checked(lv_obj_t *check, bool checked, bool anim);
bool ui_check_is_checked(lv_obj_t *check);

/* ------------------------------------------------------------------ */
/* Banners (en lv_layer_top, sobre cualquier pantalla)                 */
/* ------------------------------------------------------------------ */

void ui_banner_init(void);

/* Aviso breve en forma de pastilla: baja, espera ~2,6 s y sube. */
void ui_toast_show(const char *icon, lv_color_t color, const char *text);

typedef enum {
    UI_NOTIFY_DONE,         // "Hecha" (el banner muestra el check animado antes de irse)
    UI_NOTIFY_SNOOZE,       // "Posponer"
    UI_NOTIFY_OPEN,         // se tocó el cuerpo del aviso
    UI_NOTIFY_DISMISSED,    // se deslizó hacia arriba o pasó UI_NOTIFY_TIMEOUT_MS sin respuesta
} ui_notify_action_t;

#define UI_NOTIFY_TIMEOUT_MS  45000

typedef void (*ui_notify_cb_t)(ui_notify_action_t action, void *user_data);

/* Notificación con acciones Hecha / Posponer. Se oculta al tocar una acción o el cuerpo, al
 * deslizarla hacia arriba o tras UI_NOTIFY_TIMEOUT_MS; entonces llama a cb (si no es NULL) con
 * lo ocurrido. Una nueva llamada reemplaza la anterior (sin llamar a su cb). */
void ui_notify_show(const char *icon, lv_color_t color, const char *title, const char *subtitle,
                    ui_notify_cb_t cb, void *user_data);
bool ui_notify_is_visible(void);

/* ------------------------------------------------------------------ */
/* Hoja de opciones (action sheet)                                     */
/* ------------------------------------------------------------------ */

/* index = opción elegida (0..count-1), o -1 si se canceló (botón o toque fuera). */
typedef void (*ui_sheet_cb_t)(int index, void *user_data);

/* Oscurece la pantalla y sube una tarjeta con un título, hasta 3 opciones en fila y
 * "Cancelar". Solo hay una a la vez: abrir otra cancela la anterior. */
void ui_sheet_show(const char *title, const char *const *options, int count,
                   ui_sheet_cb_t cb, void *user_data);
bool ui_sheet_is_visible(void);
