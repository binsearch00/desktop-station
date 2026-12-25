#pragma once

#include <stdbool.h>
#include <stdint.h>

// 倒计时只在本次开机中有效。运行时存截止时刻，暂停时保留精确到微秒的余量。
struct countdown {
    int64_t deadline_us;
    int64_t paused_us;
    unsigned duration_s;
};

bool countdown_start(struct countdown *timer, unsigned minutes, int64_t now_us);
bool countdown_toggle_pause(struct countdown *timer, int64_t now_us);
unsigned countdown_seconds_left(const struct countdown *timer, int64_t now_us);
