#include "indicator_history_view.h"

#include "environment_history.h"
#include "esp_timer.h"
#include <math.h>

#define COLOR_BACKGROUND 0x101418
#define COLOR_PANEL 0x191F26
#define COLOR_TEXT 0xF1F4F7
#define COLOR_MUTED 0xB3C5D4
#define COLOR_INDOOR 0x6FC5EF
#define COLOR_OUTDOOR 0xF4B36B

struct trend_chart {
    lv_obj_t *chart;
    lv_obj_t *top;
    lv_obj_t *bottom;
    lv_chart_series_t *series[2];
};

static struct environment_history history;
static struct trend_chart temperature;
static struct trend_chart humidity;
static lv_obj_t *home_screen;
static lv_obj_t *screen;
static lv_obj_t *empty_label;

static lv_obj_t *make_label(lv_obj_t *parent, const char *text, const lv_font_t *font,
                            uint32_t color, lv_coord_t x, lv_coord_t y)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_set_pos(label, x, y);
    return label;
}

static void make_chart(struct trend_chart *trend, const char *title, lv_coord_t y)
{
    lv_obj_t *panel = lv_obj_create(screen);
    lv_obj_remove_style_all(panel);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(panel, 432, 156);
    lv_obj_set_pos(panel, 24, y);
    lv_obj_set_style_radius(panel, 12, 0);
    lv_obj_set_style_bg_color(panel, lv_color_hex(COLOR_PANEL), 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);

    make_label(panel, title, &lv_font_montserrat_16, COLOR_TEXT, 12, 10);
    trend->top = make_label(panel, "", &lv_font_montserrat_12, COLOR_MUTED, 10, 35);
    trend->bottom = make_label(panel, "", &lv_font_montserrat_12, COLOR_MUTED, 10, 133);

    lv_obj_t *chart = lv_chart_create(panel);
    lv_obj_remove_style_all(chart);
    lv_obj_clear_flag(chart, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(chart, 362, 100);
    lv_obj_set_pos(chart, 54, 43);
    lv_obj_set_style_line_color(chart, lv_color_hex(0x36424F), LV_PART_MAIN);
    lv_obj_set_style_line_width(chart, 1, LV_PART_MAIN);
    lv_obj_set_style_line_width(chart, 2, LV_PART_ITEMS);
    lv_obj_set_style_size(chart, 4, LV_PART_INDICATOR);
    lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(chart, ENVIRONMENT_HISTORY_MINUTES);
    lv_chart_set_div_line_count(chart, 3, 3);
    const uint32_t colors[] = {COLOR_INDOOR, COLOR_OUTDOOR};
    for (int i = 0; i < 2; ++i) {
        trend->series[i] = lv_chart_add_series(chart, lv_color_hex(colors[i]), LV_CHART_AXIS_PRIMARY_Y);
    }
    trend->chart = chart;
}

static bool update_chart(struct trend_chart *trend, enum environment_history_series first_series,
                         int64_t now_us)
{
    int low = INT16_MAX;
    int high = INT16_MIN;
    int16_t values[ENVIRONMENT_HISTORY_MINUTES];
    for (int s = 0; s < 2; ++s) {
        environment_history_read(&history, first_series + s, now_us, values);
        lv_coord_t *points = lv_chart_get_y_array(trend->chart, trend->series[s]);
        for (int i = 0; i < ENVIRONMENT_HISTORY_MINUTES; ++i) {
            if (values[i] == ENVIRONMENT_HISTORY_MISSING) {
                points[i] = LV_CHART_POINT_NONE;
            } else {
                points[i] = values[i];
                low = LV_MIN(low, values[i]);
                high = LV_MAX(high, values[i]);
            }
        }
    }

    bool have_data = low <= high;
    bool relative_humidity = first_series == HISTORY_INDOOR_HUMIDITY;
    if (relative_humidity || !have_data) {
        low = 0;
        high = relative_humidity ? 1000 : 400;
    } else {
        int padding = LV_MAX((high - low) / 8, 20);
        low = 10 * (int)floorf((low - padding) / 10.0f);
        high = 10 * (int)ceilf((high + padding) / 10.0f);
    }
    lv_chart_set_range(trend->chart, LV_CHART_AXIS_PRIMARY_Y, low, high);
    lv_label_set_text_fmt(trend->top, "%d", high / 10);
    lv_label_set_text_fmt(trend->bottom, "%d", low / 10);
    lv_chart_refresh(trend->chart);
    return have_data;
}

static void refresh_history(lv_timer_t *timer)
{
    if (lv_scr_act() != screen) {
        return;
    }
    int64_t now_us = esp_timer_get_time();
    bool have_temperature = update_chart(&temperature, HISTORY_INDOOR_TEMP, now_us);
    bool have_humidity = update_chart(&humidity, HISTORY_INDOOR_HUMIDITY, now_us);
    if (have_temperature || have_humidity) {
        lv_obj_add_flag(empty_label, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_clear_flag(empty_label, LV_OBJ_FLAG_HIDDEN);
    }
}

static void return_home(lv_event_t *event)
{
    lv_scr_load(home_screen);
}

static void create_history_screen(void)
{
    screen = lv_obj_create(NULL);
    lv_obj_remove_style_all(screen);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(screen, lv_color_hex(COLOR_BACKGROUND), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    make_label(screen, "Environment history", &lv_font_montserrat_20, COLOR_TEXT, 24, 23);
    make_label(screen, "Indoor", &lv_font_montserrat_16, COLOR_INDOOR, 24, 62);
    make_label(screen, "Outdoor", &lv_font_montserrat_16, COLOR_OUTDOOR, 96, 62);

    lv_obj_t *back = lv_btn_create(screen);
    lv_obj_remove_style_all(back);
    lv_obj_set_pos(back, 372, 12);
    lv_obj_set_size(back, 84, 44);
    lv_obj_set_style_radius(back, 8, 0);
    lv_obj_set_style_bg_color(back, lv_color_hex(COLOR_PANEL), 0);
    lv_obj_set_style_bg_opa(back, LV_OPA_COVER, 0);
    lv_obj_add_event_cb(back, return_home, LV_EVENT_CLICKED, NULL);
    lv_obj_center(make_label(back, LV_SYMBOL_LEFT " Back", &lv_font_montserrat_16, COLOR_TEXT, 0, 0));

    make_chart(&temperature, "Temperature (°C)", 93);
    make_chart(&humidity, "Humidity (% RH)", 258);
    make_label(screen, "59 min ago", &lv_font_montserrat_12, COLOR_MUTED, 78, 424);
    make_label(screen, "30 min ago", &lv_font_montserrat_12, COLOR_MUTED, 222, 424);
    lv_obj_t *now = make_label(screen, "Now", &lv_font_montserrat_12, COLOR_MUTED, 0, 0);
    lv_obj_align(now, LV_ALIGN_TOP_RIGHT, -40, 424);
    empty_label = make_label(screen, "Waiting for measurements", &lv_font_montserrat_12, COLOR_MUTED, 0, 0);
    lv_obj_align(empty_label, LV_ALIGN_BOTTOM_MID, 0, -12);
    lv_timer_create(refresh_history, 5000, NULL);
}

static void open_history(lv_event_t *event)
{
    if (screen == NULL) {
        create_history_screen();
    }
    lv_scr_load(screen);
    refresh_history(NULL);
}

void indicator_history_view_init(lv_obj_t *home, lv_obj_t *outdoor_card)
{
    home_screen = home;
    lv_obj_add_flag(outdoor_card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(outdoor_card, open_history, LV_EVENT_CLICKED, NULL);
}

void indicator_history_view_record_indoor(const struct indoor_sample *sample)
{
    if (sample->type == SENSOR_DATA_TEMP || sample->type == SENSOR_DATA_HUMIDITY) {
        enum environment_history_series series = sample->type == SENSOR_DATA_TEMP ?
                                                HISTORY_INDOOR_TEMP : HISTORY_INDOOR_HUMIDITY;
        environment_history_record(&history, series, sample->received_us, lroundf(sample->value * 10));
    }
}

void indicator_history_view_record_outdoor(const struct outdoor_sample *sample)
{
    environment_history_record(&history, HISTORY_OUTDOOR_TEMP, sample->received_us,
                               lroundf(sample->temperature_centi_c / 10.0f));
    environment_history_record(&history, HISTORY_OUTDOOR_HUMIDITY, sample->received_us,
                               lroundf(sample->humidity_centi_rh / 10.0f));
}
