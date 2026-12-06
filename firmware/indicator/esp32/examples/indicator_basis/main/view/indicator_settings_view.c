#include "indicator_settings_view.h"
#include "ui.h"

#ifdef ESP_PLATFORM
#include "lv_port.h"
#endif
#include <string.h>

struct firmware_labels {
    lv_obj_t *version;
    lv_obj_t *date;
};

// 设置页长期存在，About 页面按需创建。室外节点最近上报的数据单独保存，关掉页面后仍可再看。
static struct firmware_labels outdoor_labels;
static struct outdoor_firmware_version last_outdoor_firmware;
static bool received_outdoor_sample;
static const char *d1s_version;
static const char *d1s_date;
static lv_obj_t *about_screen;
static bool about_closing;

static void place_card(lv_obj_t *card, lv_coord_t x, lv_coord_t y)
{
    lv_obj_align(card, LV_ALIGN_TOP_LEFT, x, y);
    lv_obj_set_size(card, 204, 128);
}

static lv_obj_t *add_label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    return label;
}

static void show_build_date(lv_obj_t *label, const char *date)
{
    static const char *const months[] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
    };
    // ESP-IDF stores the compiler's date in English, for example "Dec  6 2026".
    if (strlen(date) == 11 && date[3] == ' ' && date[6] == ' ') {
        for (size_t i = 0; i < sizeof(months) / sizeof(months[0]); ++i) {
            if (strncmp(date, months[i], 3) == 0) {
                size_t month = i + 1;
                const char iso_date[] = {
                    date[7], date[8], date[9], date[10], '-',
                    '0' + month / 10, '0' + month % 10, '-',
                    date[4] == ' ' ? '0' : date[4], date[5], '\0',
                };
                lv_label_set_text(label, iso_date);
                return;
            }
        }
    }
    lv_label_set_text(label, *date ? date : "Unavailable");
}

static void return_to_settings(lv_event_t *event)
{
    if (about_closing || lv_scr_act() != about_screen) {
        return;
    }
    // 快速双点 Back 只处理一次，否则 LVGL 的自动删除可能把常驻设置页当成旧页面释放。
    about_closing = true;
    lv_scr_load_anim(ui_screen_setting, LV_SCR_LOAD_ANIM_OVER_TOP, 200, 0, true);
}

static void about_deleted(lv_event_t *event)
{
    about_screen = NULL;
    about_closing = false;
}

static struct firmware_labels add_firmware_panel(lv_obj_t *screen, lv_coord_t y, const char *title)
{
    const uint32_t text_color = 0xF1F4F7;
    const uint32_t muted_color = 0xB3C5D4;
    lv_obj_t *panel = lv_obj_create(screen);
    lv_obj_remove_style_all(panel);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(panel, 424, 124);
    lv_obj_set_pos(panel, 28, y);
    lv_obj_set_style_radius(panel, 12, 0);
    lv_obj_set_style_bg_color(panel, lv_color_hex(0x191F26), 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);

    lv_obj_set_pos(add_label(panel, title, &lv_font_montserrat_20, text_color), 20, 13);
    lv_obj_set_pos(add_label(panel, "Firmware version", &lv_font_montserrat_16, muted_color), 20, 50);
    lv_obj_set_pos(add_label(panel, "Build date", &lv_font_montserrat_16, muted_color), 224, 50);

    struct firmware_labels labels = {
        .version = add_label(panel, "", &lv_font_montserrat_24, text_color),
        .date = add_label(panel, "", &lv_font_montserrat_24, text_color),
    };
    lv_obj_set_pos(labels.version, 20, 76);
    lv_obj_set_width(labels.version, 194);
    lv_label_set_long_mode(labels.version, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_pos(labels.date, 224, 76);
    lv_obj_set_width(labels.date, 180);
    lv_label_set_long_mode(labels.date, LV_LABEL_LONG_DOT);
    return labels;
}

static void open_about(lv_event_t *event)
{
    if (lv_scr_act() != ui_screen_setting || about_screen) {
        return;
    }
    const uint32_t background = 0x101418;
    const uint32_t panel_color = 0x191F26;
    const uint32_t text_color = 0xF1F4F7;

    lv_obj_t *about = lv_obj_create(NULL);
    about_screen = about;
    lv_obj_clear_flag(about, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(about, lv_color_hex(background), 0);
    lv_obj_set_style_bg_opa(about, LV_OPA_COVER, 0);
    lv_obj_add_event_cb(about, about_deleted, LV_EVENT_DELETE, NULL);
#ifdef ESP_PLATFORM
    lv_port_watch_screen(about, "about");
#endif

    lv_obj_t *back = lv_btn_create(about);
    lv_obj_set_pos(back, 28, 24);
    lv_obj_set_size(back, 104, 44);
    lv_obj_set_style_bg_color(back, lv_color_hex(panel_color), 0);
    lv_obj_center(add_label(back, LV_SYMBOL_LEFT " Back", &lv_font_montserrat_16, text_color));
    lv_obj_add_event_cb(back, return_to_settings, LV_EVENT_CLICKED, NULL);

    lv_obj_align(add_label(about, "About", &lv_font_montserrat_28, text_color),
                 LV_ALIGN_TOP_LEFT, 28, 91);

    const struct firmware_labels d1s = add_firmware_panel(about, 142, "D1S");
    lv_label_set_text(d1s.version, *d1s_version ? d1s_version : "Unavailable");
    show_build_date(d1s.date, d1s_date);

    outdoor_labels = add_firmware_panel(about, 282, "Outdoor node (last reported)");
    lv_label_set_text(outdoor_labels.version, "Waiting for node");
    lv_label_set_text(outdoor_labels.date, "--");
    if (received_outdoor_sample) {
        indicator_settings_view_update_outdoor(&last_outdoor_firmware);
    }
    lv_scr_load_anim(about, LV_SCR_LOAD_ANIM_OVER_BOTTOM, 200, 0, false);
}

void indicator_settings_view_init(const char *version, const char *date)
{
    // 这两个指针来自固件内嵌的应用描述，开机后始终有效。
    d1s_version = version;
    d1s_date = date;
    place_card(ui_setting_wifi, 28, 130);
    place_card(ui_setting_display, 248, 130);
    place_card(ui_setting_time, 28, 274);
    lv_label_set_text(ui_setting_wifi_title, "Wi-Fi");
    lv_label_set_text(ui_setting_time_title, "Date & Time");

    lv_obj_t *card = lv_btn_create(ui_screen_setting);
    place_card(card, 248, 274);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x6F52B5), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);

    lv_obj_align(add_label(card, LV_SYMBOL_FILE, &lv_font_montserrat_36, 0xF1F4F7),
                 LV_ALIGN_CENTER, 0, -20);
    lv_obj_align(add_label(card, "About", &ui_font_font1, 0xF1F4F7), LV_ALIGN_CENTER, 0, 25);
    lv_obj_add_event_cb(card, open_about, LV_EVENT_CLICKED, NULL);
}

void indicator_settings_view_update_outdoor(const struct outdoor_firmware_version *version)
{
    // 先复制事件中的数据，即使 About 此刻关闭，下次打开也能显示最近一次上报。
    last_outdoor_firmware = *version;
    received_outdoor_sample = true;
    if (!about_screen) {
        return;
    }
    char version_text[24] = "Not reported";
    char date_text[16] = "Not reported";
    if (version->available) {
        lv_snprintf(version_text, sizeof(version_text), "%u.%u.%u%s", (unsigned)version->major,
                    (unsigned)version->minor, (unsigned)version->patch,
                    version->development ? "-node-dev" : "");
    }
    if (version->build_year) {
        lv_snprintf(date_text, sizeof(date_text), "%04u-%02u-%02u", (unsigned)version->build_year,
                    (unsigned)version->build_month, (unsigned)version->build_day);
    }
    if (strcmp(lv_label_get_text(outdoor_labels.version), version_text) != 0) {
        lv_label_set_text(outdoor_labels.version, version_text);
    }
    if (strcmp(lv_label_get_text(outdoor_labels.date), date_text) != 0) {
        lv_label_set_text(outdoor_labels.date, date_text);
    }
}
