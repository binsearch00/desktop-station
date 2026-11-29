#include "indicator_weather_view.h"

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

void indicator_weather_view_init(lv_obj_t *card)
{
    title_label = weather_label(card, &lv_font_montserrat_16, 0xF1F4F7);
    lv_obj_set_width(title_label, 204);
    lv_label_set_long_mode(title_label, LV_LABEL_LONG_DOT);
    status_label = weather_label(card, &lv_font_montserrat_12, 0xB3C5D4);
    lv_obj_set_width(status_label, 200);
    lv_obj_set_pos(status_label, 208, 2);
    lv_obj_set_style_text_align(status_label, LV_TEXT_ALIGN_RIGHT, 0);
    lv_label_set_long_mode(status_label, LV_LABEL_LONG_DOT);

    for (int i = 0; i < STATION_FORECAST_DAYS; ++i) {
        dates[i] = weather_label(card, &lv_font_montserrat_12, 0xB3C5D4);
        temperatures[i] = weather_label(card, &lv_font_montserrat_18, 0xF1F4F7);
        conditions[i] = weather_label(card, &lv_font_montserrat_12, 0xB3C5D4);
        lv_obj_t *labels[] = {dates[i], temperatures[i], conditions[i]};
        const int rows[] = {23, 39, 61};
        for (int row = 0; row < 3; ++row) {
            lv_obj_set_width(labels[row], 136);
            lv_obj_set_pos(labels[row], i * 136, rows[row]);
            lv_obj_set_style_text_align(labels[row], LV_TEXT_ALIGN_CENTER, 0);
        }
    }

    const struct weather_view_data initial = {.status = WEATHER_WAITING_NETWORK};
    indicator_weather_view_update(&initial);
}
