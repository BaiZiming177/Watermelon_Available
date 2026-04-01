#include "game_ui.h"
#include "drivers.h"
#include "physics_engine.h"
#include "game_logic.h"
#include "game_controller.h"
#include "../Storage/game_data_storage.h"
#include "read_file_to_array.h"
#include "lv_port_disp_template.h"
#include "lv_port_indev_template.h"

#include <stdio.h>
#include <string.h>

/* SD asset: LE uint16 w, uint16 h, then w*h RGB565 (LV_COLOR_DEPTH 16) */
#define FRUIT_ASSET_MAX_W     128U
#define FRUIT_ASSET_MAX_H     128U
#define FRUIT_ASSET_MAX_BYTES (4U + FRUIT_ASSET_MAX_W * FRUIT_ASSET_MAX_H * 2U)
#define FRUIT_POS_EPS_PX      1.0f
#define UI_SYNC_PERIOD_MS     33U

typedef struct {
    game_physics_t   phys;
    game_context_t   game_ctx;
    lv_obj_t        *scr_login;
    lv_obj_t        *scr_game;
    lv_obj_t        *scr_rank;
    lv_obj_t        *ta_name;
    lv_obj_t        *kb_login;
    lv_obj_t        *btn_start;
    lv_obj_t        *btn_rank;
    lv_obj_t        *lbl_login_err;
    lv_obj_t        *cont_play;
    lv_obj_t        *cont_preview;
    lv_obj_t        *label_next;
    lv_obj_t        *img_next;
    lv_obj_t        *label_max_record;
    lv_obj_t        *img_max_record;
    lv_obj_t        *img_current;
    lv_obj_t        *lbl_score;
    lv_obj_t        *lbl_game_msg;
    lv_obj_t        *fruit_imgs[GAME_PHYS_MAX_ENTITIES];
    lv_img_dsc_t fruit_dsc[GAME_FRUIT_LEVELS];
    uint8_t *fruit_pixels[GAME_FRUIT_LEVELS];
    uint8_t asset_loaded[GAME_FRUIT_LEVELS];
    uint8_t *placeholder_buf;
    lv_img_dsc_t placeholder_dsc;
    uint8_t placeholder_ready;
    lv_timer_t *timer_phys;
    lv_timer_t *timer_ui;
    game_controller_binding_t ctrl_bind;
    lv_coord_t last_img_x[GAME_PHYS_MAX_ENTITIES];
    lv_coord_t last_img_y[GAME_PHYS_MAX_ENTITIES];
    uint8_t last_active[GAME_PHYS_MAX_ENTITIES];
    uint8_t msg_game_over_shown;
    lv_obj_t        *cont_rank_list;
} game_app_t;

static game_app_t g_app;

static void build_placeholder_32(lv_img_dsc_t *dsc, uint8_t *buf, lv_color_t fill)
{
    uint16_t w = 32;
    uint16_t h = 32;
    buf[0] = (uint8_t)(w & 0xFFu);
    buf[1] = (uint8_t)(w >> 8);
    buf[2] = (uint8_t)(h & 0xFFu);
    buf[3] = (uint8_t)(h >> 8);
    uint16_t c = fill.full;
    uint8_t *pix = buf + 4;
    for(uint32_t i = 0; i < (uint32_t)w * (uint32_t)h; i++) {
        pix[i * 2u] = (uint8_t)(c & 0xFFu);
        pix[i * 2u + 1u] = (uint8_t)(c >> 8);
    }
    memset(dsc, 0, sizeof(*dsc));
    dsc->header.w = w;
    dsc->header.h = h;
    dsc->header.cf = LV_IMG_CF_TRUE_COLOR;
    dsc->data_size = (uint32_t)w * (uint32_t)h * sizeof(lv_color_t);
    dsc->data = buf + 4;
}

static int load_fruit_asset(unsigned idx, lv_img_dsc_t *dsc, uint8_t **pix_out)
{
    char path[24];
    snprintf(path, sizeof(path), "0:/fruit_%02u.bin", (unsigned)idx);
    uint8_t *buf = (uint8_t *)sdram_malloc(FRUIT_ASSET_MAX_BYTES);
    if(buf == NULL) {
        return -1;
    }
    int n = read_file_to_array(path, buf, FRUIT_ASSET_MAX_BYTES);
    if(n < 6) {
        sdram_free(buf);
        return -1;
    }
    uint16_t w = (uint16_t)buf[0] | ((uint16_t)buf[1] << 8);
    uint16_t h = (uint16_t)buf[2] | ((uint16_t)buf[3] << 8);
    if(w == 0 || h == 0 || w > FRUIT_ASSET_MAX_W || h > FRUIT_ASSET_MAX_H) {
        sdram_free(buf);
        return -1;
    }
    uint32_t need = 4u + (uint32_t)w * (uint32_t)h * 2u;
    if((uint32_t)n < need) {
        sdram_free(buf);
        return -1;
    }
    memset(dsc, 0, sizeof(*dsc));
    dsc->header.w = w;
    dsc->header.h = h;
    dsc->header.cf = LV_IMG_CF_TRUE_COLOR;
    dsc->data_size = (uint32_t)w * (uint32_t)h * sizeof(lv_color_t);
    dsc->data = buf + 4;
    *pix_out = buf;
    return 0;
}

static lv_img_dsc_t *dsc_for_level(game_app_t *app, uint8_t level)
{
    if(level >= GAME_FRUIT_LEVELS) {
        level = GAME_FRUIT_LEVELS - 1U;
    }
    if(app->asset_loaded[level]) {
        return &app->fruit_dsc[level];
    }
    if(!app->placeholder_ready) {
        return NULL;
    }
    return &app->placeholder_dsc;
}

static void game_stop_timers(game_app_t *app)
{
    if(app->timer_phys != NULL) {
        lv_timer_del(app->timer_phys);
        app->timer_phys = NULL;
    }
    if(app->timer_ui != NULL) {
        lv_timer_del(app->timer_ui);
        app->timer_ui = NULL;
    }
}

static void game_ui_sync(game_app_t *app);

static void game_ui_refresh_rank_screen(game_app_t *app)
{
    if(app == NULL || app->cont_rank_list == NULL) {
        return;
    }

    lv_obj_clean(app->cont_rank_list);

    for(unsigned i = 0; i < GAME_RANK_NUM_RECORDS; i++) {
        char line[96];
        snprintf(line, sizeof(line), "%u. %s - %lu", i + 1u, app->game_ctx.rank_list[i].name,
                 (unsigned long)app->game_ctx.rank_list[i].score);
        lv_obj_t *row = lv_label_create(app->cont_rank_list);
        lv_label_set_text(row, line);
        lv_obj_align(row, LV_ALIGN_TOP_LEFT, 12, (lv_coord_t)(12 + (lv_coord_t)i * 44));
    }
}

static void cb_timer_phys(lv_timer_t *t)
{
    game_app_t *app = (game_app_t *)t->user_data;
    game_physics_step(&app->phys, (float)GAME_PHYS_STEP_MS / 1000.0f);
}

static void cb_timer_ui(lv_timer_t *t)
{
    game_app_t *app = (game_app_t *)t->user_data;
    game_ui_sync(app);
}

static void play_area_event_cb(lv_event_t *e)
{
    game_app_t *app = lv_event_get_user_data(e);
    lv_event_code_t code = lv_event_get_code(e);
    if(app->game_ctx.state != GAME_STATE_PLAYING) {
        return;
    }
    if(!app->phys.running || app->phys.game_over) {
        return;
    }

    lv_indev_t *indev = lv_indev_get_act();
    if(indev == NULL) {
        return;
    }

    lv_point_t pt;
    lv_indev_get_point(indev, &pt);
    lv_area_t a;
    lv_obj_get_coords(app->cont_play, &a);
    float lx = (float)(pt.x - a.x1);
    float ly = (float)(pt.y - a.y1);

    if(code == LV_EVENT_PRESSING || code == LV_EVENT_PRESSED) {
        game_physics_set_aim_xy(&app->phys, lx, ly);
    } else if(code == LV_EVENT_RELEASED) {
        game_physics_set_aim_xy(&app->phys, lx, ly);
        (void)game_logic_commit_drop(&app->game_ctx, lx, ly);
    }
}

static void game_ui_sync(game_app_t *app)
{
    static char sbuf[48];

    if(app->phys.game_over && app->game_ctx.state == GAME_STATE_PLAYING) {
        game_trigger_gameover(&app->game_ctx);
    }

    snprintf(sbuf, sizeof(sbuf), "Score: %lu", (unsigned long)app->phys.score);
    lv_label_set_text(app->lbl_score, sbuf);

    /* Next-drop preview + aim ghost: descriptors live in SDRAM (fruit_dsc / placeholder_dsc) */
    if(app->game_ctx.state == GAME_STATE_PLAYING && !app->phys.game_over) {
        lv_obj_clear_flag(app->cont_preview, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(app->label_next, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(app->img_next, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(app->label_max_record, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(app->img_max_record, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(app->img_current, LV_OBJ_FLAG_HIDDEN);

        uint8_t next_lv = app->game_ctx.next_fruit.level;
        uint8_t preview_lv = app->phys.max_level_ever;
        uint8_t cur_lv = app->game_ctx.current_fruit.level;
        if(next_lv >= GAME_FRUIT_LEVELS) {
            next_lv = GAME_FRUIT_LEVELS - 1U;
        }
        if(preview_lv >= GAME_FRUIT_LEVELS) {
            preview_lv = GAME_FRUIT_LEVELS - 1U;
        }
        if(cur_lv >= GAME_FRUIT_LEVELS) {
            cur_lv = GAME_FRUIT_LEVELS - 1U;
        }

        lv_img_dsc_t *dsc_next = dsc_for_level(app, next_lv);
        if(dsc_next != NULL) {
            lv_img_set_src(app->img_next, dsc_next);
            lv_coord_t img_w = dsc_next->header.w;
            lv_coord_t img_h = dsc_next->header.h;
            if(img_w > 0 && img_h > 0) {
                float r_next = game_physics_level_radius(next_lv);
                lv_obj_set_size(app->img_next, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
                lv_img_set_pivot(app->img_next, img_w / 2, img_h / 2);
                uint16_t zoom_val_next = (uint16_t)((r_next * 2.0f * 256.0f) / (float)img_w);
                lv_img_set_zoom(app->img_next, zoom_val_next);
            }
        }
        lv_obj_align_to(app->img_next, app->label_next, LV_ALIGN_OUT_BOTTOM_MID, 0, 6);
        lv_obj_align_to(app->label_max_record, app->img_next, LV_ALIGN_OUT_BOTTOM_MID, 0, 130);

        lv_img_dsc_t *dsc_max = dsc_for_level(app, preview_lv);
        if(dsc_max != NULL) {
            lv_img_set_src(app->img_max_record, dsc_max);
            lv_coord_t img_w = dsc_max->header.w;
            lv_coord_t img_h = dsc_max->header.h;
            if(img_w > 0 && img_h > 0) {
                float r_max = game_physics_level_radius(preview_lv);
                lv_obj_set_size(app->img_max_record, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
                lv_img_set_pivot(app->img_max_record, img_w / 2, img_h / 2);
                uint16_t zoom_val_max = (uint16_t)((r_max * 2.0f * 256.0f) / (float)img_w);
                lv_img_set_zoom(app->img_max_record, zoom_val_max);
            }
        }
        lv_obj_align_to(app->img_max_record, app->label_max_record, LV_ALIGN_OUT_BOTTOM_MID, 0, 6);

        lv_img_dsc_t *dsc_cur = dsc_for_level(app, cur_lv);
        if(dsc_cur != NULL) {
            lv_img_set_src(app->img_current, dsc_cur);
            lv_coord_t img_w = dsc_cur->header.w;
            lv_coord_t img_h = dsc_cur->header.h;
            if(img_w > 0 && img_h > 0) {
                float r_cur = game_physics_level_radius(cur_lv);
                lv_obj_set_size(app->img_current, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
                lv_img_set_pivot(app->img_current, img_w / 2, img_h / 2);
                uint16_t zoom_val_cur = (uint16_t)((r_cur * 2.0f * 256.0f) / (float)img_w);
                lv_img_set_zoom(app->img_current, zoom_val_cur);

                float center_x = app->phys.aim_x;
                float center_y = app->phys.aim_y;
                lv_coord_t draw_x = (lv_coord_t)(center_x - (img_w / 2.0f));
                lv_coord_t draw_y = (lv_coord_t)(center_y - (img_h / 2.0f));
                lv_obj_set_pos(app->img_current, draw_x, draw_y);
            }
        }
        lv_obj_move_foreground(app->img_current);
    } else {
        lv_obj_add_flag(app->cont_preview, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(app->label_next, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(app->img_next, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(app->label_max_record, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(app->img_max_record, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(app->img_current, LV_OBJ_FLAG_HIDDEN);
    }

    if(app->phys.game_over && !app->msg_game_over_shown) {
        app->msg_game_over_shown = 1;
        lv_label_set_text(app->lbl_game_msg, "Game Over - tap Menu");
        lv_obj_clear_flag(app->lbl_game_msg, LV_OBJ_FLAG_HIDDEN);
    }

    for(uint32_t i = 0; i < GAME_PHYS_MAX_ENTITIES; i++) {
        game_fruit_entity_t *ent = &app->phys.phys_world.entities[i];
        lv_obj_t *im = app->fruit_imgs[i];
        if(!ent->is_active) {
            if(app->last_active[i]) {
                lv_obj_add_flag(im, LV_OBJ_FLAG_HIDDEN);
            }
            app->last_active[i] = 0;
            continue;
        }

        lv_img_dsc_t *dsc = dsc_for_level(app, ent->level);
        if(dsc != NULL) {
            lv_img_set_src(im, dsc);
            lv_coord_t img_w = dsc->header.w;
            lv_coord_t img_h = dsc->header.h;
            if(img_w > 0 && img_h > 0) {
                float r = ent->radius;
                lv_obj_set_size(im, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
                lv_img_set_pivot(im, img_w / 2, img_h / 2);
                uint16_t zoom_val = (uint16_t)((r * 2.0f * 256.0f) / (float)img_w);
                lv_img_set_zoom(im, zoom_val);

                float center_x = ent->x;
                float center_y = ent->y;
                lv_coord_t draw_x = (lv_coord_t)(center_x - (img_w / 2.0f));
                lv_coord_t draw_y = (lv_coord_t)(center_y - (img_h / 2.0f));
                if(!app->last_active[i] ||
                   (fabsf((float)(draw_x - app->last_img_x[i])) >= FRUIT_POS_EPS_PX) ||
                   (fabsf((float)(draw_y - app->last_img_y[i])) >= FRUIT_POS_EPS_PX)) {
                    lv_obj_set_pos(im, draw_x, draw_y);
                    app->last_img_x[i] = draw_x;
                    app->last_img_y[i] = draw_y;
                }
            }
        }
        lv_obj_clear_flag(im, LV_OBJ_FLAG_HIDDEN);
        app->last_active[i] = 1;
    }
}

static void ensure_placeholder(game_app_t *app)
{
    if(app->placeholder_ready) {
        return;
    }
    app->placeholder_buf = (uint8_t *)sdram_malloc(4u + 32u * 32u * 2u);
    if(app->placeholder_buf == NULL) {
        return;
    }
    build_placeholder_32(&app->placeholder_dsc, app->placeholder_buf, lv_color_hex(0xE91E63));
    app->placeholder_ready = 1;
}

static int load_all_fruits(game_app_t *app)
{
    ensure_placeholder(app);
    memset(app->asset_loaded, 0, sizeof(app->asset_loaded));
    memset(app->fruit_pixels, 0, sizeof(app->fruit_pixels));
    for(unsigned i = 0; i < GAME_FRUIT_LEVELS; i++) {
        if(load_fruit_asset(i, &app->fruit_dsc[i], &app->fruit_pixels[i]) == 0) {
            app->asset_loaded[i] = 1;
        }
    }
    unsigned ok = 0;
    for(unsigned i = 0; i < GAME_FRUIT_LEVELS; i++) {
        if(app->asset_loaded[i]) {
            ok++;
        }
    }
    return (ok > 0 || app->placeholder_ready) ? 0 : -1;
}

static void free_fruit_assets(game_app_t *app)
{
    for(unsigned i = 0; i < GAME_FRUIT_LEVELS; i++) {
        if(app->fruit_pixels[i] != NULL) {
            sdram_free(app->fruit_pixels[i]);
            app->fruit_pixels[i] = NULL;
        }
        app->asset_loaded[i] = 0;
    }
    if(app->placeholder_buf != NULL) {
        sdram_free(app->placeholder_buf);
        app->placeholder_buf = NULL;
    }
    app->placeholder_ready = 0;
}

static void btn_start_cb(lv_event_t *e)
{
    game_app_t *app = lv_event_get_user_data(e);
    const char *name = lv_textarea_get_text(app->ta_name);
    if(name == NULL || name[0] == '\0') {
        lv_label_set_text(app->lbl_login_err, "Enter name");
        lv_obj_clear_flag(app->lbl_login_err, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_add_flag(app->lbl_login_err, LV_OBJ_FLAG_HIDDEN);

    free_fruit_assets(app);
    if(load_all_fruits(app) != 0) {
        lv_label_set_text(app->lbl_login_err, "SD assets missing");
        lv_obj_clear_flag(app->lbl_login_err, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    game_stop_timers(app);
    /* Playfield geometry must match lv_obj layout below (physics width 850; 850–1024 for NEXT/MAX UI) */
    const float px = 0.0f;
    const float py = 88.0f;
    const float pw = 850.0f;
    const float ph = 420.0f;
    game_physics_init(&app->phys, px, py, pw, ph);
    game_logic_register_physics(&app->phys);
    game_start_new_session(&app->game_ctx, name);
    app->ctrl_bind.ctx = &app->game_ctx;
    app->ctrl_bind.phys = &app->phys;
    app->ctrl_bind.ta_player_name = app->ta_name;
    game_controller_init_hw_polling(&app->ctrl_bind);
    app->msg_game_over_shown = 0;
    memset(app->last_active, 0, sizeof(app->last_active));

    lv_label_set_text(app->lbl_game_msg, "");
    lv_obj_add_flag(app->lbl_game_msg, LV_OBJ_FLAG_HIDDEN);

    lv_scr_load(app->scr_game);

    app->timer_phys = lv_timer_create(cb_timer_phys, GAME_PHYS_STEP_MS, app);
    app->timer_ui = lv_timer_create(cb_timer_ui, UI_SYNC_PERIOD_MS, app);
}

static void btn_to_rank_cb(lv_event_t *e)
{
    game_app_t *app = lv_event_get_user_data(e);
    (void)lv_event_get_target(e);
    game_storage_load_rank(&app->game_ctx);
    game_ui_refresh_rank_screen(app);
    lv_scr_load(app->scr_rank);
}

static void btn_rank_back_cb(lv_event_t *e)
{
    game_app_t *app = lv_event_get_user_data(e);
    lv_scr_load(app->scr_login);
}

static void btn_game_menu_cb(lv_event_t *e)
{
    game_app_t *app = lv_event_get_user_data(e);
    game_stop_timers(app);
    game_set_state_login(&app->game_ctx);
    app->phys.running = 0;
    free_fruit_assets(app);
    lv_scr_load(app->scr_login);
}

static void btn_restart_cb(lv_event_t *e)
{
    game_app_t *app = lv_event_get_user_data(e);
    if(app == NULL) {
        return;
    }

    game_logic_restart_round(&app->game_ctx);

    for(uint32_t i = 0; i < GAME_PHYS_MAX_ENTITIES; i++) {
        lv_obj_add_flag(app->fruit_imgs[i], LV_OBJ_FLAG_HIDDEN);
    }

    lv_obj_add_flag(app->lbl_game_msg, LV_OBJ_FLAG_HIDDEN);

    lv_scr_load(app->scr_game);
    lv_refr_now(NULL);
}

void game_app_init(void)
{
    game_app_t *app = &g_app;
    memset(app, 0, sizeof(*app));
    game_context_init(&app->game_ctx);

    app->scr_login = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(app->scr_login, lv_color_hex(0x1565C0), 0);
    lv_obj_t *lbl_t = lv_label_create(app->scr_login);
    lv_label_set_text(lbl_t, "Synthetic Big Watermelon");
    lv_obj_align(lbl_t, LV_ALIGN_TOP_MID, 0, 20);

    app->ta_name = lv_textarea_create(app->scr_login);
    lv_obj_set_size(app->ta_name, 280, 48);
    lv_obj_align(app->ta_name, LV_ALIGN_TOP_MID, 0, 50);
    lv_textarea_set_placeholder_text(app->ta_name, "Player name");
    lv_textarea_set_one_line(app->ta_name, true);

    app->lbl_login_err = lv_label_create(app->scr_login);
    lv_label_set_text(app->lbl_login_err, "");
    lv_obj_set_style_text_color(app->lbl_login_err, lv_color_hex(0xFFEB3B), 0);
    lv_obj_align(app->lbl_login_err, LV_ALIGN_TOP_MID, 0, 110);
    lv_obj_add_flag(app->lbl_login_err, LV_OBJ_FLAG_HIDDEN);

    app->btn_start = lv_btn_create(app->scr_login);
    lv_obj_set_size(app->btn_start, 160, 44);
    lv_obj_align(app->btn_start, LV_ALIGN_TOP_MID, -100, 150);
    lv_obj_t *lb = lv_label_create(app->btn_start);
    lv_label_set_text(lb, "Start");
    lv_obj_center(lb);
    lv_obj_add_event_cb(app->btn_start, btn_start_cb, LV_EVENT_CLICKED, app);

    app->btn_rank = lv_btn_create(app->scr_login);
    lv_obj_set_size(app->btn_rank, 160, 44);
    lv_obj_align(app->btn_rank, LV_ALIGN_TOP_MID, 100, 150);
    lb = lv_label_create(app->btn_rank);
    lv_label_set_text(lb, "Rank");
    lv_obj_center(lb);
    lv_obj_add_event_cb(app->btn_rank, btn_to_rank_cb, LV_EVENT_CLICKED, app);

    app->kb_login = lv_keyboard_create(app->scr_login);
    lv_keyboard_set_textarea(app->kb_login, app->ta_name);
    lv_obj_align(app->kb_login, LV_ALIGN_BOTTOM_MID, 0, 0);

    /* --- Game screen --- */
    app->scr_game = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(app->scr_game, lv_color_hex(0x0D47A1), 0);

    app->lbl_score = lv_label_create(app->scr_game);
    lv_label_set_text(app->lbl_score, "Score: 0");
    lv_obj_align(app->lbl_score, LV_ALIGN_TOP_LEFT, 20, 12);

    lv_obj_t *btn_m = lv_btn_create(app->scr_game);
    lv_obj_set_size(btn_m, 100, 40);
    lv_obj_align(btn_m, LV_ALIGN_TOP_RIGHT, -20, 8);
    lb = lv_label_create(btn_m);
    lv_label_set_text(lb, "Menu");
    lv_obj_center(lb);
    lv_obj_add_event_cb(btn_m, btn_game_menu_cb, LV_EVENT_CLICKED, app);

    lv_obj_t *btn_rs = lv_btn_create(app->scr_game);
    lv_obj_set_size(btn_rs, 100, 40);
    lv_obj_align(btn_rs, LV_ALIGN_TOP_RIGHT, -140, 8);
    lb = lv_label_create(btn_rs);
    lv_label_set_text(lb, "Restart");
    lv_obj_center(lb);
    lv_obj_add_event_cb(btn_rs, btn_restart_cb, LV_EVENT_CLICKED, app);

    app->cont_play = lv_obj_create(app->scr_game);
    lv_obj_set_size(app->cont_play, 850, 540);
    lv_obj_align(app->cont_play, LV_ALIGN_BOTTOM_LEFT, 0, -10);
    lv_obj_set_style_bg_color(app->cont_play, lv_color_hex(0xFFF8E1), 0);
    lv_obj_set_style_border_color(app->cont_play, lv_color_hex(0x5D4037), 0);
    lv_obj_set_style_border_width(app->cont_play, 4, 0);
    lv_obj_add_flag(app->cont_play, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(app->cont_play, play_area_event_cb, LV_EVENT_ALL, app);

    app->lbl_game_msg = lv_label_create(app->scr_game);
    lv_label_set_text(app->lbl_game_msg, "");
    lv_obj_set_style_bg_opa(app->lbl_game_msg, LV_OPA_70, 0);
    lv_obj_set_style_bg_color(app->lbl_game_msg, lv_color_hex(0x000000), 0);
    lv_obj_set_style_text_color(app->lbl_game_msg, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(app->lbl_game_msg, LV_ALIGN_CENTER, 0, 0);
    lv_obj_add_flag(app->lbl_game_msg, LV_OBJ_FLAG_HIDDEN);

    app->cont_preview = lv_obj_create(app->scr_game);
    lv_obj_set_size(app->cont_preview, 174, 400);
    lv_obj_align(app->cont_preview, LV_ALIGN_TOP_RIGHT, 0, 88);
    lv_obj_set_style_bg_opa(app->cont_preview, LV_OPA_40, 0);
    lv_obj_set_style_bg_color(app->cont_preview, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(app->cont_preview, 2, 0);
    lv_obj_set_style_border_color(app->cont_preview, lv_color_hex(0x5D4037), 0);
    lv_obj_set_style_pad_all(app->cont_preview, 8, 0);
    lv_obj_clear_flag(app->cont_preview, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(app->cont_preview, LV_OBJ_FLAG_HIDDEN);

    app->label_next = lv_label_create(app->cont_preview);
    lv_label_set_text(app->label_next, "NEXT");
    lv_obj_align(app->label_next, LV_ALIGN_TOP_MID, 0, 4);

    app->img_next = lv_img_create(app->cont_preview);
    lv_obj_add_flag(app->img_next, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_align_to(app->img_next, app->label_next, LV_ALIGN_OUT_BOTTOM_MID, 0, 6);
    lv_obj_add_flag(app->img_next, LV_OBJ_FLAG_HIDDEN);

    app->label_max_record = lv_label_create(app->cont_preview);
    lv_label_set_text(app->label_max_record, "MAX");
    lv_obj_align_to(app->label_max_record, app->img_next, LV_ALIGN_OUT_BOTTOM_MID, 0, 130);
    lv_obj_add_flag(app->label_max_record, LV_OBJ_FLAG_HIDDEN);

    app->img_max_record = lv_img_create(app->cont_preview);
    lv_obj_add_flag(app->img_max_record, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_align_to(app->img_max_record, app->label_max_record, LV_ALIGN_OUT_BOTTOM_MID, 0, 6);
    lv_obj_add_flag(app->img_max_record, LV_OBJ_FLAG_HIDDEN);

    app->img_current = lv_img_create(app->cont_play);
    lv_obj_add_flag(app->img_current, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_add_flag(app->img_current, LV_OBJ_FLAG_HIDDEN);

    for(uint32_t i = 0; i < GAME_PHYS_MAX_ENTITIES; i++) {
        app->fruit_imgs[i] = lv_img_create(app->cont_play);
        lv_obj_add_flag(app->fruit_imgs[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(app->fruit_imgs[i], LV_OBJ_FLAG_IGNORE_LAYOUT);
    }
    lv_obj_move_foreground(app->img_current);

    /* --- Rank screen --- */
    app->scr_rank = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(app->scr_rank, lv_color_hex(0x37474F), 0);
    lbl_t = lv_label_create(app->scr_rank);
    lv_label_set_text(lbl_t, "Leaderboard");
    lv_obj_set_style_text_color(lbl_t, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(lbl_t, LV_ALIGN_TOP_MID, 0, 28);

    app->cont_rank_list = lv_obj_create(app->scr_rank);
    lv_obj_set_size(app->cont_rank_list, 520, 320);
    lv_obj_align(app->cont_rank_list, LV_ALIGN_TOP_MID, 0, 72);
    lv_obj_set_style_bg_opa(app->cont_rank_list, LV_OPA_30, 0);
    lv_obj_set_style_bg_color(app->cont_rank_list, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_width(app->cont_rank_list, 1, 0);
    lv_obj_set_style_border_color(app->cont_rank_list, lv_color_hex(0x90A4AE), 0);
    lv_obj_clear_flag(app->cont_rank_list, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *btn_b = lv_btn_create(app->scr_rank);
    lv_obj_set_size(btn_b, 140, 44);
    lv_obj_align(btn_b, LV_ALIGN_BOTTOM_MID, 0, -40);
    lb = lv_label_create(btn_b);
    lv_label_set_text(lb, "Back");
    lv_obj_center(lb);
    lv_obj_add_event_cb(btn_b, btn_rank_back_cb, LV_EVENT_CLICKED, app);

    lv_scr_load(app->scr_login);
}
