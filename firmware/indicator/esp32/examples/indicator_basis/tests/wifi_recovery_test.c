// 用模拟开机时间推进多轮重试，测试不访问真实网络、设备或 Wi-Fi 设置。
#include "wifi_recovery.h"
#include <assert.h>
#include <stdio.h>

#define SECOND 1000000LL

static void no_lease(void)
{
    struct wifi_recovery s;
    int64_t t = 7000000000000LL;
    wifi_recovery_reset(&s, true, t);
    const unsigned delays[] = {30, 60, 120, 240, 240};
    for (unsigned i = 0; i < sizeof(delays) / sizeof(delays[0]); ++i) {
        // 模拟接入成功，但持续没有 DHCP 应答。频繁唤醒和扫描都不能提前触发重连。
        assert(wifi_recovery_step(&s, t, true, false, false) == STATION_NONE);
        assert(s.phase == STATION_WAIT_IP && wifi_retry_seconds(&s, t) == delays[i]);
        t += delays[i] * SECOND;
        for (int j = 0; j < 100; ++j) {
            assert(wifi_recovery_step(&s, t - 1, true, false, false) == STATION_NONE);
        }
        assert(wifi_retry_seconds(&s, t - 1) == 1);
        assert(wifi_recovery_step(&s, t, true, false, false) == STATION_RESTART);
        assert(s.phase == STATION_JOINING);
        t += SECOND;
    }
    assert(wifi_recovery_step(&s, t, true, false, false) == STATION_NONE);
    t = s.deadline_us;
    assert(wifi_recovery_step(&s, t, true, true, true) == STATION_NONE);
    assert(s.phase == STATION_IP_READY);
    assert(wifi_recovery_step(&s, t + 86400 * SECOND, true, true, false) == STATION_NONE);
    // 在线时丢失地址重新进入等待，前一次故障的退避已清零。
    t += 86401 * SECOND;
    assert(wifi_recovery_step(&s, t, true, false, false) == STATION_NONE);
    assert(s.phase == STATION_WAIT_IP && wifi_retry_seconds(&s, t) == 30);
}

static void link_loss(void)
{
    struct wifi_recovery s;
    int64_t t = 0;
    wifi_recovery_reset(&s, true, t);
    assert(wifi_recovery_step(&s, t, true, true, false) == STATION_NONE);
    const unsigned delays[] = {2, 4, 8, 16, 32, 60, 60};
    for (unsigned i = 0; i < sizeof(delays) / sizeof(delays[0]); ++i) {
        // 即使网卡缓存了旧地址，只要接入点断开就必须判为掉线。
        assert(wifi_recovery_step(&s, t, false, true, true) == STATION_NONE);
        assert(s.phase == STATION_RETRY_WAIT && wifi_retry_seconds(&s, t) == delays[i]);
        t += delays[i] * SECOND;
        assert(wifi_recovery_step(&s, t - 1, false, false, true) == STATION_NONE);
        assert(wifi_recovery_step(&s, t, false, false, false) == STATION_CONNECT);
        assert(s.phase == STATION_JOINING);
    }
    assert(wifi_recovery_step(&s, t + 20 * SECOND, false, false, false) == STATION_RESTART);
    assert(wifi_recovery_step(&s, t + 21 * SECOND, true, true, false) == STATION_NONE);
    assert(s.phase == STATION_IP_READY);
}

static void manual_change(void)
{
    struct wifi_recovery s;
    wifi_recovery_reset(&s, true, 0);
    assert(wifi_recovery_step(&s, 0, true, false, false) == STATION_NONE);
    // 删除网络后旧事件再到达，不能恢复旧连接。
    wifi_recovery_reset(&s, false, SECOND);
    assert(wifi_recovery_step(&s, 30 * SECOND, true, true, false) == STATION_NONE);
    assert(wifi_recovery_step(&s, 31 * SECOND, false, false, true) == STATION_NONE);
    assert(s.phase == STATION_UNCONFIGURED);
    wifi_recovery_reset(&s, true, 32 * SECOND);
    assert(wifi_recovery_step(&s, 33 * SECOND, true, false, false) == STATION_NONE);
    wifi_recovery_reset(&s, true, 62 * SECOND);
    assert(wifi_recovery_step(&s, 63 * SECOND, true, false, false) == STATION_NONE);
    assert(wifi_retry_seconds(&s, 63 * SECOND) == 30);
}

int main(void)
{
    no_lease();
    link_loss();
    manual_change();
    puts("PASS Wi-Fi: DHCP timeouts, backoff, late lease, lease loss, disconnect, join timeout, forget, switch");
}
