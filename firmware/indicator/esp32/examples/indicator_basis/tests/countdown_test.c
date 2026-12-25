// 在 Mac 上直接传入模拟的单调时间，不需要等待真实的 24 小时，也无需连接 D1S。
#include "indicator_countdown.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    const int64_t start = 6000000000000LL; // 已连续开机多日，超过 32 位毫秒范围。
    struct countdown timer = {0};
    assert(!countdown_start(&timer, 0, start));
    assert(!countdown_start(&timer, 1440, start));
    assert(!countdown_toggle_pause(&timer, start));

    // 遍历每个合法的分钟数，检查最后一微秒到结束的边界。
    for (unsigned minutes = 1; minutes < 24 * 60; ++minutes) {
        timer = (struct countdown){0};
        assert(countdown_start(&timer, minutes, start));
        assert(!countdown_start(&timer, 5, start));
        int64_t end = start + minutes * 60000000LL;
        assert(countdown_seconds_left(&timer, start) == minutes * 60);
        assert(countdown_seconds_left(&timer, start + 999999) == minutes * 60);
        assert(countdown_seconds_left(&timer, start + 1000000) == minutes * 60 - 1);
        assert(countdown_seconds_left(&timer, end - 1) == 1);
        assert(countdown_seconds_left(&timer, end) == 0);
        assert(!countdown_toggle_pause(&timer, end));
        assert(countdown_seconds_left(&timer, end + 3000000) == 0);
    }

    // 分两次暂停，分别保留 59.75 秒和 0.25 秒，避免把显示时取整的秒数写回计时器。
    timer = (struct countdown){0};
    assert(countdown_start(&timer, 1, start));
    assert(countdown_toggle_pause(&timer, start + 250000));
    const int64_t resume = start + 3600000000LL;
    assert(countdown_seconds_left(&timer, resume) == 60);
    assert(countdown_toggle_pause(&timer, resume));
    assert(countdown_toggle_pause(&timer, resume + 59500000));
    assert(countdown_seconds_left(&timer, resume + 80000000) == 1);
    assert(countdown_toggle_pause(&timer, resume + 80000000));
    assert(countdown_seconds_left(&timer, resume + 80249999) == 1);
    assert(countdown_seconds_left(&timer, resume + 80250000) == 0);
    puts("PASS: 1439 durations, boundary values, repeated pause and resume");
}
