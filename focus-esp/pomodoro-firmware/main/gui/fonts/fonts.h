#pragma once
/*
 * Fuentes generadas por tools/fonts/gen_fonts.sh (no editar los .c a mano).
 * Inter (SIL OFL 1.1) y Lucide (ISC/MIT); licencias en esta carpeta.
 *
 * Se declaran sin const: con LVGL 9 lv_font_conv genera `lv_font_t` mutable, y theme_init()
 * les asigna como fallback la fuente de iconos para poder mezclar icono y texto en un label.
 * Usar siempre los TH_FONT_* de theme.h, no estos nombres.
 */
#include "lvgl.h"

/* Texto: ASCII + Latin-1 + – — ‘ ’ “ ” • … € */
extern lv_font_t inter_12_medium;
extern lv_font_t inter_14_regular;
extern lv_font_t inter_16_semibold;
extern lv_font_t inter_20_semibold;
extern lv_font_t inter_28_bold;
/* Temporizador: solo 0-9 (tabulares) y ":" */
extern lv_font_t inter_48_digits;

/* Iconos Lucide (ver TH_ICON_* en theme.h) */
extern lv_font_t lucide_14;
extern lv_font_t lucide_16;
extern lv_font_t lucide_20;
extern lv_font_t lucide_32;
