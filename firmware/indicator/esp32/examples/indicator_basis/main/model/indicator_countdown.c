#include "indicator_countdown.h"

#define US_PER_SECOND 1000000LL

bool countdown_start(struct countdown *timer, unsigned minutes, int64_t now_us)
{
    if (timer->duration_s || !minutes || minutes >= 24 * 60) return false;
    timer->duration_s = minutes * 60;
    timer->deadline_us = now_us + timer->duration_s * US_PER_SECOND;
    return true;
}

bool countdown_toggle_pause(struct countdown *timer, int64_t now_us)
{
    if (!timer->duration_s) return false;
    if (timer->paused_us) {
        timer->deadline_us = now_us + timer->paused_us;
        timer->paused_us = 0;
    } else {
        if (timer->deadline_us <= now_us) return false;
        timer->paused_us = timer->deadline_us - now_us;
    }
    return true;
}

unsigned countdown_seconds_left(const struct countdown *timer, int64_t now_us)
{
    int64_t left = timer->paused_us ? timer->paused_us : timer->deadline_us - now_us;
    // 向上取整，最后一秒仍显示 00:01。界面刷新延迟不累计到下一秒。
    return left > 0 ? (unsigned)((left + US_PER_SECOND - 1) / US_PER_SECOND) : 0;
}
