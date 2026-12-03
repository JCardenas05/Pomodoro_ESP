#include "power.h"
#include <stdlib.h>
#include "lvgl.h"
#include "esp_log.h"
#include "ST7789.h"
#include "LVGL_Driver/LVGL_Driver.h"
#include "system/battery.h"
#include "system/imu.h"
#include "settings.h"
#include "screens/screens.h"
#include "components/components.h"

static const char *TAG = "POWER";

#define POLL_MS            200
#define BATTERY_EVERY_MS   30000
#define DIM_LEVEL          8        // % de luz atenuada
#define FADE_MS            400
#define NO_BATTERY_MV      2500     // por debajo: sin batería conectada (solo USB)

typedef enum { SCREEN_ON, SCREEN_DIM, SCREEN_OFF } screen_state_t;

static screen_state_t s_state = SCREEN_ON;
static int s_level;                  // % de luz aplicado
static bool s_imu_ok;
static bool s_face_down;
static bool s_paused_by_flip;
static bool s_swallow_touch;         // el toque que despertó la pantalla no llega a la UI
static uint32_t s_battery_elapsed = BATTERY_EVERY_MS;
static int s_bat_mv, s_bat_pct;

static void level_anim_cb(void *var, int32_t v)
{
    s_level = v;
    BK_Light((uint8_t)v);
}

static void set_level(int target, bool fade)
{
    lv_anim_delete(&s_level, level_anim_cb);
    if (!fade || target == s_level) {
        level_anim_cb(&s_level, target);
        return;
    }
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, &s_level);
    lv_anim_set_exec_cb(&a, level_anim_cb);
    lv_anim_set_values(&a, s_level, target);
    lv_anim_set_duration(&a, FADE_MS);
    lv_anim_start(&a);
}

static void set_state(screen_state_t state)
{
    if (state == s_state) return;
    static const char *const names[] = { "encendida", "atenuada", "apagada" };
    ESP_LOGI(TAG, "Pantalla %s", names[state]);
    s_state = state;
    int target = state == SCREEN_ON ? settings_get()->brightness
               : state == SCREEN_DIM ? DIM_LEVEL : 0;
    // encender es inmediato (respuesta al toque); atenuar y apagar, con fundido
    set_level(target, state != SCREEN_ON);
}

void power_wake(void)
{
    lv_display_trigger_activity(NULL);
    if (!s_face_down) set_state(SCREEN_ON);
}

bool power_screen_off(void)
{
    return s_state == SCREEN_OFF;
}

void power_settings_changed(void)
{
    if (s_state == SCREEN_ON) set_level(settings_get()->brightness, false);
}

void power_battery(int *mv, int *percent)
{
    if (mv) *mv = s_bat_mv;
    if (percent) *percent = s_bat_pct;
}

/* lvgl_task, en cada lectura del touch */
static bool touch_filter(bool pressed)
{
    if (!pressed) {
        bool swallowed = s_swallow_touch;
        s_swallow_touch = false;
        return swallowed;
    }
    if (s_swallow_touch) return true;
    if (s_state == SCREEN_OFF && !s_face_down) {
        s_swallow_touch = true;
        power_wake();
        return true;
    }
    return false;    // atenuada: el toque la enciende y además llega a la UI
}

static void handle_flip(void)
{
    bool down = imu_poll_face_down();
    if (down == s_face_down) return;
    s_face_down = down;
    pomodoro_state_t st = pomodoro_get_state();
    if (down) {
        if (scr_focus_is_running()) {
            pomodoro_pause();
            s_paused_by_flip = true;
            ESP_LOGI(TAG, "Boca abajo: enfoque en pausa");
        }
        set_state(SCREEN_OFF);
    } else {
        power_wake();
        if (s_paused_by_flip && st == P_STATE_PAUSED) {
            pomodoro_resume();
            ui_toast_show(TH_ICON_PLAY, TH_COLOR_PURPLE, "Enfoque reanudado");
        }
        s_paused_by_flip = false;
    }
}

static void read_battery(void)
{
    int mv = battery_read_mv();
    if (mv < NO_BATTERY_MV) mv = 0;
    int pct = mv ? battery_percent(mv) : 0;
    if (mv != 0 && (s_bat_mv == 0 || abs(pct - s_bat_pct) >= 1)) {
        ESP_LOGI(TAG, "Batería %d mV (%d %%)", mv, pct);
    }
    s_bat_mv = mv;
    s_bat_pct = pct;
    scr_today_set_battery(mv, pct);
}

static void poll_cb(lv_timer_t *t)
{
    const settings_t *cfg = settings_get();

    if (s_imu_ok && cfg->flip_to_pause) handle_flip();
    else if (s_face_down) { s_face_down = false; power_wake(); }

    if (!s_face_down) {
        uint32_t idle_s = lv_display_get_inactive_time(NULL) / 1000;
        screen_state_t target = SCREEN_ON;
        if (cfg->off_after_s && idle_s >= cfg->off_after_s && !scr_focus_is_running()) target = SCREEN_OFF;
        else if (cfg->dim_after_s && idle_s >= cfg->dim_after_s) target = SCREEN_DIM;
        // apagada solo se enciende con un toque o con power_wake
        if (s_state != SCREEN_OFF) set_state(target);
    }

    s_battery_elapsed += POLL_MS;
    if (s_battery_elapsed >= BATTERY_EVERY_MS) {
        s_battery_elapsed = 0;
        read_battery();
    }
}

void power_init(void)
{
    battery_init();
    s_imu_ok = imu_init(LVGL_get_i2c_bus()) == ESP_OK;
    if (s_imu_ok) {
        float x, y, z;
        if (imu_read_accel(&x, &y, &z)) ESP_LOGI(TAG, "IMU: x %.2f, y %.2f, z %.2f g", x, y, z);
    }
    LVGL_set_touch_filter(touch_filter);
    lv_display_trigger_activity(NULL);
    set_level(settings_get()->brightness, false);
    lv_timer_create(poll_cb, POLL_MS, NULL);
}
