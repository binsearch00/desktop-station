#include "clock_widgets.h"

lv_obj_t *clock_caption(lv_obj_t *parent, const char *text, const lv_font_t *font,
                         uint32_t color, int y)
{
    lv_obj_t *obj = lv_label_create(parent);
    lv_label_set_text_static(obj, text);
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    lv_obj_align(obj, LV_ALIGN_TOP_MID, 0, y);
    return obj;
}

lv_obj_t *clock_box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    return obj;
}

lv_obj_t *clock_button(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color,
                        const char *text, lv_event_cb_t click)
{
    lv_obj_t *btn = clock_box(parent, x, y, w, h, color);
    lv_obj_set_style_radius(btn, 12, 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_70, LV_STATE_PRESSED);
    lv_obj_center(clock_caption(btn, text, &lv_font_montserrat_20, color == PANEL ? TEXT : BG, 0));
    lv_obj_add_event_cb(btn, click, LV_EVENT_CLICKED, NULL);
    return btn;
}

lv_obj_t *clock_wheel(lv_obj_t *parent, int x, int count, lv_event_cb_t changed)
{
    char options[60 * 3];
    for (int i = 0; i < count; ++i) {
        options[3*i] = '0' + i / 10;
        options[3*i + 1] = '0' + i % 10;
        options[3*i + 2] = i == count - 1 ? '\0' : '\n';
    }
    lv_obj_t *obj = lv_roller_create(parent);
    lv_obj_set_style_text_font(obj, &lv_font_montserrat_36, 0);
    lv_obj_set_style_text_line_space(obj, 16, 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(PANEL), 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(MUTED), 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(0x19443F), LV_PART_SELECTED);
    lv_obj_set_style_text_color(obj, lv_color_hex(MINT), LV_PART_SELECTED);
    // 无限滚轮会复制七份列表，60 分钟的大字列表会超出当前 LVGL 的坐标范围。
    lv_roller_set_options(obj, options, LV_ROLLER_MODE_NORMAL);
    lv_roller_set_visible_row_count(obj, 3);
    lv_obj_set_width(obj, 150);
    lv_obj_set_pos(obj, x, 115);
    lv_obj_add_event_cb(obj, changed, LV_EVENT_VALUE_CHANGED, NULL);
    return obj;
}
