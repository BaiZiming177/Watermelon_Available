/**
 * @file game_controller.h
 * @brief LVGL event bridges → game_logic (no widgets created here).
 */

#ifndef GAME_CONTROLLER_H
#define GAME_CONTROLLER_H

#include "lvgl.h"
#include "game_context.h"
#include "physics_engine.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Pass pointer to this struct as `user_data` for controller callbacks */
typedef struct {
    game_context_t   *ctx;
    game_physics_t   *phys;
    lv_obj_t         *ta_player_name;
} game_controller_binding_t;

void btn_login_cb(lv_event_t *e);
void cont_play_touched_cb(lv_event_t *e);
void btn_restart_cb(lv_event_t *e);

/** LVGL timer ~15 ms: joystick aim + physical drop button (weak HAL hooks in .c). */
void game_controller_init_hw_polling(game_controller_binding_t *bind);

#ifdef __cplusplus
}
#endif

#endif /* GAME_CONTROLLER_H */
