#pragma once
/*
 * Navegación entre pantallas: una pila con transición lateral (iOS).
 *  - nav_push: la nueva pantalla entra desde la derecha.
 *  - nav_back: vuelve a la anterior (también deslizando a la derecha en cualquier pantalla
 *    registrada con nav_register, salvo la raíz).
 * Las pantallas se crean una vez y no se destruyen.
 */
#include "lvgl.h"

void nav_init(lv_obj_t *root);

/* Activa el gesto "deslizar a la derecha = volver" en la pantalla. */
void nav_register(lv_obj_t *scr);

void nav_push(lv_obj_t *scr);
void nav_back(void);
void nav_back_to(lv_obj_t *scr);        // vuelve hasta scr si está en la pila
lv_obj_t *nav_current(void);
