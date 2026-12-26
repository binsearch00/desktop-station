#include "indicator_wifi_view.h"
#include "ui.h"
#include <stdio.h>
#include <string.h>

static lv_obj_t *phase, *signal_label, *ip, *gateway, *retry;

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, int x, int y)
{
    lv_obj_t *obj = lv_label_create(parent);
    lv_label_set_text_static(obj, "");
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(0xF1F4F7), 0);
    lv_obj_align(obj, LV_ALIGN_TOP_LEFT, x, y);
    return obj;
}

static void update(lv_obj_t *obj, const char *text)
{
    if (strcmp(lv_label_get_text(obj), text)) lv_label_set_text(obj, text);
}

void indicator_wifi_view_update(const struct view_data_wifi_st *st)
{
    // 这里只确认本机具备 IPv4，不用路由器分配地址来推断互联网、NTP 或 Mac 是否可达。
    bool ready = st->phase == STATION_IP_READY;
    bool waiting = st->phase == STATION_WAIT_IP;
    const char *title = "No saved network";
    switch (st->phase) {
        case STATION_JOINING: title = "Connecting..."; break;
        case STATION_WAIT_IP: title = "Waiting for IP"; break;
        case STATION_IP_READY: title = "IP assigned"; break;
        case STATION_RETRY_WAIT: title = "Disconnected"; break;
        default: break;
    }
    update(phase, title);
    lv_obj_set_style_text_color(phase, lv_color_hex(ready ? 0x64E3CE : 0xFFB263), 0);
    char text[40] = "";
    if (waiting || ready) snprintf(text, sizeof(text), "%d dBm", st->rssi);
    update(signal_label, text);
    update(ip, ready ? st->ip : "--");
    update(gateway, ready && st->gateway[0] ? st->gateway : "--");
    if (waiting || st->phase == STATION_RETRY_WAIT) {
        snprintf(text, sizeof(text), "Retry in %us", st->retry_seconds);
        update(retry, text);
    } else update(retry, "");
}

void indicator_wifi_view_init(void)
{
    lv_obj_set_y(ui_wifi_title, 26);
    lv_obj_set_y(ui_back3, 13);
    lv_obj_set_y(ui_wifi_st_6, 26);
    lv_obj_t *card = lv_obj_create(ui_screen_wifi);
    lv_obj_remove_style_all(card);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(card, 420, 112);
    lv_obj_align(card, LV_ALIGN_TOP_MID, 0, 84);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x1B242C), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(card, 14, 0);
    phase = label(card, &lv_font_montserrat_20, 16, 12);
    retry = label(card, &lv_font_montserrat_16, 188, 16);
    signal_label = label(card, &lv_font_montserrat_16, 0, 0);
    lv_obj_align(signal_label, LV_ALIGN_TOP_RIGHT, -16, 16);
    for (int i = 0; i < 2; ++i) {
        int x = i ? 215 : 16;
        lv_obj_t *key = label(card, &lv_font_montserrat_16, x, 49);
        lv_label_set_text_static(key, i ? "Gateway" : "IPv4");
        lv_obj_set_style_text_color(key, lv_color_hex(0xA9BDCF), 0);
        lv_obj_t *value = label(card, &lv_font_montserrat_18, x, 74);
        if (i) gateway = value;
        else ip = value;
    }
    indicator_wifi_view_update(&(struct view_data_wifi_st){0});
}
