#include "drivers.h"
#include "lv_port_disp_template.h"
#include "lv_port_indev_template.h"
#include "baiziming.h"
#include <stdio.h>
#include <string.h>

extern int read_file_to_array(const char *path, uint8_t *dest, uint32_t size);

/* -----------------------------------------------------------
 * ??????? - ??????
 * ----------------------------------------------------------- */
#define DRAG_IMG_W   (200u)
#define DRAG_IMG_H   (200u)
#define DRAG_IMG_BIN_PATH  "0:/cactus.bin"
#define DRAG_IMG_BIN_SIZE  ((uint32_t)(DRAG_IMG_W * DRAG_IMG_H * 3u + 4u))

#define MILAN_IMG_W   (150u)
#define MILAN_IMG_H   (237u)
#define MILAN_IMG_BIN_PATH  "0:/carrot_zombie.bin"
#define MILAN_IMG_BIN_SIZE  ((uint32_t)(MILAN_IMG_W * MILAN_IMG_H * 3u + 4u))

// test3(1) global switch
lv_obj_t * my_switch = NULL;

// context struct
typedef struct {
    lv_obj_t * display1;
    lv_obj_t * display2;
    lv_obj_t * text_area;
    lv_obj_t * keyboard;
    lv_obj_t * result_label;

    /* exp4(2) drag image */
    lv_obj_t * drag_img_obj;
    uint8_t * drag_img_buf;
    uint32_t drag_img_buf_size;
    lv_img_dsc_t drag_img_dsc;

    /* exp4(3) bounce image */
    lv_obj_t * bounce_img_obj;
    uint8_t * bounce_img_buf;
    uint32_t bounce_img_buf_size;
    lv_img_dsc_t bounce_img_dsc;
    lv_timer_t * bounce_timer;
} app_context_t;

static app_context_t app_ctx;

/* -----------------------------------------------------------
 * ??????
 * ----------------------------------------------------------- */

void btn1_event_cb(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t *btn = lv_event_get_target(e);
    if(code == LV_EVENT_PRESSED) {
        gpio_bit_write(GPIOA, GPIO_PIN_1, RESET);
        lv_obj_set_style_bg_color(btn, lv_color_hex(0xFF0000), LV_STATE_PRESSED); 
    } else if(code == LV_EVENT_RELEASED) {
        gpio_bit_write(GPIOA, GPIO_PIN_1, SET);
    }
}

void btn2_event_cb(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t *btn = lv_event_get_target(e);
    static uint32_t click_count = 0;
    
    if(code == LV_EVENT_VALUE_CHANGED) {
        click_count++;
        if(lv_obj_has_state(btn, LV_STATE_CHECKED)) gpio_bit_write(GPIOA, GPIO_PIN_2, RESET);
        else gpio_bit_write(GPIOA, GPIO_PIN_2, SET);
        
        lv_obj_t *label = lv_obj_get_child(btn, 0);
        if(label != NULL) {
            char buf[32];
            sprintf(buf, "Clicked: %d", click_count);
            lv_label_set_text(label, buf);
        }
    }
}

static void screen_event_cb(lv_event_t * e) {
    app_context_t * ctx = lv_event_get_user_data(e);
    lv_obj_t * target = lv_event_get_target(e);
    if(lv_event_get_code(e) == LV_EVENT_CLICKED && target == ctx->display1) {
        lv_obj_add_flag(ctx->keyboard, LV_OBJ_FLAG_HIDDEN); 
    }
}

static void ta_event_cb(lv_event_t * e) {
    app_context_t * ctx = lv_event_get_user_data(e);
    if(lv_event_get_code(e) == LV_EVENT_CLICKED) {
        lv_obj_clear_flag(ctx->keyboard, LV_OBJ_FLAG_HIDDEN);
    }
}

static void kb_event_cb(lv_event_t * e) {
    app_context_t * ctx = lv_event_get_user_data(e);
    lv_event_code_t code = lv_event_get_code(e);
    if(code == LV_EVENT_READY) {
        const char * txt = lv_textarea_get_text(ctx->text_area);
        // ?????????????????2?????
        lv_label_set_text(ctx->result_label, txt);
        lv_textarea_set_text(ctx->text_area, "");
        lv_obj_add_flag(ctx->keyboard, LV_OBJ_FLAG_HIDDEN);
    } 
    else if(code == LV_EVENT_VALUE_CHANGED) {
        lv_obj_t * kb = lv_event_get_target(e);
        uint32_t id = lv_btnmatrix_get_selected_btn(kb);
        if(id != LV_BTNMATRIX_BTN_NONE) {
            const char * text = lv_keyboard_get_btn_text(kb, id);
            if(text && strcmp(text, LV_SYMBOL_KEYBOARD) == 0) {
                if(lv_keyboard_get_mode(kb) == LV_KEYBOARD_MODE_NUMBER)
                    lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_TEXT_LOWER);
                else
                    lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_NUMBER);
            }
        }
    }
}

static void scr_switch_cb(lv_event_t * e) {
    app_context_t * ctx = lv_event_get_user_data(e);
    if(lv_scr_act() == ctx->display1) lv_scr_load(ctx->display2);
    else lv_scr_load(ctx->display1);
}

static void drag_img_event_cb(lv_event_t * e) {
    if(lv_event_get_code(e) != LV_EVENT_PRESSING) return;
    lv_point_t vect;
    lv_indev_get_vect(lv_indev_get_act(), &vect);
    lv_obj_t * obj = lv_event_get_target(e);
    lv_obj_set_pos(obj, lv_obj_get_x(obj) + vect.x, lv_obj_get_y(obj) + vect.y);
}

static void bounce_rotate_timer_cb(lv_timer_t * t) {
    app_context_t * ctx = (app_context_t *)t->user_data;
    static lv_coord_t vx = 10, vy = 1;
    static int32_t angle = 0;
    
    lv_coord_t x = lv_obj_get_x(ctx->bounce_img_obj) + vx;
    lv_coord_t y = lv_obj_get_y(ctx->bounce_img_obj) + vy;
    lv_coord_t max_x = lv_obj_get_width(lv_scr_act()) - lv_obj_get_width(ctx->bounce_img_obj);
    lv_coord_t max_y = lv_obj_get_height(lv_scr_act()) - lv_obj_get_height(ctx->bounce_img_obj);

    if(x <= 0 || x >= max_x) vx = -vx;
    if(y <= 0 || y >= max_y) vy = -vy;

    lv_obj_set_pos(ctx->bounce_img_obj, x, y);
    angle += 50;
    if(angle >= 3600) angle -= 3600;
    lv_img_set_angle(ctx->bounce_img_obj, (int16_t)angle);
}

/* -----------------------------------------------------------
 * UI ???
 * ----------------------------------------------------------- */

void exp4_ui_init(void) {
    app_ctx.display1 = lv_obj_create(NULL);
    app_ctx.display2 = lv_obj_create(NULL);

    /* --- display 1 ?? --- */
    lv_obj_t * intro_label = lv_label_create(app_ctx.display1);
    lv_label_set_text(intro_label, "Please enter text below:");
    lv_obj_align(intro_label, LV_ALIGN_TOP_MID, 0, 10);

    app_ctx.text_area = lv_textarea_create(app_ctx.display1);
    lv_obj_set_size(app_ctx.text_area, 240, 60);
    lv_obj_align(app_ctx.text_area, LV_ALIGN_TOP_MID, 0, 50); 
    lv_obj_add_event_cb(app_ctx.text_area, ta_event_cb, LV_EVENT_CLICKED, &app_ctx);

    my_switch = lv_switch_create(app_ctx.display1);
    lv_obj_set_size(my_switch, 70, 35);
    lv_obj_align(my_switch, LV_ALIGN_CENTER, 0, -10);

    lv_obj_t *btn1 = lv_btn_create(app_ctx.display1);
    lv_obj_set_size(btn1, 100, 50);
    lv_obj_align(btn1, LV_ALIGN_CENTER, -150, -10);
    lv_obj_t *lbl1 = lv_label_create(btn1);
    lv_label_set_text(lbl1, "BLUE"); lv_obj_center(lbl1);
    lv_obj_add_event_cb(btn1, btn1_event_cb, LV_EVENT_ALL, NULL);

    lv_obj_t *btn2 = lv_btn_create(app_ctx.display1);
    lv_obj_set_size(btn2, 100, 50);
    lv_obj_align(btn2, LV_ALIGN_CENTER, 150, -10);
    lv_obj_add_flag(btn2, LV_OBJ_FLAG_CHECKABLE);
    lv_obj_t *lbl2 = lv_label_create(btn2);
    lv_label_set_text(lbl2, "Clicked: 0"); lv_obj_center(lbl2);
    lv_obj_add_event_cb(btn2, btn2_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

    app_ctx.keyboard = lv_keyboard_create(app_ctx.display1);
    lv_keyboard_set_textarea(app_ctx.keyboard, app_ctx.text_area); 
    lv_obj_add_flag(app_ctx.keyboard, LV_OBJ_FLAG_HIDDEN);         
    lv_obj_add_event_cb(app_ctx.keyboard, kb_event_cb, LV_EVENT_ALL, &app_ctx);
    lv_obj_add_event_cb(app_ctx.display1, screen_event_cb, LV_EVENT_CLICKED, &app_ctx);

    lv_obj_t * btn_go2 = lv_btn_create(app_ctx.display1);
    lv_obj_set_size(btn_go2, 120, 40);
    lv_obj_align(btn_go2, LV_ALIGN_TOP_LEFT, 10, 10);
    lv_obj_t * lbl_go2 = lv_label_create(btn_go2);
    lv_label_set_text(lbl_go2, "Go to Scr 2"); lv_obj_center(lbl_go2);
    lv_obj_add_event_cb(btn_go2, scr_switch_cb, LV_EVENT_CLICKED, &app_ctx);

    lv_obj_t * watermark1 = lv_label_create(app_ctx.display1);
    lv_label_set_text(watermark1, "U202514664");
    lv_obj_align(watermark1, LV_ALIGN_BOTTOM_RIGHT, -10, -10);

    /* --- display 2 ?? --- */
    lv_obj_t * scr2_title = lv_label_create(app_ctx.display2);
    lv_label_set_text(scr2_title, "This is Screen 2");
    lv_obj_align(scr2_title, LV_ALIGN_TOP_MID, 0, 10);

    app_ctx.result_label = lv_label_create(app_ctx.display2);
    lv_label_set_text(app_ctx.result_label, "Waiting for input...");
    lv_obj_set_style_bg_opa(app_ctx.result_label, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(app_ctx.result_label, lv_color_hex(0xDDDDDD), 0);
    lv_obj_align(app_ctx.result_label, LV_ALIGN_TOP_RIGHT, -20, 10);

    /* exp4(2) ????? */
    app_ctx.drag_img_buf = (uint8_t *)sdram_malloc(DRAG_IMG_BIN_SIZE);
    if(app_ctx.drag_img_buf && read_file_to_array(DRAG_IMG_BIN_PATH, app_ctx.drag_img_buf, DRAG_IMG_BIN_SIZE) >= 0) {
        memset(&app_ctx.drag_img_dsc, 0, sizeof(lv_img_dsc_t));
        app_ctx.drag_img_dsc.header.w = DRAG_IMG_W; 
        app_ctx.drag_img_dsc.header.h = DRAG_IMG_H;
        app_ctx.drag_img_dsc.header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA;
        app_ctx.drag_img_dsc.data_size = DRAG_IMG_W * DRAG_IMG_H * 3;
        app_ctx.drag_img_dsc.data = app_ctx.drag_img_buf + 4;
        app_ctx.drag_img_obj = lv_img_create(app_ctx.display2);
        lv_img_set_src(app_ctx.drag_img_obj, &app_ctx.drag_img_dsc);
        lv_obj_add_flag(app_ctx.drag_img_obj, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(app_ctx.drag_img_obj, drag_img_event_cb, LV_EVENT_PRESSING, NULL);
        lv_obj_align(app_ctx.drag_img_obj, LV_ALIGN_CENTER, 0, 30);
    }

    /* exp4(3) ?????? */
    app_ctx.bounce_img_buf = (uint8_t *)sdram_malloc(MILAN_IMG_BIN_SIZE);
    if(app_ctx.bounce_img_buf && read_file_to_array(MILAN_IMG_BIN_PATH, app_ctx.bounce_img_buf, MILAN_IMG_BIN_SIZE) >= 0) {
        memset(&app_ctx.bounce_img_dsc, 0, sizeof(lv_img_dsc_t));
        app_ctx.bounce_img_dsc.header.w = MILAN_IMG_W; 
        app_ctx.bounce_img_dsc.header.h = MILAN_IMG_H;
        app_ctx.bounce_img_dsc.header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA;
        app_ctx.bounce_img_dsc.data_size = MILAN_IMG_W * MILAN_IMG_H * 3;
        app_ctx.bounce_img_dsc.data = app_ctx.bounce_img_buf + 4;
        app_ctx.bounce_img_obj = lv_img_create(app_ctx.display2);
        lv_img_set_src(app_ctx.bounce_img_obj, &app_ctx.bounce_img_dsc);
        lv_img_set_pivot(app_ctx.bounce_img_obj, MILAN_IMG_W / 2, MILAN_IMG_H / 2);
        app_ctx.bounce_timer = lv_timer_create(bounce_rotate_timer_cb, 70, &app_ctx);
    }

    lv_obj_t * btn_go1 = lv_btn_create(app_ctx.display2);
    lv_obj_set_size(btn_go1, 120, 40);
    lv_obj_align(btn_go1, LV_ALIGN_TOP_LEFT, 10, 10);
    lv_obj_t * lbl_go1 = lv_label_create(btn_go1);
    lv_label_set_text(lbl_go1, "Go to Scr 1"); lv_obj_center(lbl_go1);
    lv_obj_add_event_cb(btn_go1, scr_switch_cb, LV_EVENT_CLICKED, &app_ctx);

    lv_obj_t * watermark2 = lv_label_create(app_ctx.display2);
    lv_label_set_text(watermark2, "U202514664");
    lv_obj_align(watermark2, LV_ALIGN_BOTTOM_RIGHT, -10, -10);

    lv_scr_load(app_ctx.display1);
}
