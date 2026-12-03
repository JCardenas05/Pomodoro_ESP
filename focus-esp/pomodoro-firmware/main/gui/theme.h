#pragma once
/*
 * Sistema de diseño de Focus_ESP: colores, tipografía, iconos, métricas y estilos compartidos
 * (estilo iOS, modo oscuro). Ver CONTEXTO.md §6. Pantallas y componentes usan estos tokens,
 * nunca colores, fuentes ni medidas sueltas.
 */
#include <stdbool.h>
#include "lvgl.h"
#include "fonts/fonts.h"

/* ---- Colores (iOS dark) ---- */
#define TH_COLOR_BG            lv_color_hex(0x000000)
#define TH_COLOR_SURFACE       lv_color_hex(0x1C1C1E)   // tarjetas y listas agrupadas
#define TH_COLOR_SURFACE_2     lv_color_hex(0x2C2C2E)   // elevado / presionado / botón secundario
#define TH_COLOR_SEPARATOR     lv_color_hex(0x38383A)
#define TH_COLOR_TEXT          lv_color_hex(0xFFFFFF)
#define TH_COLOR_TEXT_2        lv_color_hex(0x8E8E93)   // secundario
#define TH_COLOR_TEXT_3        lv_color_hex(0x48484A)   // terciario / deshabilitado

#define TH_COLOR_BLUE          lv_color_hex(0x0A84FF)   // acción, foco
#define TH_COLOR_GREEN         lv_color_hex(0x30D158)   // completado, descanso
#define TH_COLOR_ORANGE        lv_color_hex(0xFF9F0A)   // vence pronto
#define TH_COLOR_RED           lv_color_hex(0xFF453A)   // atrasado, prioridad alta
#define TH_COLOR_PURPLE        lv_color_hex(0xBF5AF2)   // trabajo profundo, pomodoro
/* Solo categorías */
#define TH_COLOR_YELLOW        lv_color_hex(0xFFD60A)
#define TH_COLOR_INDIGO        lv_color_hex(0x5E5CE6)
#define TH_COLOR_TEAL          lv_color_hex(0x40C8E0)
#define TH_COLOR_PINK          lv_color_hex(0xFF375F)

/* Opacidad de los fondos teñidos (chips, cajas de icono, pista del anillo) */
#define TH_OPA_TINT            LV_OPA_20

/* ---- Tipografía: Inter (OFL) ---- */
#define TH_FONT_CAPTION        (&inter_12_medium)     // etiquetas, chips, subtítulos
#define TH_FONT_BODY           (&inter_14_regular)    // texto general, filas
#define TH_FONT_HEADLINE       (&inter_16_semibold)   // títulos de tarjeta, botones
#define TH_FONT_TITLE          (&inter_20_semibold)
#define TH_FONT_LARGE_TITLE    (&inter_28_bold)       // título de pantalla
#define TH_FONT_TIMER          (&inter_48_digits)     // solo 0-9 y ":" (tabulares)

/* ---- Iconos: Lucide (ISC/MIT) ---- */
#define TH_FONT_ICON_SM        (&lucide_14)           // chips
#define TH_FONT_ICON           (&lucide_16)           // filas, barra de estado, botones
#define TH_FONT_ICON_MD        (&lucide_20)           // banners
#define TH_FONT_ICON_LG        (&lucide_32)           // check grande, estados vacíos

/* UTF-8 de cada icono. Mantener en sync con ICONS en tools/fonts/gen_fonts.sh.
 * Las fuentes Inter tienen como fallback la de iconos, así que también sirven dentro de un
 * texto: lv_label_set_text(l, TH_ICON_BELL " Aviso"). */
#define TH_ICON_WIFI               "\xEE\x86\xAE"   // wifi (U+E1AE)
#define TH_ICON_WIFI_OFF           "\xEE\x86\xAF"   // wifi-off (U+E1AF)
#define TH_ICON_CHECK              "\xEE\x81\xAC"   // check (U+E06C)
#define TH_ICON_CHECK_CIRCLE       "\xEE\x88\xA6"   // circle-check (U+E226)
#define TH_ICON_BELL               "\xEE\x81\x99"   // bell (U+E059)
#define TH_ICON_ALARM              "\xEE\x80\xBA"   // alarm-clock (U+E03A)
#define TH_ICON_SNOOZE             "\xEE\x87\xAE"   // alarm-clock-plus: posponer (U+E1EE)
#define TH_ICON_CLOCK              "\xEE\x82\x87"   // clock (U+E087)
#define TH_ICON_CALENDAR           "\xEE\x81\xA3"   // calendar (U+E063)
#define TH_ICON_PLAY               "\xEE\x84\xBC"   // play (U+E13C)
#define TH_ICON_PAUSE              "\xEE\x84\xAE"   // pause (U+E12E)
#define TH_ICON_CHEVRON            "\xEE\x81\xAF"   // chevron-right (U+E06F)
#define TH_ICON_BACK               "\xEE\x81\xAE"   // chevron-left (U+E06E)
#define TH_ICON_STOP               "\xEE\x85\xA7"   // square (U+E167)
#define TH_ICON_LIST               "\xEE\x93\x83"   // list-todo (U+E4C3)
#define TH_ICON_TIMER              "\xEE\x87\xA0"   // timer (U+E1E0)
#define TH_ICON_BREAK              "\xEE\x82\x96"   // coffee (U+E096)
#define TH_ICON_REFRESH            "\xEE\x85\x85"   // refresh-cw (U+E145)
#define TH_ICON_ALERT              "\xEE\x86\x93"   // triangle-alert (U+E193)
#define TH_ICON_SETTINGS           "\xEE\x85\x94"   // settings (U+E154)
#define TH_ICON_BATTERY_EMPTY      "\xEE\x81\x93"   // battery (U+E053)
#define TH_ICON_BATTERY_LOW        "\xEE\x81\x96"   // battery-low (U+E056)
#define TH_ICON_BATTERY_MEDIUM     "\xEE\x81\x97"   // battery-medium (U+E057)
#define TH_ICON_BATTERY_FULL       "\xEE\x81\x95"   // battery-full (U+E055)
#define TH_ICON_BATTERY_CHARGING   "\xEE\x81\x94"   // battery-charging (U+E054)
#define TH_ICON_BATTERY_WARNING    "\xEE\x8E\xAC"   // battery-warning (U+E3AC)
#define TH_ICON_SUN                "\xEE\x85\xB8"   // sun: brillo (U+E178)
#define TH_ICON_SUN_DIM            "\xEE\x8A\x99"   // sun-dim: atenuar (U+E299)
#define TH_ICON_MONITOR            "\xEE\x84\x9D"   // monitor: apagar pantalla (U+E11D)
#define TH_ICON_FLIP               "\xEE\x8D\xA0"   // flip-vertical-2: voltear (U+E360)
#define TH_ICON_MINUS              "\xEE\x84\x9C"   // minus (U+E11C)
#define TH_ICON_PLUS               "\xEE\x84\xBD"   // plus (U+E13D)
#define TH_ICON_THERMOMETER        "\xEE\x86\x86"   // thermometer (U+E186)
#define TH_ICON_CAT_GENERAL        "\xEE\x83\xB7"   // inbox (U+E0F7)
#define TH_ICON_CAT_ESTUDIOS       "\xEE\x88\xB4"   // graduation-cap (U+E234)
#define TH_ICON_CAT_TRABAJO        "\xEE\x81\xA2"   // briefcase (U+E062)
#define TH_ICON_CAT_HOGAR          "\xEE\x83\xB5"   // house (U+E0F5)
#define TH_ICON_CAT_PERSONAL       "\xEE\x86\x9F"   // user (U+E19F)
#define TH_ICON_CAT_SALUD          "\xEE\x8D\xAE"   // heart-pulse (U+E36E)
#define TH_ICON_CAT_OCIO           "\xEE\x83\x9F"   // gamepad-2 (U+E0DF)
#define TH_ICON_CAT_FINANZAS       "\xEE\x88\x84"   // wallet (U+E204)

/* ---- Métricas ---- */
#define TH_PAD_SCREEN          10     // margen lateral de pantalla
#define TH_PAD_CARD            12     // relleno interno de tarjetas y filas
#define TH_GAP                 8      // separación entre elementos
#define TH_RADIUS_CARD         14
#define TH_RADIUS_BUTTON       12
#define TH_RADIUS_ICON_BOX     7
#define TH_ROW_HEIGHT          44     // objetivo táctil mínimo
#define TH_BUTTON_HEIGHT       44
#define TH_ICON_BOX            28     // caja teñida del icono en filas
#define TH_NAV_HEIGHT          36     // cabecera con "volver" y título
#define TH_SCALE_PRESSED       246    // 256 = 100 %: ~96 % al tocar

/* ---- Movimiento ---- */
#define TH_ANIM_FAST_MS        150    // feedback al tocar
#define TH_ANIM_MS             250    // aparición, cambios de estado
#define TH_ANIM_SLOW_MS        450    // anillo, check

/* ---- Categorías (mismo orden que CategoryNum del backend) ---- */
typedef struct {
    const char *name;
    const char *icon;      // TH_ICON_CAT_*
    lv_color_t color;
} th_category_t;

#define TH_CATEGORY_COUNT      8
const th_category_t *theme_category(uint8_t id);   // id fuera de rango -> General

/* ---- Estilos compartidos ---- */
extern lv_style_t th_style_screen;     // fondo negro, sin padding
extern lv_style_t th_style_card;       // superficie redondeada

void theme_init(lv_display_t *disp);

/* Feedback táctil estándar: al presionar se encoge a ~96 % y el fondo pasa a SURFACE_2,
 * con transición de ida y vuelta. Hace el objeto clicable. */
void th_make_pressable(lv_obj_t *obj);

/* Utilidades de animación */
void th_anim_fade_in_up(lv_obj_t *obj, uint32_t delay_ms);   // aparece subiendo 8 px
