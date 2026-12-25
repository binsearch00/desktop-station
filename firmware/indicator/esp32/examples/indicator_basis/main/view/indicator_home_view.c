#include "indicator_home_view.h"
#include "indicator_clock_view.h"
#include "indicator_history_view.h"
#include "indicator_host_view.h"
#include "indicator_indoor_view.h"
#include "indicator_outdoor_view.h"
#include "indicator_weather_view.h"
#include "ui.h"

static lv_obj_t *clock_label;
static lv_obj_t *date_label;
static lv_obj_t *period_label;

static lv_obj_t *header_label(const lv_font_t *font, uint32_t color, int x, int y)
{
    lv_obj_t *label = lv_label_create(ui_screen_time);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_set_pos(label, x, y);
    return label;
}

static lv_obj_t *home_card(lv_obj_t *parent, lv_coord_t height, lv_coord_t vertical_padding)
{
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_remove_style_all(card);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(card, lv_pct(100), height);
    lv_obj_set_style_pad_hor(card, 12, 0);
    lv_obj_set_style_pad_ver(card, vertical_padding, 0);
    lv_obj_set_style_radius(card, 12, 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x191F26), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    return card;
}

// 首页负责拼卡片和安排顺序。各卡片的显示和失效样式在对应的 view 文件里处理。
void indicator_home_view_init(void)
{
    date_label = header_label(&lv_font_montserrat_16, 0xB3C5D4, 223, 29);
    clock_label = header_label(&lv_font_montserrat_48, 0xF1F4F7, 24, 12);
    period_label = header_label(&lv_font_montserrat_16, 0xB3C5D4, 182, 39);
    indicator_clock_view_init(ui_screen_time);

    lv_obj_t *cards = lv_obj_create(ui_screen_time);
    lv_obj_remove_style_all(cards);
    lv_obj_clear_flag(cards, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(cards, 432, LV_SIZE_CONTENT);
    lv_obj_align(cards, LV_ALIGN_TOP_MID, 0, 76);
    lv_obj_set_flex_flow(cards, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(cards, 8, 0);

    indicator_weather_view_init(home_card(cards, 116, 12));
    indicator_indoor_view_init(home_card(cards, 68, 6));
    lv_obj_t *outdoor = home_card(cards, 44, 8);
    indicator_outdoor_view_init(outdoor);
    indicator_history_view_init(ui_screen_time, outdoor);
    indicator_host_view_init(home_card(cards, 148, 12));
}

void indicator_home_view_update_clock(const struct tm *local, bool time_format_24)
{
    if (local == NULL) {
        lv_label_set_text(clock_label, "--:--");
        lv_label_set_text(date_label, "Waiting for time sync");
        lv_label_set_text(period_label, "");
        lv_label_set_text(ui_time2, "");
        lv_label_set_text(ui_time3, "");
        return;
    }

    int hour = local->tm_hour;
    const char *period = "";
    if (!time_format_24) {
        period = hour < 12 ? "AM" : "PM";
        hour = (hour + 11) % 12 + 1;
    }
    lv_label_set_text_fmt(clock_label, "%02d:%02d", hour, local->tm_min);
    lv_label_set_text_fmt(ui_time2, "%02d:%02d", hour, local->tm_min);
    lv_label_set_text_fmt(ui_time3, "%02d:%02d", hour, local->tm_min);
    lv_label_set_text(period_label, period);

    char date[32];
    if (strftime(date, sizeof(date), "%a, %Y-%m-%d", local) != 0) {
        lv_label_set_text(date_label, date);
    }
}
