#include "indicator_clock_view.h"
#include "indicator_time.h"
#ifdef ESP_PLATFORM
#include "lv_port.h"
#endif

#include <time.h>

enum {
    TEXT = 0xF1F4F7, MUTED = 0xA9BDCF, PANEL = 0x191F26,
    MINT = 0x64E3CE, ORANGE = 0xFF985B,
    DIAL_SIZE = 268,
};

static lv_obj_t *screen, *dial, *date_label, *digits, *seconds;
static lv_timer_t *ticker;
static struct tm shown;
static bool ready;

// 表盘的 0 度指向 12 点，角度顺时针增加。屏幕 Y 轴向下，所以纵坐标要减去余弦分量。
static lv_point_t polar(lv_point_t center, int angle, int radius)
{
    return (lv_point_t){
        center.x + radius * lv_trigo_sin(angle) / LV_TRIGO_SIN_MAX,
        center.y - radius * lv_trigo_cos(angle) / LV_TRIGO_SIN_MAX,
    };
}

static void stroke(lv_draw_ctx_t *ctx, lv_point_t center, int angle, int start, int end,
                   int width, uint32_t color)
{
    lv_point_t a = polar(center, angle, start);
    lv_point_t b = polar(center, angle, end);
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.width = width;
    line.color = lv_color_hex(color);
    line.round_start = line.round_end = true;
    lv_draw_line(ctx, &line, &a, &b);
}

// 在一个 LVGL 对象里直接画刻度和指针，无需为每根刻度创建控件或保存整张位图。
static void draw_dial(lv_event_t *event)
{
    lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(event);
    lv_area_t area;
    lv_obj_get_coords(dial, &area);
    lv_point_t center = {area.x1 + DIAL_SIZE / 2, area.y1 + DIAL_SIZE / 2};
    for (int tick = 0; tick < 60; ++tick) {
        bool hour = tick % 5 == 0;
        stroke(ctx, center, tick * 6, hour ? 112 : 120, 124, hour ? 4 : 2,
               hour ? MINT : 0x60768A);
    }

    static const char *const numbers[] = {"12","1","2","3","4","5","6","7","8","9","10","11"};
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.align = LV_TEXT_ALIGN_CENTER;
    for (int i = 0; i < 12; ++i) {
        lv_point_t p = polar(center, i * 30, 94);
        label.font = i % 3 == 0 ? &lv_font_montserrat_24 : &lv_font_montserrat_18;
        label.color = lv_color_hex(i % 3 == 0 ? TEXT : MUTED);
        int top = p.y - label.font->line_height / 2;
        lv_area_t box = {p.x - 19, top, p.x + 19, top + label.font->line_height - 1};
        lv_draw_label(ctx, &label, &box, numbers[i], NULL);
    }
    if (!ready) return;

    // 时针每两分钟走一度，分针每十秒走一度。三根针都从数字时间的同一快照计算。
    int hour = (shown.tm_hour % 12) * 30 + shown.tm_min / 2;
    int minute = shown.tm_min * 6 + shown.tm_sec / 10;
    stroke(ctx, center, hour, 0, 57, 9, TEXT);
    stroke(ctx, center, minute, 0, 81, 6, MINT);
    stroke(ctx, center, shown.tm_sec * 6, -19, 111, 2, ORANGE);
    lv_draw_rect_dsc_t hub;
    lv_draw_rect_dsc_init(&hub);
    hub.radius = LV_RADIUS_CIRCLE;
    hub.bg_color = lv_color_hex(ORANGE);
    lv_area_t pivot = {center.x - 5, center.y - 5, center.x + 5, center.y + 5};
    lv_draw_rect(ctx, &hub, &pivot);
}

static void refresh(lv_timer_t *timer)
{
    // LVGL 定时器只负责触发读取。直接取系统时间，切页、校时或繁忙丢帧均不会累计误差。
    struct tm local;
    time_t now = time(NULL);
    if (!indicator_time_display_ready() || !localtime_r(&now, &local)) {
        if (!ready) return;
        ready = false;
        lv_label_set_text_static(date_label, "Waiting for time sync");
        lv_label_set_text_static(digits, "--:--");
        lv_label_set_text_static(seconds, ":--");
    } else {
        bool same_day = ready && local.tm_year == shown.tm_year && local.tm_yday == shown.tm_yday;
        bool same_minute = same_day && local.tm_hour == shown.tm_hour && local.tm_min == shown.tm_min;
        if (same_minute && local.tm_sec == shown.tm_sec) return;
        if (!same_day) {
            char date[40];
            if (strftime(date, sizeof(date), "%a, %Y-%m-%d", &local)) {
                lv_label_set_text(date_label, date);
            }
        }
        if (!same_minute) {
            lv_label_set_text_fmt(digits, "%02d:%02d", local.tm_hour, local.tm_min);
        }
        // 秒数每秒变化，用常驻缓冲区避免长期反复申请和释放字符串。
        static char second_text[4];
        strftime(second_text, sizeof(second_text), ":%S", &local);
        lv_label_set_text_static(seconds, second_text);
        shown = local;
        ready = true;
    }
    lv_obj_invalidate(dial);
}

static lv_obj_t *label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *obj = lv_label_create(parent);
    lv_label_set_text_static(obj, text);
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    return obj;
}

static lv_obj_t *panel(int x, int y, int width, int height, int radius)
{
    lv_obj_t *obj = lv_obj_create(screen);
    lv_obj_remove_style_all(obj);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, width, height);
    lv_obj_set_style_radius(obj, radius, 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(PANEL), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    return obj;
}

static void return_home(lv_event_t *event)
{
    if (lv_scr_act() == screen) lv_scr_load(lv_event_get_user_data(event));
}

static void visibility_changed(lv_event_t *event)
{
    if (lv_event_get_code(event) == LV_EVENT_SCREEN_LOADED) {
        refresh(ticker);
        lv_timer_resume(ticker);
    } else {
        lv_timer_pause(ticker);
    }
}

static void create_clock(lv_obj_t *home)
{
    screen = lv_obj_create(NULL);
    lv_obj_remove_style_all(screen);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x101418), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    date_label = label(screen, "Waiting for time sync", &lv_font_montserrat_20, TEXT);
    lv_obj_set_pos(date_label, 24, 22);
    lv_obj_t *back = panel(372, 12, 84, 44, 10);
    lv_obj_add_flag(back, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(back, return_home, LV_EVENT_CLICKED, home);
    lv_obj_center(label(back, LV_SYMBOL_LEFT " Back", &lv_font_montserrat_16, TEXT));

    dial = panel((480 - DIAL_SIZE) / 2, 56, DIAL_SIZE, DIAL_SIZE, LV_RADIUS_CIRCLE);
    lv_obj_add_event_cb(dial, draw_dial, LV_EVENT_DRAW_MAIN, NULL);
    // 时分按实际字宽居中，秒数留定宽，避免每跳一秒整行跟着移动。
    lv_obj_t *row = panel(24, 328, 432, 60, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_column(row, 3, 0);
    digits = label(row, "--:--", &lv_font_montserrat_48, TEXT);
    seconds = label(row, ":--", &lv_font_montserrat_36, ORANGE);
    lv_obj_set_width(seconds, 60);
    lv_obj_set_style_translate_y(seconds, 11, 0);

    // 两块等宽预留区不接收点击，也不创建闹钟或倒计时任务。
    lv_obj_t *alarm = panel(24, 396, 211, 64, 12);
    lv_obj_t *countdown = panel(245, 396, 211, 64, 12);
    lv_obj_center(label(alarm, "Alarm   --:--", &lv_font_montserrat_18, MUTED));
    lv_obj_center(label(countdown, "Countdown   --:--", &lv_font_montserrat_18, MUTED));

    ticker = lv_timer_create(refresh, 200, NULL);
    lv_timer_pause(ticker);
    lv_obj_add_event_cb(screen, visibility_changed, LV_EVENT_SCREEN_LOADED, NULL);
    lv_obj_add_event_cb(screen, visibility_changed, LV_EVENT_SCREEN_UNLOADED, NULL);
#ifdef ESP_PLATFORM
    lv_port_watch_screen(screen, "clock");
#endif
}

static void open_clock(lv_event_t *event)
{
    lv_obj_t *home = lv_event_get_user_data(event);
    if (lv_scr_act() != home) return;
    if (!screen) create_clock(home);
    lv_scr_load(screen);
}

void indicator_clock_view_init(lv_obj_t *home)
{
    // 点击热区覆盖时分和 AM/PM。保留手势冒泡，让首页统一处理滑动并等待抬手。
    lv_obj_t *target = lv_obj_create(home);
    lv_obj_remove_style_all(target);
    lv_obj_set_pos(target, 16, 8);
    lv_obj_set_size(target, 202, 64);
    lv_obj_clear_flag(target, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(target, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(target, open_clock, LV_EVENT_CLICKED, home);
}
