#include "indicator_weather_view.h"
#include "ui.h"

#include <stdio.h>

static lv_obj_t *title_label;
static lv_obj_t *status_label;
static lv_obj_t *dates[STATION_FORECAST_DAYS];
static lv_obj_t *temperatures[STATION_FORECAST_DAYS];
static lv_obj_t *conditions[STATION_FORECAST_DAYS];

static lv_obj_t *weather_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    return label;
}

static const char *weather_status_label(enum weather_status status)
{
    switch (status) {
        case WEATHER_UNCONFIGURED: return "Set forecast location";
        case WEATHER_LOCATING: return "Waiting for IP location";
        case WEATHER_WAITING_NETWORK: return "Waiting for Wi-Fi";
        case WEATHER_WAITING_CLOCK: return "Waiting for clock";
        case WEATHER_FETCHING: return "Loading forecast";
        case WEATHER_ONLINE: return "Updated";
        case WEATHER_OFFLINE: return "Offline";
        case WEATHER_UNAVAILABLE: return "Forecast unavailable";
        default: return "";
    }
}

void indicator_weather_view_update(const struct weather_view_data *weather)
{
    char text[80];
    if (weather->location.city[0] != '\0') {
        snprintf(text, sizeof(text), "%s%s | Open-Meteo", weather->location.city,
                 weather->automatic ? " (IP)" : "");
    } else {
        snprintf(text, sizeof(text), "Forecast | Open-Meteo");
    }
    lv_label_set_text(title_label, text);

    const char *status = weather_status_label(weather->status);
    struct tm local;
    if (weather->has_forecast && localtime_r(&weather->fetched_at, &local) != NULL) {
        snprintf(text, sizeof(text), "%s%s  %02d/%02d %02d:%02d", status,
                 weather->stale ? " / cached" : "", local.tm_mon + 1, local.tm_mday,
                 local.tm_hour, local.tm_min);
        lv_label_set_text(status_label, text);
    } else {
        lv_label_set_text(status_label, status);
    }

    for (int i = 0; i < STATION_FORECAST_DAYS; ++i) {
        if (weather->has_forecast) {
            const struct weather_day *day = &weather->forecast.days[i];
            lv_label_set_text(dates[i], day->date + 5);
            snprintf(text, sizeof(text), "%d / %d C", day->low_c, day->high_c);
            lv_label_set_text(temperatures[i], text);
            lv_label_set_text(conditions[i], weather_condition_label(day->code));
        } else {
            lv_label_set_text(dates[i], "");
            lv_label_set_text(temperatures[i], "");
            lv_label_set_text(conditions[i], "");
        }
    }
}

void indicator_weather_view_init(void)
{
    lv_obj_add_flag(ui_location, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui_location_Icon, LV_OBJ_FLAG_HIDDEN);
    lv_obj_t *card = lv_obj_create(ui_background);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(card, 420, 120);
    lv_obj_align(card, LV_ALIGN_BOTTOM_MID, 0, -14);
    lv_obj_set_style_pad_all(card, 10, 0);
    lv_obj_set_style_border_width(card, 0, 0);
    lv_obj_set_style_radius(card, 10, 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x171B20), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);

    title_label = weather_label(card, &lv_font_montserrat_16, 0xF1F4F7);
    lv_obj_set_width(title_label, 400);
    lv_label_set_long_mode(title_label, LV_LABEL_LONG_DOT);
    status_label = weather_label(card, &lv_font_montserrat_12, 0xB3C5D4);
    lv_obj_set_y(status_label, 21);

    for (int i = 0; i < STATION_FORECAST_DAYS; ++i) {
        dates[i] = weather_label(card, &lv_font_montserrat_12, 0xB3C5D4);
        temperatures[i] = weather_label(card, &lv_font_montserrat_18, 0xF1F4F7);
        conditions[i] = weather_label(card, &lv_font_montserrat_12, 0xB3C5D4);
        lv_obj_t *labels[] = {dates[i], temperatures[i], conditions[i]};
        const int rows[] = {43, 60, 83};
        for (int row = 0; row < 3; ++row) {
            lv_obj_set_width(labels[row], 132);
            lv_obj_set_pos(labels[row], i * 133, rows[row]);
            lv_obj_set_style_text_align(labels[row], LV_TEXT_ALIGN_CENTER, 0);
        }
    }

    const struct weather_view_data initial = {.status = WEATHER_WAITING_NETWORK};
    indicator_weather_view_update(&initial);
}
