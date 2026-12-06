#include "indicator_history_view.h"

#include "indicator_history.h"
#include "esp_timer.h"
#include <math.h>
#include <time.h>
#ifdef ESP_PLATFORM
#include "lv_port.h"
#endif

#define COLOR_BACKGROUND 0x101418
#define COLOR_PANEL 0x191F26
#define COLOR_TEXT 0xF1F4F7
#define COLOR_MUTED 0xB3C5D4
#define COLOR_INDOOR 0x6FC5EF
#define COLOR_OUTDOOR 0xF4B36B
#define COLOR_SELECTED 0x274252

struct trend_chart {
    lv_obj_t *chart;
    lv_obj_t *title;
    lv_obj_t *top;
    lv_obj_t *bottom;
    lv_chart_series_t *series[2];
};

static struct trend_chart upper;
static struct trend_chart lower;
static lv_obj_t *home_screen;
static lv_obj_t *screen;
static lv_obj_t *empty_label;
static lv_obj_t *temp_tab;
static lv_obj_t *air_tab;
static lv_obj_t *indoor_legend;
static lv_obj_t *outdoor_legend;
static bool air_quality;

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

static void make_chart(struct trend_chart *trend, lv_coord_t y)
{
    lv_obj_t *panel = lv_obj_create(screen);
    lv_obj_remove_style_all(panel);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(panel, 432, 156);
    lv_obj_set_pos(panel, 24, y);
    lv_obj_set_style_radius(panel, 12, 0);
    lv_obj_set_style_bg_color(panel, lv_color_hex(COLOR_PANEL), 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);

    trend->title = make_label(panel, "", &lv_font_montserrat_16, COLOR_TEXT, 12, 10);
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

struct trend_scale {
    int default_upper;
    int padding;
    int step;
};

static int axis_value(enum environment_history_series series, int value)
{
    switch (series) {
    case HISTORY_CO2: return value * HISTORY_CO2_PPM_PER_COUNT;
    case HISTORY_VOC: return value;
    default:         return value / 10;
    }
}

// 横轴是最近 60 分钟。把缺测值换成 LVGL 的空点，曲线会在该处断开。
static bool update_chart(struct trend_chart *trend, enum environment_history_series first_series,
                         int64_t now_us, int64_t epoch)
{
    static const struct trend_scale scales[HISTORY_SERIES_COUNT] = {
        [HISTORY_INDOOR_TEMP] = {.default_upper = 400, .padding = 20, .step = 10},
        [HISTORY_INDOOR_HUMIDITY] = {.default_upper = 1000},
        [HISTORY_CO2] = {.default_upper = 200, .padding = 5, .step = 10},
        [HISTORY_VOC] = {.default_upper = 150, .padding = 10, .step = 10},
    };
    int low = INT16_MAX;
    int high = INT16_MIN;
    int16_t values[ENVIRONMENT_HISTORY_MINUTES];
    int series_count = air_quality ? 1 : 2;
    for (int s = 0; s < series_count; ++s) {
        indicator_history_read(first_series + s, now_us, epoch, values);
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
    const struct trend_scale *scale = &scales[first_series];
    if (!have_data || scale->padding == 0) {
        low = 0;
        high = scale->default_upper;
    } else {
        int padding = LV_MAX((high - low) / 8, scale->padding);
        low = scale->step * (int)floorf((low - padding) / (float)scale->step);
        high = scale->step * (int)ceilf((high + padding) / (float)scale->step);
        if (first_series != HISTORY_INDOOR_TEMP) {
            low = LV_MAX(0, low);
        }
    }
    lv_chart_set_range(trend->chart, LV_CHART_AXIS_PRIMARY_Y, low, high);
    lv_label_set_text_fmt(trend->top, "%d", axis_value(first_series, high));
    lv_label_set_text_fmt(trend->bottom, "%d", axis_value(first_series, low));
    lv_chart_refresh(trend->chart);
    return have_data;
}

static void refresh_history(lv_timer_t *timer)
{
    if (lv_scr_act() != screen) {
        return;
    }
    int64_t now_us = esp_timer_get_time();
    int64_t epoch = time(NULL);
    bool have_upper = update_chart(&upper, air_quality ? HISTORY_CO2 : HISTORY_INDOOR_TEMP, now_us, epoch);
    bool have_lower = update_chart(&lower, air_quality ? HISTORY_VOC : HISTORY_INDOOR_HUMIDITY, now_us, epoch);
    const char *empty = NULL;
    if (!have_upper && !have_lower) {
        empty = "Waiting for measurements";
    } else if (air_quality && !have_lower) {
        empty = "Waiting for valid VOC readings";
    }
    if (empty == NULL) {
        lv_obj_add_flag(empty_label, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_label_set_text_static(empty_label, empty);
        lv_obj_clear_flag(empty_label, LV_OBJ_FLAG_HIDDEN);
    }
}

static void return_home(lv_event_t *event)
{
    lv_scr_load(home_screen);
}

// 两个标签页共用两张图。切到空气质量时，每张图只显示一条序列。
static void select_mode(bool show_air)
{
    air_quality = show_air;
    lv_label_set_text_static(upper.title, show_air ? "CO2 (ppm)" : "Temperature (°C)");
    lv_label_set_text_static(lower.title, show_air ? "VOC Index" : "Humidity (% RH)");
    lv_chart_hide_series(upper.chart, upper.series[1], show_air);
    lv_chart_hide_series(lower.chart, lower.series[1], show_air);
    if (show_air) {
        lv_obj_add_flag(indoor_legend, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(outdoor_legend, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_clear_flag(indoor_legend, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(outdoor_legend, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_set_style_bg_color(temp_tab, lv_color_hex(show_air ? COLOR_PANEL : COLOR_SELECTED), 0);
    lv_obj_set_style_bg_color(air_tab, lv_color_hex(show_air ? COLOR_SELECTED : COLOR_PANEL), 0);
    refresh_history(NULL);
}

static void select_chart_tab(lv_event_t *event)
{
    select_mode(lv_event_get_target(event) == air_tab);
}

static lv_obj_t *make_button(const char *text, lv_coord_t x, lv_coord_t y, lv_coord_t width,
                             lv_coord_t height, lv_event_cb_t callback)
{
    lv_obj_t *button = lv_btn_create(screen);
    lv_obj_remove_style_all(button);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_size(button, width, height);
    lv_obj_set_style_radius(button, 8, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(COLOR_PANEL), 0);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
    lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, NULL);
    lv_obj_center(make_label(button, text, &lv_font_montserrat_16, COLOR_TEXT, 0, 0));
    return button;
}

static void create_history_screen(void)
{
    screen = lv_obj_create(NULL);
    lv_obj_remove_style_all(screen);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(screen, lv_color_hex(COLOR_BACKGROUND), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    make_label(screen, "Environment history", &lv_font_montserrat_20, COLOR_TEXT, 24, 23);
    make_button(LV_SYMBOL_LEFT " Back", 372, 12, 84, 44, return_home);
    temp_tab = make_button("Temp & RH", 24, 57, 113, 38, select_chart_tab);
    air_tab = make_button("Air quality", 145, 57, 113, 38, select_chart_tab);
    indoor_legend = make_label(screen, "Indoor", &lv_font_montserrat_16, COLOR_INDOOR, 313, 67);
    outdoor_legend = make_label(screen, "Outdoor", &lv_font_montserrat_16, COLOR_OUTDOOR, 379, 67);

    make_chart(&upper, 105);
    make_chart(&lower, 268);
    make_label(screen, "59 min ago", &lv_font_montserrat_12, COLOR_MUTED, 78, 432);
    make_label(screen, "30 min ago", &lv_font_montserrat_12, COLOR_MUTED, 222, 432);
    lv_obj_t *now = make_label(screen, "Now", &lv_font_montserrat_12, COLOR_MUTED, 0, 0);
    lv_obj_align(now, LV_ALIGN_TOP_RIGHT, -40, 432);
    empty_label = make_label(screen, "Waiting for measurements", &lv_font_montserrat_12, COLOR_MUTED, 0, 0);
    lv_obj_align(empty_label, LV_ALIGN_BOTTOM_MID, 0, -12);
    select_mode(false);
    lv_timer_create(refresh_history, 5000, NULL);
}

// 第一次点首页 Outdoor 才创建图表。离开后保留对象，定时器仅在此页可见时更新。
static void open_history(lv_event_t *event)
{
    if (screen == NULL) {
        create_history_screen();
#ifdef ESP_PLATFORM
        lv_port_watch_screen(screen, "environment_history");
#endif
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
