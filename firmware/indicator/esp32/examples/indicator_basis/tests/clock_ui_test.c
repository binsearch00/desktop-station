// 480×480 离屏测试。系统时间、经过时间和触摸输入独立推进，覆盖真机较难复现的时序。
#include "indicator_alarm.h"
#include "indicator_alarm_view.h"
#include "indicator_clock_view.h"
#include "indicator_countdown_view.h"
#include "indicator_display.h"
#include "indicator_sensor.h"
#include "indicator_storage.h"
#include "indicator_time.h"
#include "esp_timer.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

static time_t wall;
static int64_t elapsed_us, saved;
static bool synced, fail_write, awake, pressed;
static unsigned writes, stops;
static lv_point_t point;

time_t mock_time(time_t *out) { if (out) *out = wall; return wall; }
int64_t esp_timer_get_time(void) { return elapsed_us; }
bool indicator_time_display_ready(void) { return synced; }
void indicator_display_alarm(bool on) { awake = on; }
bool indicator_sensor_beep(uint32_t ms)
{
    assert(ms == 0 || ms == 250);
    if (!ms) ++stops;
    return true;
}

esp_err_t indicator_storage_write(char *key, void *data, size_t size)
{
    assert(size == sizeof(saved));
    ++writes;
    if (fail_write) return ESP_FAIL;
    memcpy(&saved, data, size);
    return ESP_OK;
}

esp_err_t indicator_storage_read(char *key, void *data, size_t *size)
{
    assert(*size == sizeof(saved));
    memcpy(data, &saved, sizeof(saved));
    return ESP_OK;
}

static void flush(lv_disp_drv_t *driver, const lv_area_t *area, lv_color_t *pixels)
{
    lv_disp_flush_ready(driver);
}

static void pointer(lv_indev_drv_t *driver, lv_indev_data_t *data)
{
    data->point = point;
    data->state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void tick(unsigned ms)
{
    lv_tick_inc(ms);
    lv_timer_handler();
}

static void settle(void)
{
    for (int i = 0; i < 12; ++i) tick(25);
}

static void touch(int x, int y, bool down)
{
    point = (lv_point_t){x, y};
    pressed = down;
    tick(35);
}

static void tap(int x, int y)
{
    touch(x, y, true);
    touch(x, y, false);
    settle();
}

static void double_tap(int x, int y)
{
    touch(x, y, true);
    touch(x, y, false);
    tap(x, y);
}

static void test_storage(void)
{
    assert(indicator_alarm_set(wall + 1));
    fail_write = true;
    ++wall;
    settle();
    assert(awake && !indicator_alarm_target());
    fail_write = false;
    tap(240, 375);
    elapsed_us += 1000000;
    settle();
    indicator_alarm_restore();
    assert(!indicator_alarm_target());

    // 旧闹钟清除失败后，如果用户又设了新闹钟，重试不能删掉新预约。
    assert(indicator_alarm_set(wall + 1));
    fail_write = true;
    ++wall;
    settle();
    fail_write = false;
    tap(240, 375);
    assert(indicator_alarm_set(wall + 120));
    elapsed_us += 6000000;
    settle();
    indicator_alarm_restore();
    assert(indicator_alarm_target() == wall + 120);

    // 持续失败也只允许三次后台重试。
    fail_write = true;
    unsigned before = writes;
    wall += 120;
    settle();
    for (int i = 0; i < 8; ++i) {
        elapsed_us += 5000000;
        settle();
    }
    assert(awake && writes == before + 4);
    fail_write = false;
    tap(240, 375);
    assert(indicator_alarm_set(0));
}

static void test_editor(void)
{
    time_t valid = wall;
    wall = 0;
    synced = false;
    double_tap(120, 425);
    tap(350, 420);
    assert(!indicator_alarm_target());
    wall = valid;
    synced = true;
    settle();
    tap(350, 420);
    assert(indicator_alarm_target() == valid - valid % 60 + 60);
    double_tap(120, 425);
    assert(indicator_alarm_target());
    tap(120, 425); // 正常单击 Clear
    assert(!indicator_alarm_target());
    double_tap(120, 425);
    assert(!indicator_alarm_target());
    tap(72, 35);

    // 未校时时主动拨动分钟滚轮，校时后保留手选的 00:01。
    wall = 0;
    synced = false;
    tap(120, 425);
    tap(340, 254);
    wall = valid;
    synced = true;
    settle();
    tap(350, 420);
    assert(indicator_alarm_target() == indicator_alarm_next(wall, 0, 1));

    // 在到点和下一次轮询之间按 Clear，不能吞掉已经到期的提醒。
    tap(120, 425);
    wall = indicator_alarm_target();
    tap(120, 425);
    assert(awake && !indicator_alarm_target());
    tap(240, 375);
}

static void test_overlap(bool alarm_first)
{
    double_tap(350, 425);
    elapsed_us += 25 * 60000000LL;
    settle();
    assert(!awake); // 快速连点入口不能偷跑默认的 25 分钟。
    tap(64, 332);
    tap(240, 425);
    assert(indicator_alarm_set(wall + 300));
    if (alarm_first) wall += 300;
    else elapsed_us += 300000000;
    settle();
    assert(awake);
    unsigned before = stops;
    touch(240, 375, true);
    if (alarm_first) elapsed_us += 300000000;
    else wall += 300;
    settle();
    touch(240, 375, false);
    settle();
    assert(awake && stops == before && !indicator_alarm_target() && !indicator_countdown_due());
    tap(240, 375);
    assert(!awake && stops == before + 1);
}

int main(void)
{
    setenv("TZ", "UTC-8", 1);
    tzset();
    wall = 1800000000;
    synced = true;
    lv_init();
    static lv_color_t pixels[480 * 32];
    lv_disp_draw_buf_t draw;
    lv_disp_draw_buf_init(&draw, pixels, NULL, 480 * 32);
    lv_disp_drv_t driver;
    lv_disp_drv_init(&driver);
    driver.hor_res = driver.ver_res = 480;
    driver.draw_buf = &draw;
    driver.flush_cb = flush;
    assert(lv_disp_drv_register(&driver));
    lv_indev_drv_t input;
    lv_indev_drv_init(&input);
    input.type = LV_INDEV_TYPE_POINTER;
    input.read_cb = pointer;
    assert(lv_indev_drv_register(&input));
    indicator_alarm_view_init();
    indicator_clock_view_init(lv_scr_act());
    settle();
    tap(70, 36);
    test_storage();
    test_editor();
    test_overlap(false);
    test_overlap(true);
    puts("PASS clock UI, storage retry limit, sync, double taps, deadline, overlapping alerts");
}
