#include "indicator_alarm.h"
#include "indicator_storage.h"
#include "esp_timer.h"
#include "nvs.h"
#include <stdint.h>

#define ALARM_KEY "alarm-once-v1"
static time_t target_time;
static bool restored;
static unsigned clear_retries;
static int64_t retry_at_us;

// 选择的时分一律对应第 0 秒。同一分钟已经开始，就选下一个日历日。
time_t indicator_alarm_next(time_t now, int hour, int minute)
{
    struct tm local;
    if (hour < 0 || hour > 23 || minute < 0 || minute > 59 || !localtime_r(&now, &local)) return 0;
    if (hour * 60 + minute <= local.tm_hour * 60 + local.tm_min) ++local.tm_mday;
    local.tm_hour = hour;
    local.tm_min = minute;
    local.tm_sec = 0;
    local.tm_isdst = -1;
    time_t next = mktime(&local);
    return next > now && next > 0 ? next : 0;
}

void indicator_alarm_restore(void)
{
    clear_retries = 0;
    target_time = 0;
    restored = false;
    int64_t saved = 0;
    size_t size = sizeof(saved);
    esp_err_t err = indicator_storage_read(ALARM_KEY, &saved, &size);
    if (err == ESP_ERR_NVS_NOT_FOUND) return;
    // 不让损坏或长度异常的记录进入日期格式化逻辑。上限取公元 9999 年末。
    if (err != ESP_OK || size != sizeof(saved) || saved < 0 || saved > 253402300799LL) {
        ESP_LOGW("alarm", "cannot restore alarm (%d)", err);
        return;
    }
    if (saved) {
        target_time = saved;
        restored = true;
        ESP_LOGI("alarm", "restored, waiting for clock");
    }
}

time_t indicator_alarm_target(void)
{
    return target_time;
}

bool indicator_alarm_set(time_t target)
{
    // 保存成功后才替换内存中的旧闹钟。滚动选时不会写 Flash。
    int64_t saved = target;
    if (indicator_storage_write(ALARM_KEY, &saved, sizeof(saved)) != ESP_OK) {
        ESP_LOGW("alarm", "failed to store alarm");
        return false;
    }
    target_time = target;
    // 新预约一旦写入成功，旧预约的清理任务必须取消。
    clear_retries = 0;
    restored = false;
    ESP_LOGI("alarm", "target=%lld", (long long)target);
    return true;
}

void indicator_alarm_retry_clear(void)
{
    if (!clear_retries || esp_timer_get_time() < retry_at_us) return;
    --clear_retries;
    if (!indicator_alarm_set(0)) {
        retry_at_us = esp_timer_get_time() + 5000000LL;
        if (!clear_retries) ESP_LOGW("alarm", "clear failed, restart may replay alarm");
    }
}

bool indicator_alarm_poll(time_t now)
{
    if (!target_time) return false;
    // 冷启动后首次校时，错过整分钟的旧闹钟直接作废。运行中跨过整秒也能触发。
    bool expired = restored && difftime(now, target_time) >= 60;
    restored = false;
    if (now < target_time) return false;
    // 先消费再响铃。即使存储异常，也不能在同一次运行中反复触发。
    if (!indicator_alarm_set(0)) {
        target_time = 0;
        // 先响铃，后台以单调时间限次重试，避免每次界面轮询都写 Flash。
        clear_retries = 3;
        retry_at_us = esp_timer_get_time() + 1000000LL;
    }
    ESP_LOGI("alarm", "%s", expired ? "expired during restart" : "ringing");
    return !expired;
}
