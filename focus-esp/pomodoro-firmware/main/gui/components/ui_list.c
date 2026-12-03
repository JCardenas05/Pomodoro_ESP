#include "components.h"

/*
 * La lista es una tarjeta con flex en columna. Entre filas va un separador de 1 px con
 * sangría (empieza donde empieza el texto, como en iOS), que es un objeto propio de la lista.
 *
 * Hijos de cada fila (fijos, los que no se usan quedan ocultos):
 *   0 = caja del icono (con el label del icono dentro), 1 = texto, 2 = detalle, 3 = accesorio
 */
#define ROW_ICON_BOX   0
#define ROW_TEXT       1
#define ROW_DETAIL     2
#define ROW_ACCESSORY  3

#define ROW_GAP        10

lv_obj_t *ui_list_create(lv_obj_t *parent)
{
    lv_obj_t *list = lv_obj_create(parent);
    lv_obj_remove_style_all(list);
    lv_obj_add_style(list, &th_style_card, 0);
    lv_obj_set_size(list, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_style_bg_color(list, TH_COLOR_TEXT_2, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(list, LV_OPA_50, LV_PART_SCROLLBAR);
    lv_obj_set_style_width(list, 3, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_right(list, 3, LV_PART_SCROLLBAR);
    return list;
}

static void add_separator(lv_obj_t *list, int32_t inset)
{
    lv_obj_t *sep = lv_obj_create(list);
    lv_obj_remove_style_all(sep);
    lv_obj_set_size(sep, LV_PCT(100), 1);
    lv_obj_set_style_pad_left(sep, inset, 0);
    lv_obj_remove_flag(sep, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *line = lv_obj_create(sep);
    lv_obj_remove_style_all(line);
    lv_obj_set_size(line, LV_PCT(100), 1);
    lv_obj_set_style_bg_color(line, TH_COLOR_SEPARATOR, 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
}

lv_obj_t *ui_list_add_row(lv_obj_t *list, const char *icon, lv_color_t icon_color,
                          const char *text, const char *detail, ui_row_accessory_t accessory)
{
    if (lv_obj_get_child_count(list) > 0) {
        add_separator(list, TH_PAD_CARD + (icon ? TH_ICON_BOX + ROW_GAP : 0));
    }

    lv_obj_t *row = lv_obj_create(list);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), TH_ROW_HEIGHT);
    lv_obj_set_style_bg_color(row, TH_COLOR_SURFACE, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(row, TH_PAD_CARD, 0);
    lv_obj_set_style_pad_column(row, ROW_GAP, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    th_make_pressable(row);

    lv_obj_t *box = lv_obj_create(row);
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, TH_ICON_BOX, TH_ICON_BOX);
    lv_obj_set_style_radius(box, TH_RADIUS_ICON_BOX, 0);
    lv_obj_set_style_bg_color(box, icon_color, 0);
    lv_obj_set_style_bg_opa(box, TH_OPA_TINT, 0);
    lv_obj_remove_flag(box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *icon_lbl = lv_label_create(box);
    lv_obj_set_style_text_font(icon_lbl, TH_FONT_ICON, 0);
    lv_obj_set_style_text_color(icon_lbl, icon_color, 0);
    lv_obj_center(icon_lbl);
    if (icon) lv_label_set_text(icon_lbl, icon);
    else lv_obj_add_flag(box, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *text_lbl = lv_label_create(row);
    lv_label_set_long_mode(text_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(text_lbl, TH_FONT_BODY, 0);
    lv_obj_set_style_text_color(text_lbl, TH_COLOR_TEXT, 0);
    lv_obj_set_flex_grow(text_lbl, 1);

    lv_obj_t *detail_lbl = lv_label_create(row);
    lv_obj_set_style_text_font(detail_lbl, TH_FONT_BODY, 0);

    lv_obj_t *acc_lbl = lv_label_create(row);
    lv_obj_set_style_text_font(acc_lbl, TH_FONT_ICON, 0);
    lv_obj_set_style_transform_pivot_x(acc_lbl, LV_PCT(50), 0);
    lv_obj_set_style_transform_pivot_y(acc_lbl, LV_PCT(50), 0);

    ui_row_set_text(row, text);
    ui_row_set_detail(row, detail, TH_COLOR_TEXT_2);
    ui_row_set_accessory(row, accessory, false);
    return row;
}

void ui_row_set_text(lv_obj_t *row, const char *text)
{
    lv_label_set_text(lv_obj_get_child(row, ROW_TEXT), text ? text : "");
}

void ui_row_set_detail(lv_obj_t *row, const char *detail, lv_color_t color)
{
    lv_obj_t *lbl = lv_obj_get_child(row, ROW_DETAIL);
    if (!detail) {
        lv_obj_add_flag(lbl, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_label_set_text(lbl, detail);
    lv_obj_set_style_text_color(lbl, color, 0);
    lv_obj_remove_flag(lbl, LV_OBJ_FLAG_HIDDEN);
}

static void scale_anim_cb(void *obj, int32_t v)
{
    lv_obj_set_style_transform_scale(obj, v, 0);
}

void ui_row_set_accessory(lv_obj_t *row, ui_row_accessory_t accessory, bool anim)
{
    lv_obj_t *lbl = lv_obj_get_child(row, ROW_ACCESSORY);
    lv_anim_delete(lbl, scale_anim_cb);
    lv_obj_set_style_transform_scale(lbl, LV_SCALE_NONE, 0);

    switch (accessory) {
    case UI_ROW_NONE:
        lv_obj_add_flag(lbl, LV_OBJ_FLAG_HIDDEN);
        return;
    case UI_ROW_CHEVRON:
        lv_label_set_text(lbl, TH_ICON_CHEVRON);
        lv_obj_set_style_text_color(lbl, TH_COLOR_TEXT_3, 0);
        break;
    case UI_ROW_CHECK:
        lv_label_set_text(lbl, TH_ICON_CHECK);
        lv_obj_set_style_text_color(lbl, TH_COLOR_BLUE, 0);
        break;
    }
    lv_obj_remove_flag(lbl, LV_OBJ_FLAG_HIDDEN);

    if (anim) {   // aparece con un pequeño rebote
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, lbl);
        lv_anim_set_exec_cb(&a, scale_anim_cb);
        lv_anim_set_values(&a, LV_SCALE_NONE / 3, LV_SCALE_NONE);
        lv_anim_set_duration(&a, TH_ANIM_MS);
        lv_anim_set_path_cb(&a, lv_anim_path_overshoot);
        lv_anim_start(&a);
    }
}

/* ------------------------------------------------------------------ */
/* Deslizar para completar                                             */
/* ------------------------------------------------------------------ */

#define SWIPE_SLOP        12    // px antes de decidir que es un arrastre horizontal
#define SWIPE_COMMIT_PCT  40    // % del ancho para confirmar

typedef struct {
    ui_row_swipe_cb_t cb;
    void *user_data;
    const char *icon;
    lv_color_t color;
    lv_point_t start;
    int32_t dx;
    bool dragging;
    bool ignore_click;
    lv_obj_t *bg;               // fondo de color detrás de la fila mientras se arrastra
} swipe_t;

static void translate_x_cb(void *obj, int32_t v)
{
    lv_obj_set_style_translate_x(obj, v, 0);
}

static void height_cb(void *obj, int32_t v)
{
    lv_obj_set_height(obj, v);
}

static void swipe_delete_bg(swipe_t *sw)
{
    if (sw->bg) {
        lv_obj_delete(sw->bg);
        sw->bg = NULL;
    }
}

static void swipe_back_done_cb(lv_anim_t *a)
{
    swipe_delete_bg(lv_anim_get_user_data(a));
}

static void swipe_collapsed_cb(lv_anim_t *a)
{
    lv_obj_t *row = (lv_obj_t *)a->var;
    swipe_t *sw = lv_anim_get_user_data(a);
    swipe_delete_bg(sw);
    if (sw->cb) sw->cb(row, sw->user_data);   // puede borrar la fila: no tocarla después
}

static void swipe_out_done_cb(lv_anim_t *a)
{
    lv_obj_t *row = (lv_obj_t *)a->var;
    swipe_t *sw = lv_anim_get_user_data(a);
    if (sw->bg) lv_obj_add_flag(sw->bg, LV_OBJ_FLAG_HIDDEN);

    lv_anim_t c;                               // la fila se pliega
    lv_anim_init(&c);
    lv_anim_set_var(&c, row);
    lv_anim_set_user_data(&c, sw);
    lv_anim_set_exec_cb(&c, height_cb);
    lv_anim_set_values(&c, lv_obj_get_height(row), 0);
    lv_anim_set_duration(&c, TH_ANIM_MS);
    lv_anim_set_path_cb(&c, lv_anim_path_ease_in_out);
    lv_anim_set_completed_cb(&c, swipe_collapsed_cb);
    lv_anim_start(&c);
}

static void swipe_create_bg(lv_obj_t *row, swipe_t *sw)
{
    lv_obj_t *list = lv_obj_get_parent(row);
    sw->bg = lv_obj_create(list);
    lv_obj_remove_style_all(sw->bg);
    lv_obj_add_flag(sw->bg, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_remove_flag(sw->bg, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(sw->bg, lv_obj_get_x(row), lv_obj_get_y(row));
    lv_obj_set_size(sw->bg, lv_obj_get_width(row), lv_obj_get_height(row));
    lv_obj_set_style_bg_color(sw->bg, sw->color, 0);
    lv_obj_set_style_bg_opa(sw->bg, LV_OPA_COVER, 0);
    lv_obj_move_to_index(sw->bg, 0);           // detrás de todas las filas

    lv_obj_t *icon = lv_label_create(sw->bg);
    lv_label_set_text(icon, sw->icon);
    lv_obj_set_style_text_font(icon, TH_FONT_ICON_MD, 0);
    lv_obj_set_style_text_color(icon, TH_COLOR_TEXT, 0);
    lv_obj_align(icon, LV_ALIGN_RIGHT_MID, -20, 0);
}

static void swipe_release(lv_obj_t *row, swipe_t *sw)
{
    sw->dragging = false;
    int32_t width = lv_obj_get_width(row);
    bool commit = -sw->dx * 100 > width * SWIPE_COMMIT_PCT;

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, row);
    lv_anim_set_user_data(&a, sw);
    lv_anim_set_exec_cb(&a, translate_x_cb);
    lv_anim_set_values(&a, sw->dx, commit ? -width : 0);
    lv_anim_set_duration(&a, TH_ANIM_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_completed_cb(&a, commit ? swipe_out_done_cb : swipe_back_done_cb);
    lv_anim_start(&a);
}

static void swipe_event_cb(lv_event_t *e)
{
    lv_obj_t *row = lv_event_get_current_target(e);
    swipe_t *sw = lv_event_get_user_data(e);
    lv_indev_t *indev = lv_indev_active();

    switch (lv_event_get_code(e)) {
    case LV_EVENT_PRESSED:
        if (indev) lv_indev_get_point(indev, &sw->start);
        sw->dragging = false;
        sw->ignore_click = false;
        sw->dx = 0;
        break;

    case LV_EVENT_PRESSING: {
        if (!indev || lv_indev_get_scroll_obj(indev)) break;   // es un scroll vertical
        lv_point_t p;
        lv_indev_get_point(indev, &p);
        int32_t dx = p.x - sw->start.x;
        int32_t dy = p.y - sw->start.y;
        if (!sw->dragging) {
            if (dx > -SWIPE_SLOP || LV_ABS(dx) < LV_ABS(dy) || lv_anim_get(row, translate_x_cb)) break;
            sw->dragging = true;
            sw->ignore_click = true;
            lv_obj_remove_state(row, LV_STATE_PRESSED);        // sin el encogido del toque
            swipe_create_bg(row, sw);
        }
        sw->dx = dx < 0 ? dx : 0;
        lv_obj_set_style_translate_x(row, sw->dx, 0);
        break;
    }

    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        if (sw->dragging) swipe_release(row, sw);
        break;

    case LV_EVENT_GESTURE: {
        // La fila no deja subir sus gestos (si no, deslizar a la izquierda también llegaría a
        // la pantalla); los demás, como "deslizar a la derecha = volver", se reenvían.
        if (indev && lv_indev_get_gesture_dir(indev) != LV_DIR_LEFT) {
            lv_obj_send_event(lv_obj_get_screen(row), LV_EVENT_GESTURE, NULL);
        }
        break;
    }

    case LV_EVENT_DELETE:
        lv_anim_delete(row, NULL);
        if (sw->bg && lv_obj_is_valid(sw->bg)) lv_obj_delete(sw->bg);
        lv_free(sw);
        break;

    default:
        break;
    }
}

/* Antes que los demás manejadores de CLICKED: si hubo arrastre, el toque no cuenta */
static void swipe_click_filter_cb(lv_event_t *e)
{
    swipe_t *sw = lv_event_get_user_data(e);
    if (sw->ignore_click) {
        sw->ignore_click = false;
        lv_event_stop_processing(e);
    }
}

void ui_row_enable_swipe(lv_obj_t *row, const char *icon, lv_color_t color,
                         ui_row_swipe_cb_t cb, void *user_data)
{
    swipe_t *sw = lv_malloc_zeroed(sizeof(swipe_t));
    LV_ASSERT_MALLOC(sw);
    sw->cb = cb;
    sw->user_data = user_data;
    sw->icon = icon;
    sw->color = color;
    lv_obj_remove_flag(row, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(row, swipe_event_cb, LV_EVENT_ALL, sw);
    lv_obj_add_event_cb(row, swipe_click_filter_cb, LV_EVENT_CLICKED | LV_EVENT_PREPROCESS, sw);
}
