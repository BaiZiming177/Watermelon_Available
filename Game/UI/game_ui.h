#ifndef GAME_UI_H
#define GAME_UI_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Build Login / Game / Rank screens once, wire LVGL timers (never ISR).
 * Call after lv_init(), lv_port_disp_init(), lv_port_indev_init().
 */
void game_app_init(void);

#ifdef __cplusplus
}
#endif

#endif
