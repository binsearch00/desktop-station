#pragma once
#include <stdbool.h>
#include <stdint.h>

// 关联接入点只代表无线链路可用。局域网通信还需要非零 IPv4 地址。
enum station_phase {
    STATION_UNCONFIGURED,
    STATION_JOINING,
    STATION_WAIT_IP,
    STATION_IP_READY,
    STATION_RETRY_WAIT,
};

struct wifi_recovery {
    enum station_phase phase;
    int64_t deadline_us;
    unsigned retry_level;
    unsigned dhcp_level;
};

enum station_action { STATION_NONE, STATION_CONNECT, STATION_RESTART };

void wifi_recovery_reset(struct wifi_recovery *state, bool configured, int64_t now_us);
enum station_action wifi_recovery_step(struct wifi_recovery *state, int64_t now_us,
                                      bool associated, bool has_ip, bool disconnected);
unsigned wifi_retry_seconds(const struct wifi_recovery *state, int64_t now_us);
