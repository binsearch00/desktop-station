#include "indicator_alarm_view.h"
#include "indicator_alarm.h"
#include "indicator_display.h"
#include "indicator_sensor.h"
#include "indicator_time.h"
#include "indicator_countdown_view.h"
#include "clock_widgets.h"

static lv_obj_t *card_text, *editor, *hours, *minutes, *preview, *clear_button, *save_button;
static lv_obj_t *ring_panel, *ring_title, *ring_time;
static time_t ringing_alarm;
static unsigned ringing_minutes;
static lv_timer_t *monitor;
static bool editing, ringing, preview_ready;
static bool waiting_for_default;
static uint32_t last_pulse;
static time_t preview_minute;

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

static void set_wheels(time_t initial)
{
    struct tm local = {0};
    if (initial) localtime_r(&initial, &local);
    lv_roller_set_selected(hours, local.tm_hour, LV_ANIM_OFF);
    lv_roller_set_selected(minutes, local.tm_min, LV_ANIM_OFF);
}

static time_t selected_time(time_t now)
{
    return indicator_alarm_next(now, lv_roller_get_selected(hours), lv_roller_get_selected(minutes));
}

static void show_preview(lv_event_t *event)
{
    // 校时前已手动拨过滚轮就保留用户选择，否则首次校时后默认选下一分钟。
    if (event) waiting_for_default = false;
    preview_ready = indicator_time_display_ready();
    time_t now = time(NULL);
    if (waiting_for_default && preview_ready) {
        set_wheels(now + 60);
        waiting_for_default = false;
    }
    time_t target = preview_ready ? selected_time(now) : 0;
    preview_minute = now / 60;
    struct tm local;
    char date[40];
    if (!target || !localtime_r(&target, &local) || !strftime(date, sizeof(date), "%a, %b %d  /  %H:%M", &local)) {
        lv_obj_add_state(save_button, LV_STATE_DISABLED);
        lv_label_set_text_static(preview, "Waiting for time sync");
        return;
    }
    lv_obj_clear_state(save_button, LV_STATE_DISABLED);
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
    bool ready = indicator_time_display_ready();
    time_t now = time(NULL);
    time_t current = indicator_alarm_target();
    // 触摸与轮询的先后顺序不固定，已到点的预约应先交给响铃逻辑处理。
    if (current && ready && now >= current) return;
    // 重新计算，避免停留在设置页期间跨过选定分钟，保存了一个过去的时间。
    time_t target = !clear && ready ? selected_time(now) : 0;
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

static void create_editor(lv_obj_t *clock)
{
    editor = clock_box(clock, 0, 0, 480, 480, BG);
    clock_caption(editor, "Alarm", &lv_font_montserrat_24, TEXT, 24);
    clock_button(editor, 24, 14, 104, 48, PANEL, LV_SYMBOL_LEFT " Back", close_editor);
    lv_obj_align(clock_caption(editor, "Hour", &lv_font_montserrat_16, MUTED, 0), LV_ALIGN_TOP_MID, -100, 83);
    lv_obj_align(clock_caption(editor, "Minute", &lv_font_montserrat_16, MUTED, 0), LV_ALIGN_TOP_MID, 100, 83);
    hours = clock_wheel(editor, 65, 24, show_preview);
    minutes = clock_wheel(editor, 265, 60, show_preview);
    clock_caption(editor, ":", &lv_font_montserrat_36, TEXT, 174);
    clock_caption(editor, "Rings once", &lv_font_montserrat_16, MUTED, 303);
    preview = clock_caption(editor, "", &lv_font_montserrat_22, MINT, 333);
    clear_button = clock_button(editor, 24, 390, 204, 66, PANEL, "Clear", save_or_clear);
    save_button = clock_button(editor, 252, 390, 204, 66, MINT, "Save", save_or_clear);
    lv_obj_set_style_bg_color(save_button, lv_color_hex(0x43515E), LV_STATE_DISABLED);
}

static void open_editor(lv_event_t *event)
{
    if (!monitor || ringing || editing) return;
    if (!editor) create_editor(lv_obj_get_parent(lv_event_get_target(event)));
    time_t target = indicator_alarm_target();
    waiting_for_default = !target;
    // 未校时且没有预约时先显示 00:00，show_preview 会在时间可用后补上默认值。
    set_wheels(target);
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
    ringing_alarm = 0;
    ringing_minutes = 0;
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

static void start_ring(time_t target, unsigned elapsed_minutes)
{
    // 两种提醒可以同时存在。先到的一项还在响时，另一项到点就合并到同一个 Stop。
    if (target) ringing_alarm = target;
    if (elapsed_minutes) ringing_minutes = elapsed_minutes;
    if (target && editing) close_editor(NULL);
    // 独立系统层覆盖各页面和息屏遮罩，停止后恢复原页面，无需重新加载或删除它。
    if (!ring_panel) {
        ring_panel = clock_box(lv_layer_sys(), 0, 0, 480, 480, BG);
        clock_caption(ring_panel, LV_SYMBOL_BELL, &lv_font_montserrat_48, ORANGE, 78);
        ring_title = clock_caption(ring_panel, "", &lv_font_montserrat_24, TEXT, 151);
        ring_time = clock_caption(ring_panel, "", &lv_font_montserrat_48, TEXT, 205);
        clock_button(ring_panel, 60, 332, 360, 90, ORANGE, "Stop", stop_ring);
    }
    if (ringing_alarm) {
        struct tm local = {0};
        localtime_r(&ringing_alarm, &local);
        lv_label_set_text_static(ring_title, ringing_minutes ? "Alarm + Countdown" : "Alarm");
        lv_label_set_text_fmt(ring_time, "%02d:%02d", local.tm_hour, local.tm_min);
    } else {
        lv_label_set_text_static(ring_title, "Countdown finished");
        lv_label_set_text_fmt(ring_time, "%u min", ringing_minutes);
    }
    // 新提醒出现时手指可能还按在底层按钮或上一个提醒的 Stop 上。
    // 等待这次抬手后再接受新的 Stop，允许用户立刻主动停止。
    clock_reset_tap();
    for (lv_indev_t *dev = lv_indev_get_next(NULL); dev; dev = lv_indev_get_next(dev)) {
        if (dev->proc.state == LV_INDEV_STATE_PRESSED) lv_indev_wait_release(dev);
    }
    if (ringing) return;
    ringing = true;
    lv_obj_clear_flag(ring_panel, LV_OBJ_FLAG_HIDDEN);
    indicator_display_alarm(true);
    pulse();
}

static void poll_alarm(lv_timer_t *timer)
{
    indicator_alarm_retry_clear();
    // 倒计时无需等待校时，闹钟正在响时也要继续检查它的截止点。
    unsigned elapsed_minutes = indicator_countdown_poll();
    time_t target = indicator_alarm_target();
    bool due = false;
    if (target || editing) {
        time_t now = time(NULL);
        if (editing && (now / 60 != preview_minute || preview_ready != indicator_time_display_ready())) {
            show_preview(NULL);
        }
        if (target && indicator_time_display_ready()) {
            due = indicator_alarm_poll(now);
            if (indicator_alarm_target() != target) update_card();
        }
    }
    if (due || elapsed_minutes) start_ring(due ? target : 0, elapsed_minutes);
    if (ringing && lv_tick_elaps(last_pulse) >= 1000) pulse();
}

static void clock_loaded(lv_event_t *event)
{
    // 用户可能在 Date & Time 中改过时区，按新时区展示同一个触发时刻。
    update_card();
}

void indicator_alarm_view_bind(lv_obj_t *card)
{
    card_text = clock_caption(card, "", &lv_font_montserrat_18, MINT, 0);
    lv_obj_center(card_text);
    update_card();
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    clock_bind_action(card, open_editor);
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
    return ringing || indicator_countdown_due() ||
           (target && indicator_time_display_ready() && time(NULL) >= target);
}
