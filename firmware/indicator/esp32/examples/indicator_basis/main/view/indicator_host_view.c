#include "indicator_host_view.h"
#include "ui.h"
#include "ui_helpers.h"

#include <stdio.h>

static lv_obj_t *host_screen;
static lv_obj_t *home_link;
static lv_obj_t *host_status_label;
static lv_obj_t *codex_status_label;
static lv_obj_t *percentages[3];
static lv_obj_t *bars[3];

static lv_obj_t *label_at(lv_obj_t *parent, const lv_font_t *font, uint32_t color, int x, int y)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_set_pos(label, x, y);
    return label;
}

static const char *codex_label(enum host_codex_state state)
{
    switch (state) {
        case HOST_CODEX_UNKNOWN:     return "No recent activity";
        case HOST_CODEX_IDLE:        return "Idle";
        case HOST_CODEX_RUNNING:     return "Running";
        case HOST_CODEX_APPROVAL:    return "Approval requested";
        case HOST_CODEX_COMPLETED:   return "Turn finished";
        case HOST_CODEX_INTERRUPTED: return "Interrupted";
        case HOST_CODEX_TOOL_ERROR:  return "Tool error";
        default:                     return "--";
    }
}

static void open_host(lv_event_t *event)
{
    _ui_screen_change(host_screen, LV_SCR_LOAD_ANIM_MOVE_LEFT, 180, 0);
}

static void close_host(lv_event_t *event)
{
    _ui_screen_change(ui_screen_time, LV_SCR_LOAD_ANIM_MOVE_RIGHT, 180, 0);
}

void indicator_host_view_init(void)
{
    home_link = label_at(ui_background, &lv_font_montserrat_16, 0xF1F4F7, 30, 19);
    lv_obj_set_ext_click_area(home_link, 7);
    lv_obj_add_flag(home_link, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(home_link, open_host, LV_EVENT_CLICKED, NULL);

    host_screen = lv_obj_create(NULL);
    lv_obj_clear_flag(host_screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(host_screen, lv_color_hex(0x101418), 0);
    lv_obj_set_style_bg_opa(host_screen, LV_OPA_COVER, 0);

    lv_obj_t *back = label_at(host_screen, &lv_font_montserrat_16, 0xB3C5D4, 25, 23);
    lv_label_set_text(back, LV_SYMBOL_LEFT "  Home");
    lv_obj_set_ext_click_area(back, 9);
    lv_obj_add_flag(back, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(back, close_host, LV_EVENT_CLICKED, NULL);

    lv_obj_t *title = label_at(host_screen, &lv_font_montserrat_32, 0xF1F4F7, 28, 64);
    lv_label_set_text(title, "Mac mini");
    host_status_label = label_at(host_screen, &lv_font_montserrat_16, 0xB3C5D4, 28, 110);

    const char *const names[] = {"CPU", "Memory", "Disk"};
    for (int i = 0; i < 3; ++i) {
        int y = 158 + i * 76;
        lv_obj_t *name = label_at(host_screen, &lv_font_montserrat_18, 0xF1F4F7, 28, y);
        lv_label_set_text(name, names[i]);
        percentages[i] = label_at(host_screen, &lv_font_montserrat_18, 0xF1F4F7, 360, y);
        lv_obj_set_width(percentages[i], 90);
        lv_obj_set_style_text_align(percentages[i], LV_TEXT_ALIGN_RIGHT, 0);
        bars[i] = lv_bar_create(host_screen);
        lv_obj_set_pos(bars[i], 28, y + 32);
        lv_obj_set_size(bars[i], 422, 8);
        lv_obj_set_style_bg_color(bars[i], lv_color_hex(0x26343F), LV_PART_MAIN);
        lv_obj_set_style_bg_color(bars[i], lv_color_hex(0x79C6AA), LV_PART_INDICATOR);
    }

    lv_obj_t *codex = label_at(host_screen, &lv_font_montserrat_20, 0xF1F4F7, 28, 392);
    lv_label_set_text(codex, "Codex");
    codex_status_label = label_at(host_screen, &lv_font_montserrat_16, 0xB3C5D4, 28, 426);
    const struct host_status initial = {0};
    indicator_host_view_update(&initial);
}

void indicator_host_view_update(const struct host_status *status)
{
    bool online = status->online;
    const char *home = "Mac link";
    if (status->configured) {
        home = online ? "Mac online" : "Mac offline";
        if (online && status->codex == HOST_CODEX_APPROVAL) {
            home = "Codex approval requested";
        }
    }
    lv_label_set_text(home_link, home);
    lv_label_set_text(host_status_label, online ? "Online" :
                      (status->configured ? "Waiting for Mac" : "Link setup required"));
    lv_label_set_text(codex_status_label, online ? codex_label(status->codex) : "--");

    const uint8_t values[] = {status->cpu, status->memory, status->disk};
    for (int i = 0; i < 3; ++i) {
        char value[8] = "--";
        if (online) {
            snprintf(value, sizeof(value), "%u%%", (unsigned)values[i]);
        }
        lv_label_set_text(percentages[i], value);
        lv_bar_set_value(bars[i], online ? values[i] : 0, LV_ANIM_OFF);
    }
}
