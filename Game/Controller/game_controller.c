/**
 * @file game_controller.c
 * @brief Controller layer: LVGL events → Logic / Physics (no widget construction).
 *
 * Pass a pointer to game_controller_binding_t as lv_obj_add_event_cb(..., user_data).
 */

#include "game_controller.h"
#include "game_logic.h"

/* Weak HAL hooks for physical controls */
#if defined(__CC_ARM) || defined(__ARMCC_VERSION)
__weak uint16_t board_get_joystick_x(void)
{
    return 2048;
}
__weak uint16_t board_get_joystick_y(void)
{
    return 2048;
}
__weak uint8_t board_get_drop_button(void)
{
    return 0;
}
#else
__attribute__((weak)) uint16_t board_get_joystick_x(void)
{
    return 2048;
}
__attribute__((weak)) uint16_t board_get_joystick_y(void)
{
    return 2048;
}
__attribute__((weak)) uint8_t board_get_drop_button(void)
{
    return 0;
}
#endif

#define HW_JOY_CENTER     2048
#define HW_JOY_DEADZONE   200
#define HW_JOY_SENS       0.005f

static uint8_t s_hw_last_drop_btn;
static lv_timer_t *s_hw_poll_timer;

static void hw_poll_timer_cb(lv_timer_t *t)
{
    game_controller_binding_t *bind = (game_controller_binding_t *)t->user_data;
    if(bind == NULL) {
        return;
    }

    uint8_t btn = board_get_drop_button();
    if(bind->ctx == NULL || bind->phys == NULL) {
        s_hw_last_drop_btn = btn;
        return;
    }

    if(bind->ctx->state != GAME_STATE_PLAYING || !bind->phys->running || bind->phys->game_over) {
        s_hw_last_drop_btn = btn;
        return;
    }

    uint16_t jx = board_get_joystick_x();
    uint16_t jy = board_get_joystick_y();
    int dx = (int)jx - HW_JOY_CENTER;
    int dy = (int)jy - HW_JOY_CENTER;
    if(dx > -HW_JOY_DEADZONE && dx < HW_JOY_DEADZONE) {
        dx = 0;
    }
    if(dy > -HW_JOY_DEADZONE && dy < HW_JOY_DEADZONE) {
        dy = 0;
    }

    float aim_x = bind->phys->aim_x + (float)dx * HW_JOY_SENS;
    float aim_y = bind->phys->aim_y + (float)dy * HW_JOY_SENS;
    game_physics_set_aim_xy(bind->phys, aim_x, aim_y);

    if(s_hw_last_drop_btn == 0U && btn != 0U) {
        (void)game_logic_commit_drop(bind->ctx, bind->phys->aim_x, bind->phys->aim_y);
    }
    s_hw_last_drop_btn = btn;
}

void game_controller_init_hw_polling(game_controller_binding_t *bind)
{
    if(bind == NULL) {
        return;
    }
    if(s_hw_poll_timer != NULL) {
        lv_timer_del(s_hw_poll_timer);
        s_hw_poll_timer = NULL;
    }
    s_hw_poll_timer = lv_timer_create(hw_poll_timer_cb, 15, bind);
}

static void play_area_local_x(lv_obj_t *cont, lv_indev_t *indev, float *out_x)
{
    lv_point_t pt;
    lv_indev_get_point(indev, &pt);
    lv_area_t a;
    lv_obj_get_coords(cont, &a);
    *out_x = (float)(pt.x - a.x1);
}

void btn_login_cb(lv_event_t *e)
{
    if(lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }

    game_controller_binding_t *bind = lv_event_get_user_data(e);
    if(bind == NULL || bind->ctx == NULL || bind->phys == NULL) {
        return;
    }

    game_logic_register_physics(bind->phys);

    const char *name = "";
    if(bind->ta_player_name != NULL) {
        name = lv_textarea_get_text(bind->ta_player_name);
    }
    if(name == NULL || name[0] == '\0') {
        /* UI layer should show hint; controller only validates */
        return;
    }

    game_start_new_session(bind->ctx, name);
}

void cont_play_touched_cb(lv_event_t *e)
{
    game_controller_binding_t *bind = lv_event_get_user_data(e);
    if(bind == NULL || bind->ctx == NULL || bind->phys == NULL) {
        return;
    }

    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t *cont = lv_event_get_target(e);
    lv_indev_t *indev = lv_indev_get_act();
    if(indev == NULL) {
        return;
    }

    if(code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) {
        float lx = 0.0f;
        play_area_local_x(cont, indev, &lx);
        game_physics_set_aim_xy(bind->phys, lx, bind->phys->aim_y);
        return;
    }

    if(code == LV_EVENT_RELEASED) {
        float lx = 0.0f;
        play_area_local_x(cont, indev, &lx);
        (void)game_logic_commit_drop(bind->ctx, lx, bind->phys->aim_y);
    }
}

void btn_restart_cb(lv_event_t *e)
{
    if(lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }

    game_controller_binding_t *bind = lv_event_get_user_data(e);
    if(bind == NULL || bind->ctx == NULL || bind->phys == NULL) {
        return;
    }

    game_logic_register_physics(bind->phys);
    game_logic_restart_round(bind->ctx);
}
