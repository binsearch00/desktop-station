#pragma once
#include "lvgl/lvgl.h"

// 闹钟和倒计时沿用同一套字号、滚轮和触摸尺寸。
enum {
    BG = 0x101418, PANEL = 0x191F26, TEXT = 0xF1F4F7, MUTED = 0xA9BDCF,
    MINT = 0x64E3CE, ORANGE = 0xFF985B,
};

lv_obj_t *clock_caption(lv_obj_t *parent, const char *text, const lv_font_t *font,
                         uint32_t color, int y);
lv_obj_t *clock_box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color);
void clock_bind_action(lv_obj_t *obj, lv_event_cb_t click);
void clock_reset_tap(void);
lv_obj_t *clock_button(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color,
                        const char *text, lv_event_cb_t click);
lv_obj_t *clock_wheel(lv_obj_t *parent, int x, int count, lv_event_cb_t changed);
