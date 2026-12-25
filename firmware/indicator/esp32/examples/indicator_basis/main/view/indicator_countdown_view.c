#include "indicator_countdown_view.h"
#include "indicator_countdown.h"
#include "clock_widgets.h"
#include "esp_timer.h"
#include "config.h"
#include <stdio.h>

static const unsigned presets[] = {5, 10, 25, 30, 45};
#define PRESET_COUNT (sizeof(presets) / sizeof(presets[0]))

static struct countdown timer;
static lv_obj_t *clock_screen, *card_text, *editor, *hours, *minutes, *start_button;
static lv_obj_t *choices[PRESET_COUNT];
static lv_obj_t *running, *remaining, *status, *progress, *pause_text;
static unsigned last_duration = 25, displayed_seconds;

static unsigned selected_minutes(void)
{
    return 60U * lv_roller_get_selected(hours) + lv_roller_get_selected(minutes);
}

static void selection_changed(lv_event_t *event)
{
    unsigned selected = selected_minutes();
    for (unsigned i = 0; i < PRESET_COUNT; ++i) {
        bool chosen = selected == presets[i];
        lv_obj_set_style_bg_color(choices[i], lv_color_hex(chosen ? 0x19443F : PANEL), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(choices[i], 0), lv_color_hex(chosen ? MINT : TEXT), 0);
    }
    if (selected) lv_obj_clear_state(start_button, LV_STATE_DISABLED);
    else lv_obj_add_state(start_button, LV_STATE_DISABLED);
}

static void select_duration(unsigned total)
{
    lv_roller_set_selected(hours, total / 60, LV_ANIM_OFF);
    lv_roller_set_selected(minutes, total % 60, LV_ANIM_OFF);
    selection_changed(NULL);
}

static void choose_preset(lv_event_t *event)
{
    for (unsigned i = 0; i < PRESET_COUNT; ++i) {
        if (lv_event_get_target(event) == choices[i]) {
            select_duration(presets[i]);
            return;
        }
    }
}

static void idle_card(void)
{
    lv_label_set_text_static(card_text, "Countdown  " LV_SYMBOL_RIGHT);
}

static void render_remaining(unsigned seconds)
{
    char text[16];
    if (seconds >= 3600) {
        snprintf(text, sizeof(text), "%02u:%02u:%02u", seconds / 3600, seconds / 60 % 60, seconds % 60);
    } else {
        snprintf(text, sizeof(text), "%02u:%02u", seconds / 60, seconds % 60);
    }
    displayed_seconds = seconds;
    lv_label_set_text(remaining, text);
    lv_label_set_text_fmt(card_text, "%s  %s", timer.paused_us ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY, text);
    // 进度用角度表示，避免超过 LVGL 8 的 16 位控件数值范围。
    lv_arc_set_value(progress, (seconds * 360 + timer.duration_s - 1) / timer.duration_s);
}

static void update_controls(void)
{
    bool paused = timer.paused_us != 0;
    lv_label_set_text_static(pause_text, paused ? "Resume" : "Pause");
    lv_label_set_text_static(status, paused ? "Paused" : "Remaining");
    lv_obj_set_style_arc_color(progress, lv_color_hex(paused ? ORANGE : MINT), LV_PART_INDICATOR);
}

static void toggle_pause(lv_event_t *event)
{
    int64_t now = esp_timer_get_time();
    if (!countdown_toggle_pause(&timer, now)) return;
    update_controls();
    render_remaining(countdown_seconds_left(&timer, now));
    ESP_LOGI("countdown", "%s", timer.paused_us ? "paused" : "resumed");
}

static void finish(void)
{
    timer = (struct countdown){0};
    lv_obj_add_flag(running, LV_OBJ_FLAG_HIDDEN);
    idle_card();
}

static void cancel(lv_event_t *event)
{
    if (!timer.duration_s || indicator_countdown_due()) return;
    finish();
    ESP_LOGI("countdown", "cancelled");
}

static void back(lv_event_t *event)
{
    // 仅收起当前面板，计时仍由全局定时器检查。
    lv_obj_add_flag(lv_obj_get_parent(lv_event_get_target(event)), LV_OBJ_FLAG_HIDDEN);
}

static lv_obj_t *new_panel(void)
{
    lv_obj_t *panel = clock_box(clock_screen, 0, 0, 480, 480, BG);
    clock_button(panel, 24, 14, 104, 48, PANEL, LV_SYMBOL_LEFT " Back", back);
    clock_caption(panel, "Countdown", &lv_font_montserrat_24, TEXT, 24);
    return panel;
}

static void create_running(void)
{
    running = new_panel();
    progress = lv_arc_create(running);
    lv_obj_set_size(progress, 280, 280);
    lv_obj_set_pos(progress, 100, 82);
    lv_obj_remove_style(progress, NULL, LV_PART_KNOB);
    lv_obj_clear_flag(progress, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_arc_set_rotation(progress, 270);
    lv_arc_set_bg_angles(progress, 0, 360);
    lv_arc_set_range(progress, 0, 360);
    lv_obj_set_style_arc_width(progress, 9, 0);
    lv_obj_set_style_arc_width(progress, 9, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(progress, lv_color_hex(0x26323B), 0);
    status = clock_caption(running, "", &lv_font_montserrat_18, MUTED, 164);
    remaining = clock_caption(running, "", &lv_font_montserrat_48, TEXT, 202);
    clock_button(running, 24, 390, 204, 66, PANEL, "Cancel", cancel);
    lv_obj_t *pause = clock_button(running, 252, 390, 204, 66, MINT, "Pause", toggle_pause);
    pause_text = lv_obj_get_child(pause, 0);
}

static void start(lv_event_t *event)
{
    unsigned selected = selected_minutes();
    if (!countdown_start(&timer, selected, esp_timer_get_time())) return;
    last_duration = selected;
    lv_obj_add_flag(editor, LV_OBJ_FLAG_HIDDEN);
    if (!running) create_running();
    update_controls();
    render_remaining(timer.duration_s);
    lv_obj_clear_flag(running, LV_OBJ_FLAG_HIDDEN);
    ESP_LOGI("countdown", "started %u min", selected);
}

static void create_editor(void)
{
    editor = new_panel();
    lv_obj_align(clock_caption(editor, "Hours", &lv_font_montserrat_16, MUTED, 0), LV_ALIGN_TOP_MID, -100, 83);
    lv_obj_align(clock_caption(editor, "Minutes", &lv_font_montserrat_16, MUTED, 0), LV_ALIGN_TOP_MID, 100, 83);
    hours = clock_wheel(editor, 65, 24, selection_changed);
    minutes = clock_wheel(editor, 265, 60, selection_changed);
    clock_caption(editor, ":", &lv_font_montserrat_36, TEXT, 174);
    for (unsigned i = 0; i < PRESET_COUNT; ++i) {
        choices[i] = clock_button(editor, 24 + 88 * i, 308, 80, 58, PANEL, "", choose_preset);
        lv_label_set_text_fmt(lv_obj_get_child(choices[i], 0), "%um", presets[i]);
    }
    start_button = clock_button(editor, 24, 390, 432, 66, MINT, "Start", start);
    lv_obj_set_style_bg_color(start_button, lv_color_hex(0x43515E), LV_STATE_DISABLED);
}

static void open_countdown(lv_event_t *event)
{
    if (timer.duration_s) {
        lv_obj_clear_flag(running, LV_OBJ_FLAG_HIDDEN);
    } else {
        if (!editor) create_editor();
        select_duration(last_duration);
        lv_obj_clear_flag(editor, LV_OBJ_FLAG_HIDDEN);
    }
}

void indicator_countdown_view_bind(lv_obj_t *card)
{
    clock_screen = lv_obj_get_parent(card);
    card_text = clock_caption(card, "", &lv_font_montserrat_18, MINT, 0);
    lv_obj_center(card_text);
    idle_card();
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(card, open_countdown, LV_EVENT_CLICKED, NULL);
}

bool indicator_countdown_due(void)
{
    return timer.duration_s && !countdown_seconds_left(&timer, esp_timer_get_time());
}

unsigned indicator_countdown_poll(void)
{
    if (!timer.duration_s || timer.paused_us) return 0;
    unsigned left = countdown_seconds_left(&timer, esp_timer_get_time());
    if (!left) {
        unsigned elapsed_minutes = timer.duration_s / 60;
        finish();
        ESP_LOGI("countdown", "finished");
        return elapsed_minutes;
    }
    if (left != displayed_seconds) render_remaining(left);
    return 0;
}
