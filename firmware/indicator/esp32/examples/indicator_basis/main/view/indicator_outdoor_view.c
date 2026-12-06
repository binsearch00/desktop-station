#include "indicator_outdoor_view.h"

#include "esp_timer.h"
#include <stdio.h>
#ifdef ESP_PLATFORM
#include "esp_log.h"
#endif

static lv_obj_t *temperature_label;
static lv_obj_t *humidity_label;
static lv_obj_t *battery_label;
static lv_obj_t *power_label;
static lv_obj_t *status_label;
static struct outdoor_sample latest;
static bool showing_live;

static lv_obj_t *outdoor_label(lv_obj_t *card, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(card);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    return label;
}

static const char *power_status_text(enum outdoor_power_status status)
{
    switch (status) {
        case OUTDOOR_USB_PRESENT: return "USB";
        case OUTDOOR_USB_ABSENT: return "No USB";
        case OUTDOOR_CHARGING: return "Charging";
        case OUTDOOR_NOT_CHARGING: return "Not charging";
        default: return "Chg --";
    }
}

static void render_battery(const struct outdoor_sample *sample)
{
    static const char *const battery_icons[] = {
        LV_SYMBOL_BATTERY_EMPTY, LV_SYMBOL_BATTERY_1, LV_SYMBOL_BATTERY_2,
        LV_SYMBOL_BATTERY_3, LV_SYMBOL_BATTERY_FULL,
    };
    if (sample->battery_level == OUTDOOR_BATTERY_PERCENT && sample->battery_value <= 100) {
        unsigned percent = sample->battery_value;
        lv_label_set_text_fmt(battery_label, "%s %u%%", battery_icons[(percent + 24) / 25], percent);
    } else if (sample->battery_level == OUTDOOR_BATTERY_BARS && sample->battery_value <= 4) {
        unsigned bars = sample->battery_value;
        lv_label_set_text_fmt(battery_label, "%s %u/4", battery_icons[bars], bars);
    } else {
        lv_label_set_text(battery_label, "BAT --");
    }
    lv_label_set_text(power_label, power_status_text(sample->power_status));
    const uint32_t color = sample->power_status == OUTDOOR_CHARGING ? 0x79C6AA : 0xB3C5D4;
    lv_obj_set_style_text_color(power_label, lv_color_hex(color), 0);
}

static void show_unavailable(const char *status)
{
#ifdef ESP_PLATFORM
    if (showing_live) {
        ESP_LOGW("outdoor_view", "BLE sample expired");
    }
#endif
    lv_label_set_text(temperature_label, "-- °C");
    lv_label_set_text(humidity_label, "-- % RH");
    const struct outdoor_sample unknown = {0};
    render_battery(&unknown);
    lv_label_set_text(status_label, status);
    lv_obj_set_style_text_color(status_label, lv_color_hex(0xB3C5D4), 0);
    showing_live = false;
}

// 失联时没有新的 BLE 事件，因此需要定时器主动把首页读数切到失效状态。
static void expire_readings(lv_timer_t *timer)
{
    if (showing_live && !outdoor_sample_is_fresh(&latest, esp_timer_get_time())) {
        show_unavailable("Stale");
    }
}

void indicator_outdoor_view_init(lv_obj_t *card)
{
    lv_obj_t *title = outdoor_label(card, &lv_font_montserrat_16, 0xF1F4F7);
    lv_label_set_text(title, "Outdoor");
    lv_obj_align(title, LV_ALIGN_LEFT_MID, 0, 0);
    temperature_label = outdoor_label(card, &lv_font_montserrat_16, 0xF1F4F7);
    lv_obj_align(temperature_label, LV_ALIGN_LEFT_MID, 80, 0);
    humidity_label = outdoor_label(card, &lv_font_montserrat_16, 0xF1F4F7);
    lv_obj_align(humidity_label, LV_ALIGN_LEFT_MID, 170, 0);
    battery_label = outdoor_label(card, &lv_font_montserrat_12, 0xF1F4F7);
    lv_obj_set_pos(battery_label, 269, 0);
    power_label = outdoor_label(card, &lv_font_montserrat_10, 0xB3C5D4);
    lv_obj_set_pos(power_label, 269, 15);
    status_label = outdoor_label(card, &lv_font_montserrat_12, 0xB3C5D4);
    lv_obj_align(status_label, LV_ALIGN_RIGHT_MID, -18, 0);
    lv_obj_t *history_link = outdoor_label(card, &lv_font_montserrat_12, 0xB3C5D4);
    lv_label_set_text(history_link, LV_SYMBOL_RIGHT);
    lv_obj_align(history_link, LV_ALIGN_RIGHT_MID, 0, 0);
    show_unavailable("Waiting");
    lv_timer_create(expire_readings, 1000, NULL);
}

void indicator_outdoor_view_update(const struct outdoor_sample *sample)
{
#ifdef ESP_PLATFORM
    const bool power_changed = latest.power_status != sample->power_status ||
                               latest.battery_level != sample->battery_level;
#endif
    latest = *sample;
    if (!outdoor_sample_is_fresh(sample, esp_timer_get_time())) {
        show_unavailable("Stale");
        return;
    }
#ifdef ESP_PLATFORM
    if (!showing_live || power_changed) {
        ESP_LOGI("outdoor_view", "BLE live seq=%u power=%s battery_kind=%u",
                 (unsigned)sample->sequence, power_status_text(sample->power_status),
                 (unsigned)sample->battery_level);
    }
#endif
    char text[16];
    snprintf(text, sizeof(text), "%.1f °C", sample->temperature_centi_c / 100.0);
    lv_label_set_text(temperature_label, text);
    snprintf(text, sizeof(text), "%.1f%% RH", sample->humidity_centi_rh / 100.0);
    lv_label_set_text(humidity_label, text);
    render_battery(sample);
    lv_label_set_text(status_label, "Live");
    lv_obj_set_style_text_color(status_label, lv_color_hex(0x79C6AA), 0);
    showing_live = true;
}
