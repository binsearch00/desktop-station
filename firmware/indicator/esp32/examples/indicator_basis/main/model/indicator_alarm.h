#pragma once

#include <stdbool.h>
#include <time.h>

// 单次闹钟保存一个绝对时间点，0 表示未设置。所有调用都由 LVGL 任务或持锁的初始化代码执行。
time_t indicator_alarm_next(time_t now, int hour, int minute);
void indicator_alarm_restore(void);
time_t indicator_alarm_target(void);
bool indicator_alarm_set(time_t target);
bool indicator_alarm_poll(time_t now);
