#include "wifi_recovery.h"

#define SECOND 1000000LL

// 只用开机后的单调时间。断网时没有 NTP，校时或手动改时间也不应改变重试间隔。
static void joining(struct wifi_recovery *state, int64_t now)
{
    state->phase = STATION_JOINING;
    state->deadline_us = now + 20 * SECOND;
}

void wifi_recovery_reset(struct wifi_recovery *state, bool configured, int64_t now)
{
    *state = (struct wifi_recovery){ .phase = STATION_UNCONFIGURED };
    if (configured) joining(state, now);
}

enum station_action wifi_recovery_step(struct wifi_recovery *state, int64_t now,
                                      bool associated, bool has_ip, bool disconnected)
{
    if (state->phase == STATION_UNCONFIGURED) return STATION_NONE;

    // 即使恰好到达重试时刻，也以当前真实的链路和地址为准，避免拆掉刚取得的租约。
    if (associated && has_ip) {
        *state = (struct wifi_recovery){ .phase = STATION_IP_READY };
    } else if (associated) {
        state->retry_level = 0;
        if (state->phase != STATION_WAIT_IP) {
            state->phase = STATION_WAIT_IP;
            // 只要还没拿到地址，重新关联就不能重置 DHCP 退避。最长每四分钟一次。
            state->deadline_us = now + (30LL << state->dhcp_level) * SECOND;
        } else if (now >= state->deadline_us) {
            if (state->dhcp_level < 3) ++state->dhcp_level;
            joining(state, now);
            return STATION_RESTART;
        }
    } else if (state->phase == STATION_RETRY_WAIT) {
        if (now >= state->deadline_us) {
            joining(state, now);
            return STATION_CONNECT;
        }
    } else if (state->phase != STATION_JOINING || disconnected) {
        // 接入点不可用、密码不正确或收到断线事件。重复事件不应推迟截止时间。
        static const unsigned delays[] = {2, 4, 8, 16, 32, 60};
        state->phase = STATION_RETRY_WAIT;
        state->deadline_us = now + delays[state->retry_level] * SECOND;
        if (state->retry_level + 1 < sizeof(delays) / sizeof(delays[0])) ++state->retry_level;
    } else if (now >= state->deadline_us) {
        // 驱动没有送达连接结果时也能脱离连接中状态。
        joining(state, now);
        return STATION_RESTART;
    }
    return STATION_NONE;
}

unsigned wifi_retry_seconds(const struct wifi_recovery *state, int64_t now)
{
    int64_t left = state->deadline_us - now;
    return left > 0 ? (unsigned)((left + SECOND - 1) / SECOND) : 0;
}
