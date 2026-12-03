#include "theme.h"

lv_style_t th_style_screen;
lv_style_t th_style_card;

static lv_style_t s_style_pressable;          // estado normal: solo la transición de vuelta
static lv_style_t s_style_pressable_pressed;  // estado presionado

static const th_category_t s_categories[TH_CATEGORY_COUNT] = {
    { "General",  TH_ICON_CAT_GENERAL,  LV_COLOR_MAKE(0x8E, 0x8E, 0x93) },   // 0 na  (TEXT_2)
    { "Estudios", TH_ICON_CAT_ESTUDIOS, LV_COLOR_MAKE(0x0A, 0x84, 0xFF) },   // 1     (BLUE)
    { "Trabajo",  TH_ICON_CAT_TRABAJO,  LV_COLOR_MAKE(0x5E, 0x5C, 0xE6) },   // 2     (INDIGO)
    { "Hogar",    TH_ICON_CAT_HOGAR,    LV_COLOR_MAKE(0xFF, 0x9F, 0x0A) },   // 3     (ORANGE)
    { "Personal", TH_ICON_CAT_PERSONAL, LV_COLOR_MAKE(0xFF, 0x37, 0x5F) },   // 4     (PINK)
    { "Salud",    TH_ICON_CAT_SALUD,    LV_COLOR_MAKE(0x30, 0xD1, 0x58) },   // 5     (GREEN)
    { "Ocio",     TH_ICON_CAT_OCIO,     LV_COLOR_MAKE(0x40, 0xC8, 0xE0) },   // 6     (TEAL)
    { "Finanzas", TH_ICON_CAT_FINANZAS, LV_COLOR_MAKE(0xFF, 0xD6, 0x0A) },   // 7     (YELLOW)
};

const th_category_t *theme_category(uint8_t id)
{
    if (id >= TH_CATEGORY_COUNT) id = 0;
    return &s_categories[id];
}

void theme_init(lv_display_t *disp)
{
    // Iconos dentro de texto: cada tamaño de Inter cae a un Lucide de tamaño parecido
    inter_12_medium.fallback   = &lucide_14;
    inter_14_regular.fallback  = &lucide_16;
    inter_16_semibold.fallback = &lucide_16;
    inter_20_semibold.fallback = &lucide_20;
    inter_28_bold.fallback     = &lucide_32;

    // Tema base de LVGL en modo oscuro; encima van nuestros estilos
    lv_theme_t *base = lv_theme_default_init(disp, TH_COLOR_BLUE, TH_COLOR_PURPLE, true, TH_FONT_BODY);
    lv_display_set_theme(disp, base);

    lv_style_init(&th_style_screen);
    lv_style_set_bg_color(&th_style_screen, TH_COLOR_BG);
    lv_style_set_bg_opa(&th_style_screen, LV_OPA_COVER);
    lv_style_set_text_color(&th_style_screen, TH_COLOR_TEXT);
    lv_style_set_text_font(&th_style_screen, TH_FONT_BODY);
    lv_style_set_pad_all(&th_style_screen, 0);

    lv_style_init(&th_style_card);
    lv_style_set_bg_color(&th_style_card, TH_COLOR_SURFACE);
    lv_style_set_bg_opa(&th_style_card, LV_OPA_COVER);
    lv_style_set_radius(&th_style_card, TH_RADIUS_CARD);
    lv_style_set_border_width(&th_style_card, 0);
    lv_style_set_clip_corner(&th_style_card, true);
    lv_style_set_pad_all(&th_style_card, 0);

    // Feedback táctil: escala ~96 % desde el centro y fondo un poco más claro.
    // La transición va en ambos estados para que también anime al soltar.
    static const lv_style_prop_t trans_props[] = {
        LV_STYLE_TRANSFORM_SCALE_X, LV_STYLE_TRANSFORM_SCALE_Y, LV_STYLE_BG_COLOR, 0
    };
    static lv_style_transition_dsc_t trans;
    lv_style_transition_dsc_init(&trans, trans_props, lv_anim_path_ease_out, TH_ANIM_FAST_MS, 0, NULL);

    lv_style_init(&s_style_pressable);
    lv_style_set_transform_pivot_x(&s_style_pressable, LV_PCT(50));
    lv_style_set_transform_pivot_y(&s_style_pressable, LV_PCT(50));
    lv_style_set_transition(&s_style_pressable, &trans);

    lv_style_init(&s_style_pressable_pressed);
    lv_style_set_transform_scale_x(&s_style_pressable_pressed, TH_SCALE_PRESSED);
    lv_style_set_transform_scale_y(&s_style_pressable_pressed, TH_SCALE_PRESSED);
    lv_style_set_bg_color(&s_style_pressable_pressed, TH_COLOR_SURFACE_2);
    lv_style_set_transition(&s_style_pressable_pressed, &trans);
}

void th_make_pressable(lv_obj_t *obj)
{
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_style(obj, &s_style_pressable, 0);
    lv_obj_add_style(obj, &s_style_pressable_pressed, LV_STATE_PRESSED);
}

static void anim_opa_cb(void *obj, int32_t v)
{
    lv_obj_set_style_opa(obj, (lv_opa_t)v, 0);
}

static void anim_translate_y_cb(void *obj, int32_t v)
{
    lv_obj_set_style_translate_y(obj, v, 0);
}

void th_anim_fade_in_up(lv_obj_t *obj, uint32_t delay_ms)
{
    lv_obj_set_style_opa(obj, LV_OPA_TRANSP, 0);
    lv_obj_set_style_translate_y(obj, 8, 0);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_delay(&a, delay_ms);
    lv_anim_set_duration(&a, TH_ANIM_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);

    lv_anim_set_values(&a, LV_OPA_TRANSP, LV_OPA_COVER);
    lv_anim_set_exec_cb(&a, anim_opa_cb);
    lv_anim_start(&a);

    lv_anim_set_values(&a, 8, 0);
    lv_anim_set_exec_cb(&a, anim_translate_y_cb);
    lv_anim_start(&a);
}
