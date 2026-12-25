#include "indicator_alarm_view.h"
#include "indicator_alarm.h"
#include "indicator_display.h"
#include "indicator_sensor.h"
#include "indicator_time.h"

enum {
    BG = 0x101418, PANEL = 0x191F26, TEXT = 0xF1F4F7, MUTED = 0xA9BDCF,
    MINT = 0x64E3CE, ORANGE = 0xFF985B,
};

static lv_obj_t *card_text, *editor, *hours, *minutes, *preview, *clear_button, *save_button;
static lv_obj_t *ring_panel, *ring_time;
static lv_timer_t *monitor;
static bool editing, ringing, preview_ready;
static uint32_t last_pulse;
static time_t preview_minute;

static lv_obj_t *caption(lv_obj_t *parent, const char *text, const lv_font_t *font,
                         uint32_t color, int y)
{
    lv_obj_t *obj = lv_label_create(parent);
    lv_label_set_text_static(obj, text);
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    lv_obj_align(obj, LV_ALIGN_TOP_MID, 0, y);
    return obj;
}

static lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    return obj;
}

static lv_obj_t *button(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color,
                        const char *text, lv_event_cb_t click)
{
    lv_obj_t *btn = box(parent, x, y, w, h, color);
    lv_obj_set_style_radius(btn, 12, 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_70, LV_STATE_PRESSED);
    lv_obj_center(caption(btn, text, &lv_font_montserrat_20, color == PANEL ? TEXT : BG, 0));
    lv_obj_add_event_cb(btn, click, LV_EVENT_CLICKED, NULL);
    return btn;
}

static void update_card(void)
{
    if (!card_text) return;
    time_t target = indicator_alarm_target();
    struct tm local;
    char when[32];
    if (target && localtime_r(&target, &local) && strftime(when, sizeof(when), "%b %d  %H:%M", &local)) {
        lv_label_set_text_fmt(card_text, LV_SYMBOL_BELL "  %s", when);
    } else {
        lv_label_set_text_static(card_text, LV_SYMBOL_BELL "  Alarm   " LV_SYMBOL_RIGHT);
    }
}

static time_t selected_time(time_t now)
{
    if (!indicator_time_display_ready()) return 0;
    return indicator_alarm_next(now, lv_roller_get_selected(hours), lv_roller_get_selected(minutes));
}

static void show_preview(lv_event_t *event)
{
    time_t now = time(NULL);
    time_t target = selected_time(now);
    preview_minute = now / 60;
    preview_ready = indicator_time_display_ready();
    struct tm local;
    char date[40];
    if (!target || !localtime_r(&target, &local) || !strftime(date, sizeof(date), "%a, %b %d  /  %H:%M", &local)) {
        lv_label_set_text_static(preview, "Waiting for time sync");
        return;
    }
    lv_label_set_text(preview, date);
}

static void close_editor(lv_event_t *event)
{
    editing = false;
    lv_obj_add_flag(editor, LV_OBJ_FLAG_HIDDEN);
}

static void save_or_clear(lv_event_t *event)
{
    if (!editing || ringing) return;
    bool clear = lv_event_get_target(event) == clear_button;
    // 重新计算，避免停留在设置页期间跨过选定分钟，保存了一个过去的时间。
    time_t target = clear ? 0 : selected_time(time(NULL));
    if (!clear && !target) {
        show_preview(NULL);
        return;
    }
    if (!indicator_alarm_set(target)) {
        lv_label_set_text_static(preview, "Save failed. Try again.");
        return;
    }
    update_card();
    close_editor(NULL);
}

static lv_obj_t *wheel(int x, int count)
{
    char options[60 * 3];
    for (int i = 0; i < count; ++i) {
        options[3*i] = '0' + i / 10;
        options[3*i + 1] = '0' + i % 10;
        options[3*i + 2] = i == count - 1 ? '\0' : '\n';
    }
    lv_obj_t *obj = lv_roller_create(editor);
    lv_obj_set_style_text_font(obj, &lv_font_montserrat_36, 0);
    lv_obj_set_style_text_line_space(obj, 16, 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(PANEL), 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(MUTED), 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(0x19443F), LV_PART_SELECTED);
    lv_obj_set_style_text_color(obj, lv_color_hex(MINT), LV_PART_SELECTED);
    // 无限滚轮会复制七份列表，60 分钟的大字列表会超出当前 LVGL 的坐标范围。
    lv_roller_set_options(obj, options, LV_ROLLER_MODE_NORMAL);
    lv_roller_set_visible_row_count(obj, 3);
    lv_obj_set_width(obj, 150);
    lv_obj_set_pos(obj, x, 115);
    lv_obj_add_event_cb(obj, show_preview, LV_EVENT_VALUE_CHANGED, NULL);
    return obj;
}

static void create_editor(lv_obj_t *clock)
{
    editor = box(clock, 0, 0, 480, 480, BG);
    caption(editor, "Alarm", &lv_font_montserrat_24, TEXT, 24);
    button(editor, 24, 14, 104, 48, PANEL, LV_SYMBOL_LEFT " Back", close_editor);
    lv_obj_align(caption(editor, "Hour", &lv_font_montserrat_16, MUTED, 0), LV_ALIGN_TOP_MID, -100, 83);
    lv_obj_align(caption(editor, "Minute", &lv_font_montserrat_16, MUTED, 0), LV_ALIGN_TOP_MID, 100, 83);
    hours = wheel(65, 24);
    minutes = wheel(265, 60);
    caption(editor, ":", &lv_font_montserrat_36, TEXT, 174);
    caption(editor, "Rings once", &lv_font_montserrat_16, MUTED, 303);
    preview = caption(editor, "", &lv_font_montserrat_22, MINT, 333);
    clear_button = button(editor, 24, 390, 204, 66, PANEL, "Clear", save_or_clear);
    save_button = button(editor, 252, 390, 204, 66, MINT, "Save", save_or_clear);
}

static void open_editor(lv_event_t *event)
{
    if (!monitor || ringing || editing) return;
    if (!editor) create_editor(lv_obj_get_parent(lv_event_get_target(event)));
    time_t target = indicator_alarm_target();
    time_t initial = target ? target : time(NULL) + 60;
    struct tm local = {0};
    localtime_r(&initial, &local);
    lv_roller_set_selected(hours, local.tm_hour, LV_ANIM_OFF);
    lv_roller_set_selected(minutes, local.tm_min, LV_ANIM_OFF);
    if (target) lv_obj_clear_flag(clear_button, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(clear_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_x(save_button, target ? 252 : 24);
    lv_obj_set_width(save_button, target ? 204 : 432);
    show_preview(NULL);
    editing = true;
    lv_obj_clear_flag(editor, LV_OBJ_FLAG_HIDDEN);
}

static void stop_ring(lv_event_t *event)
{
    if (!ringing) return;
    ringing = false;
    indicator_sensor_beep(0);
    lv_obj_add_flag(ring_panel, LV_OBJ_FLAG_HIDDEN);
    indicator_display_alarm(false);
    ESP_LOGI("alarm", "stopped");
}

static void pulse(void)
{
    last_pulse = lv_tick_get();
    if (!indicator_sensor_beep(250)) ESP_LOGW("alarm", "buzzer command failed");
}

static void start_ring(time_t target)
{
    if (editing) close_editor(NULL);
    // 独立系统层覆盖各页面和息屏遮罩，停止后恢复原页面，无需重新加载或删除它。
    if (!ring_panel) {
        ring_panel = box(lv_layer_sys(), 0, 0, 480, 480, BG);
        caption(ring_panel, LV_SYMBOL_BELL, &lv_font_montserrat_48, ORANGE, 78);
        caption(ring_panel, "Alarm", &lv_font_montserrat_24, TEXT, 151);
        ring_time = caption(ring_panel, "", &lv_font_montserrat_48, TEXT, 205);
        button(ring_panel, 60, 332, 360, 90, ORANGE, "Stop", stop_ring);
    }
    struct tm local = {0};
    localtime_r(&target, &local);
    lv_label_set_text_fmt(ring_time, "%02d:%02d", local.tm_hour, local.tm_min);
    // 响铃时手指可能还按在下层按钮上，先让这次触摸结束。
    for (lv_indev_t *dev = lv_indev_get_next(NULL); dev; dev = lv_indev_get_next(dev)) {
        if (dev->proc.state == LV_INDEV_STATE_PRESSED) lv_indev_wait_release(dev);
    }
    ringing = true;
    lv_obj_clear_flag(ring_panel, LV_OBJ_FLAG_HIDDEN);
    indicator_display_alarm(true);
    pulse();
}

static void poll_alarm(lv_timer_t *timer)
{
    if (ringing) {
        if (lv_tick_elaps(last_pulse) >= 1000) pulse();
        return;
    }
    time_t target = indicator_alarm_target();
    if (!target && !editing) return;
    time_t now = time(NULL);
    if (editing && (now / 60 != preview_minute || preview_ready != indicator_time_display_ready())) {
        show_preview(NULL);
    }
    if (!target || !indicator_time_display_ready()) return;
    bool due = indicator_alarm_poll(now);
    if (indicator_alarm_target() != target) update_card();
    if (due) start_ring(target);
}

static void clock_loaded(lv_event_t *event)
{
    // 用户可能在 Date & Time 中改过时区，按新时区展示同一个触发时刻。
    update_card();
}

void indicator_alarm_view_bind(lv_obj_t *card)
{
    card_text = caption(card, "", &lv_font_montserrat_18, MINT, 0);
    lv_obj_center(card_text);
    update_card();
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(card, open_editor, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(lv_obj_get_parent(card), clock_loaded, LV_EVENT_SCREEN_LOADED, NULL);
}

void indicator_alarm_view_init(void)
{
    indicator_alarm_restore();
    update_card();
    monitor = lv_timer_create(poll_alarm, 250, NULL);
}

void indicator_alarm_view_shutdown(void)
{
    if (monitor) lv_timer_pause(monitor);
    stop_ring(NULL);
}

// 四色条测试会暂停整个 LVGL 调度。到点时需让出显示，才能及时执行定时器、接收 Stop。
bool indicator_alarm_needs_display(void)
{
    time_t target = indicator_alarm_target();
    return ringing || (target && indicator_time_display_ready() && time(NULL) >= target);
}
