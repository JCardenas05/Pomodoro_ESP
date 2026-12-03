#include "nav.h"
#include "esp_log.h"

#define NAV_DEPTH    6
#define NAV_ANIM_MS  280

static const char *TAG = "NAV";

static lv_obj_t *s_stack[NAV_DEPTH];
static int s_depth;

void nav_init(lv_obj_t *root)
{
    s_stack[0] = root;
    s_depth = 1;
    lv_screen_load(root);
}

lv_obj_t *nav_current(void)
{
    return s_stack[s_depth - 1];
}

void nav_push(lv_obj_t *scr)
{
    if (scr == nav_current()) return;
    if (s_depth >= NAV_DEPTH) {
        ESP_LOGW(TAG, "Pila llena, se reemplaza la pantalla actual");
        s_depth--;
    }
    s_stack[s_depth++] = scr;
    lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, NAV_ANIM_MS, 0, false);
}

void nav_back(void)
{
    if (s_depth <= 1) return;
    s_depth--;
    lv_screen_load_anim(s_stack[s_depth - 1], LV_SCR_LOAD_ANIM_MOVE_RIGHT, NAV_ANIM_MS, 0, false);
}

void nav_back_to(lv_obj_t *scr)
{
    for (int i = s_depth - 1; i >= 0; i--) {
        if (s_stack[i] == scr) {
            if (i == s_depth - 1) return;
            s_depth = i + 1;
            lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_RIGHT, NAV_ANIM_MS, 0, false);
            return;
        }
    }
}

static void gesture_cb(lv_event_t *e)
{
    lv_indev_t *indev = lv_indev_active();
    if (indev == NULL || lv_event_get_current_target(e) != nav_current()) return;
    if (lv_indev_get_gesture_dir(indev) == LV_DIR_RIGHT && s_depth > 1) {
        lv_indev_wait_release(indev);
        nav_back();
    }
}

void nav_register(lv_obj_t *scr)
{
    lv_obj_add_event_cb(scr, gesture_cb, LV_EVENT_GESTURE, NULL);
}
