#include "indicator_weather_view.h"

#include <stdio.h>
#include <string.h>

static lv_obj_t *title_label;
static lv_obj_t *status_label;

struct forecast_column {
    lv_obj_t *date;
    lv_obj_t *temperature;
    lv_obj_t *condition;
    lv_obj_t *condition_icon;
    lv_obj_t *wind_speed;
    lv_obj_t *wind_icon;
    lv_obj_t *wind_direction;
    lv_obj_t *direction_icon;
    int condition_code;
    int wind_from_deg;
};

static struct forecast_column columns[STATION_FORECAST_DAYS];

static lv_obj_t *weather_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    return label;
}

static void draw_stroke(lv_draw_ctx_t *ctx, const lv_draw_line_dsc_t *style,
                        lv_point_t origin, const lv_point_t *points, size_t count)
{
    lv_point_t previous = {origin.x + points[0].x, origin.y + points[0].y};
    for (size_t i = 1; i < count; ++i) {
        lv_point_t next = {origin.x + points[i].x, origin.y + points[i].y};
        lv_draw_line(ctx, style, &previous, &next);
        previous = next;
    }
}

static void draw_condition_icon(lv_event_t *event)
{
    const int code = *(const int *)lv_event_get_user_data(event);
    lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(event);
    lv_area_t area;
    lv_obj_get_coords(lv_event_get_target(event), &area);
    lv_point_t origin = {area.x1, area.y1};
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.width = 2;
    line.round_start = 1;
    line.round_end = 1;

    if (code >= 0 && code <= 2) {
        const bool partly_cloudy = code != 0;
        const lv_point_t center = {origin.x + (partly_cloudy ? 8 : 11),
                                   origin.y + (partly_cloudy ? 8 : 11)};
        lv_draw_arc_dsc_t sun;
        lv_draw_arc_dsc_init(&sun);
        sun.color = lv_color_hex(0xFFD16A);
        sun.width = 2;
        sun.rounded = true;
        lv_draw_arc(ctx, &sun, &center, partly_cloudy ? 5 : 6,
                    partly_cloudy ? 145 : 0, partly_cloudy ? 315 : 360);

        static const lv_point_t rays[][2] = {
            {{0, -10}, {0, -8}}, {{-7, -7}, {-6, -6}}, {{7, -7}, {6, -6}},
            {{-10, 0}, {-8, 0}}, {{10, 0}, {8, 0}}, {{0, 10}, {0, 8}},
            {{-7, 7}, {-6, 6}}, {{7, 7}, {6, 6}},
        };
        line.color = sun.color;
        if (partly_cloudy) {
            const lv_point_t small_rays[][2] = {
                {{0, -8}, {0, -7}}, {{-5, -5}, {-6, -6}}, {{-8, 0}, {-7, 0}},
            };
            for (size_t i = 0; i < sizeof(small_rays) / sizeof(small_rays[0]); ++i) {
                draw_stroke(ctx, &line, center, small_rays[i], 2);
            }
            origin.x += 3;
            origin.y += 6;
        } else {
            for (size_t i = 0; i < sizeof(rays) / sizeof(rays[0]); ++i) {
                draw_stroke(ctx, &line, center, rays[i], 2);
            }
            return;
        }
    }

    static const lv_point_t cloud[] = {
        {5, 12}, {3, 11}, {2, 9}, {3, 7}, {5, 6}, {7, 6}, {8, 4},
        {10, 3}, {13, 3}, {15, 4}, {16, 6}, {18, 6}, {20, 8}, {20, 10},
        {18, 12}, {5, 12},
    };
    line.color = lv_color_hex(0xD2DFEB);
    draw_stroke(ctx, &line, origin, cloud, sizeof(cloud) / sizeof(cloud[0]));

    switch (code) {
        case 45: case 48:
            draw_stroke(ctx, &line, origin, (lv_point_t[]){{3, 16}, {18, 16}}, 2);
            draw_stroke(ctx, &line, origin, (lv_point_t[]){{6, 20}, {15, 20}}, 2);
            break;
        case 51: case 53: case 55: case 56: case 57:
        case 61: case 63: case 65: case 66: case 67:
        case 80: case 81: case 82: {
            const bool drizzle = code <= 57;
            const bool freezing = code == 56 || code == 57 || code == 66 || code == 67;
            line.color = lv_color_hex(freezing ? 0xB6EEFF : 0x73C5FF);
            for (lv_coord_t x = 7; x <= 17; x += 5) {
                const lv_coord_t depth = drizzle ? 2 : 5;
                draw_stroke(ctx, &line, origin, (lv_point_t[]){{x, 15}, {x - 2, 15 + depth}}, 2);
            }
            break;
        }
        case 71: case 73: case 75: case 77: case 85: case 86:
            line.color = lv_color_hex(0xB6EEFF);
            draw_stroke(ctx, &line, origin, (lv_point_t[]){{11, 14}, {11, 20}}, 2);
            draw_stroke(ctx, &line, origin, (lv_point_t[]){{8, 15}, {14, 19}}, 2);
            draw_stroke(ctx, &line, origin, (lv_point_t[]){{8, 19}, {14, 15}}, 2);
            break;
        case 95: case 96: case 99:
            line.color = lv_color_hex(0xFFD16A);
            draw_stroke(ctx, &line, origin, (lv_point_t[]){{12, 13}, {9, 17}, {13, 17}, {10, 21}}, 4);
            break;
        default:
            break;
    }
}

static void draw_wind_icon(lv_event_t *event)
{
    lv_area_t area;
    lv_obj_get_coords(lv_event_get_target(event), &area);
    lv_point_t origin = {area.x1, area.y1};
    lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(event);
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = lv_color_hex(0xB3C5D4);
    line.round_start = 1;
    line.round_end = 1;
    const lv_point_t upper[] = {{1, 6}, {9, 6}, {11, 5}, {11, 3}, {10, 2}, {8, 2}, {7, 3}};
    const lv_point_t lower[] = {{1, 9}, {10, 9}, {12, 10}, {12, 12}, {11, 13}, {9, 13}, {8, 12}};
    draw_stroke(ctx, &line, origin, upper, sizeof(upper) / sizeof(upper[0]));
    draw_stroke(ctx, &line, origin, lower, sizeof(lower) / sizeof(lower[0]));
}

static void draw_direction_icon(lv_event_t *event)
{
    const int wind_from_deg = *(const int *)lv_event_get_user_data(event);
    lv_area_t area;
    lv_obj_get_coords(lv_event_get_target(event), &area);
    lv_point_t origin = {area.x1, area.y1};
    lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(event);
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = lv_color_hex(0x7FDDF3);
    line.width = 2;
    line.round_start = 1;
    line.round_end = 1;
    // North is up. Rotate clockwise toward the direction the wind comes from.
    const lv_point_t pivot = {7, 7};
    lv_point_t arrow[] = {{7, 12}, {7, 2}, {3, 6}, {7, 2}, {11, 6}};
    for (size_t i = 0; i < sizeof(arrow) / sizeof(arrow[0]); ++i) {
        lv_point_transform(&arrow[i], wind_from_deg * 10, LV_IMG_ZOOM_NONE, &pivot);
    }
    draw_stroke(ctx, &line, origin, arrow, sizeof(arrow) / sizeof(arrow[0]));
}

static lv_obj_t *weather_icon(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                              lv_coord_t size, lv_event_cb_t draw, void *data)
{
    lv_obj_t *icon = lv_obj_create(parent);
    lv_obj_remove_style_all(icon);
    lv_obj_clear_flag(icon, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(icon, size, size);
    lv_obj_set_pos(icon, x, y);
    lv_obj_add_event_cb(icon, draw, LV_EVENT_DRAW_MAIN, data);
    return icon;
}

static void update_icon(lv_obj_t *icon, bool visible)
{
    if (visible) {
        lv_obj_clear_flag(icon, LV_OBJ_FLAG_HIDDEN);
        lv_obj_invalidate(icon);
    } else {
        lv_obj_add_flag(icon, LV_OBJ_FLAG_HIDDEN);
    }
}

static void update_forecast_column(struct forecast_column *column, const struct weather_day *day)
{
    static const char *directions[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    const char *condition = day ? weather_condition_label(day->code) : "";
    lv_label_set_text(column->date, day ? day->date + 5 : "");
    lv_label_set_text(column->condition, condition);
    if (day) {
        lv_label_set_text_fmt(column->temperature, "%d/%d C", day->low_c, day->high_c);
        column->condition_code = day->code;
    } else {
        lv_label_set_text(column->temperature, "");
    }
    update_icon(column->condition_icon, day && strcmp(condition, "Unknown") != 0);

    const bool speed_available = day && day->has_wind_speed;
    const int force = speed_available ? weather_beaufort_force(day->wind_speed_kmh) : -1;
    const bool direction_available = day && day->has_wind_direction && force != 0;
    if (speed_available) {
        lv_label_set_text_fmt(column->wind_speed, "B%d %d km/h", force, day->wind_speed_kmh);
    } else {
        lv_label_set_text(column->wind_speed, day ? "--" : "");
    }
    if (direction_available) {
        column->wind_from_deg = day->wind_from_deg;
        const int sector = ((day->wind_from_deg + 22) / 45) % 8;
        lv_label_set_text(column->wind_direction, directions[sector]);
    } else {
        lv_label_set_text(column->wind_direction, "");
    }
    update_icon(column->wind_icon, day != NULL);
    update_icon(column->direction_icon, direction_available);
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
        update_forecast_column(&columns[i], weather->has_forecast ? &weather->forecast.days[i] : NULL);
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
        const int x = i * 136;
        struct forecast_column *column = &columns[i];
        column->date = weather_label(card, &lv_font_montserrat_12, 0xB3C5D4);
        lv_obj_set_pos(column->date, x + 4, 27);
        column->temperature = weather_label(card, &lv_font_montserrat_16, 0xF1F4F7);
        lv_obj_set_pos(column->temperature, x + 41, 25);
        column->condition_icon = weather_icon(card, x + 3, 47, 24, draw_condition_icon,
                                               &column->condition_code);
        column->condition = weather_label(card, &lv_font_montserrat_12, 0xB3C5D4);
        lv_obj_set_pos(column->condition, x + 32, 53);
        column->wind_icon = weather_icon(card, x + 2, 77, 14, draw_wind_icon, NULL);
        column->wind_speed = weather_label(card, &lv_font_montserrat_12, 0xB3C5D4);
        lv_obj_set_pos(column->wind_speed, x + 17, 76);
        column->direction_icon = weather_icon(card, x + 98, 77, 14, draw_direction_icon,
                                               &column->wind_from_deg);
        column->wind_direction = weather_label(card, &lv_font_montserrat_12, 0xB3C5D4);
        lv_obj_set_pos(column->wind_direction, x + 112, 76);
    }

    const struct weather_view_data initial = {.status = WEATHER_WAITING_NETWORK};
    indicator_weather_view_update(&initial);
}
