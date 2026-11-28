#include "indicator_indoor_view.h"
#include "ui.h"
#include "ui_helpers.h"

#include "esp_timer.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

struct measurement_widgets {
    lv_obj_t *home_value;
    lv_obj_t *detail_value;
    lv_obj_t *detail_status;
};

static struct indoor_sample readings[SENSOR_DATA_COUNT];
static struct measurement_widgets widgets[SENSOR_DATA_COUNT];

static void update_label(lv_obj_t *label, const char *text)
{
    if (strcmp(lv_label_get_text(label), text) != 0) {
        lv_label_set_text(label, text);
    }
}

static void render_measurement(enum sensor_data_type type, int64_t now_us)
{
    static const char *const units[SENSOR_DATA_COUNT] = {
        [SENSOR_DATA_CO2] = " ppm",
        [SENSOR_DATA_TVOC] = "",
        [SENSOR_DATA_TEMP] = " °C",
        [SENSOR_DATA_HUMIDITY] = "%",
    };
    const struct indoor_sample *sample = &readings[type];
    const struct measurement_widgets *ui = &widgets[type];
    enum indoor_reading_state state = indoor_sample_state(sample, now_us);
    char value[16] = "--";
    char status[28] = "";

    if (state == INDOOR_LIVE) {
        snprintf(value, sizeof(value), type == SENSOR_DATA_TEMP ? "%.1f" : "%.0f", sample->value);
    }
    switch (state) {
        case INDOOR_WAITING:
            snprintf(status, sizeof(status), "Waiting");
            break;
        case INDOOR_WARMING:
            snprintf(status, sizeof(status), "Warming up");
            break;
        case INDOOR_LIVE:
            snprintf(status, sizeof(status), "%" PRId64 "s ago", (now_us - sample->received_us) / 1000000);
            break;
        case INDOOR_STALE:
            snprintf(status, sizeof(status), "Stale %" PRId64 "s", (now_us - sample->received_us) / 1000000);
            break;
    }

    char summary[24];
    snprintf(summary, sizeof(summary), "%s%s", value, state == INDOOR_LIVE ? units[type] : "");
    update_label(ui->home_value, summary);
    update_label(ui->detail_value, value);
    update_label(ui->detail_status, status);
}

static void refresh_indoor_readings(lv_timer_t *timer)
{
    int64_t now = esp_timer_get_time();
    for (int type = 0; type < SENSOR_DATA_COUNT; ++type) {
        render_measurement(type, now);
    }
}

static lv_obj_t *home_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    return label;
}

static void open_sensor_screen(lv_event_t *event)
{
    _ui_screen_change(ui_screen_sensor, LV_SCR_LOAD_ANIM_MOVE_LEFT, 200, 0);
}

void indicator_indoor_view_init(void)
{
    const enum sensor_data_type order[] = {
        SENSOR_DATA_TEMP, SENSOR_DATA_HUMIDITY, SENSOR_DATA_CO2, SENSOR_DATA_TVOC,
    };
    const char *const names[] = {"Temperature", "Humidity", "CO2", "VOC Index"};
    lv_obj_t *const detail_values[SENSOR_DATA_COUNT] = {
        [SENSOR_DATA_CO2] = ui_co2_data,
        [SENSOR_DATA_TVOC] = ui_tvoc_data,
        [SENSOR_DATA_TEMP] = ui_temp_data_2,
        [SENSOR_DATA_HUMIDITY] = ui_humidity_data_2,
    };
    lv_obj_t *const detail_cards[SENSOR_DATA_COUNT] = {
        [SENSOR_DATA_CO2] = ui_co2,
        [SENSOR_DATA_TVOC] = ui_tvoc_2,
        [SENSOR_DATA_TEMP] = ui_temp2,
        [SENSOR_DATA_HUMIDITY] = ui_humidity2,
    };

    lv_obj_t *bar = lv_obj_create(ui_background);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(bar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(bar, open_sensor_screen, LV_EVENT_CLICKED, NULL);
    lv_obj_set_size(bar, 420, 64);
    lv_obj_align(bar, LV_ALIGN_TOP_MID, 0, 47);
    lv_obj_set_style_pad_all(bar, 8, 0);
    lv_obj_set_style_border_width(bar, 0, 0);
    lv_obj_set_style_radius(bar, 10, 0);
    lv_obj_set_style_bg_color(bar, lv_color_hex(0x171B20), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);

    lv_obj_t *heading = home_label(bar, &lv_font_montserrat_12, 0xF1F4F7);
    lv_label_set_text(heading, "Indoor");

    lv_label_set_text(ui_tvoc_title_2, "VOC Index");
    lv_obj_set_style_text_font(ui_tvoc_title_2, &lv_font_montserrat_12, 0);
    lv_label_set_text(ui_temp_unit_2, "°C");
    lv_obj_set_style_text_font(ui_temp_unit_2, &lv_font_montserrat_16, 0);
    lv_label_set_text(ui_humidity_unit_2, "% RH");
    lv_obj_set_style_text_font(ui_humidity_unit_2, &lv_font_montserrat_16, 0);

    for (int i = 0; i < SENSOR_DATA_COUNT; ++i) {
        enum sensor_data_type type = order[i];
        struct measurement_widgets *ui = &widgets[type];
        lv_obj_t *name = home_label(bar, &lv_font_montserrat_10, 0xB3C5D4);
        ui->home_value = home_label(bar, &lv_font_montserrat_16, 0xF1F4F7);
        lv_label_set_text(name, names[i]);
        lv_obj_set_width(name, 101);
        lv_obj_set_width(ui->home_value, 101);
        lv_obj_set_pos(name, i * 101, 16);
        lv_obj_set_pos(ui->home_value, i * 101, 30);
        lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_align(ui->home_value, LV_TEXT_ALIGN_CENTER, 0);

        ui->detail_value = detail_values[type];
        lv_obj_set_style_text_font(ui->detail_value, type == SENSOR_DATA_CO2 ?
                                   &lv_font_montserrat_48 : &lv_font_montserrat_36, 0);
        ui->detail_status = home_label(detail_cards[type], &lv_font_montserrat_12, 0x101418);
        lv_obj_align(ui->detail_status, LV_ALIGN_BOTTOM_MID, 0, -4);
    }
    lv_obj_t *const centered_values[] = {ui_tvoc_data, ui_temp_data_2, ui_humidity_data_2};
    for (size_t i = 0; i < sizeof(centered_values) / sizeof(centered_values[0]); ++i) {
        lv_obj_t *label = centered_values[i];
        lv_obj_set_width(label, 116);
        lv_obj_align(label, LV_ALIGN_CENTER, 0, -3);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    }
    lv_obj_align(ui_temp_unit_2, LV_ALIGN_BOTTOM_MID, 0, -32);
    lv_obj_align(ui_humidity_unit_2, LV_ALIGN_BOTTOM_MID, 0, -32);

    lv_timer_create(refresh_indoor_readings, 1000, NULL);
    refresh_indoor_readings(NULL);
}

void indicator_indoor_view_update(const struct indoor_sample *sample)
{
    readings[sample->type] = *sample;
    render_measurement(sample->type, esp_timer_get_time());
}
