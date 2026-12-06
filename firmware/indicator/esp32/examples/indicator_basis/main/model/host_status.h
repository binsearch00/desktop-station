#ifndef STATION_HOST_STATUS_H
#define STATION_HOST_STATUS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define HOST_STATUS_PORT 44831
#define HOST_STATUS_PAYLOAD_SIZE 16
#define HOST_STATUS_QUOTA_PAYLOAD_SIZE 26
#define HOST_STATUS_MAC_SIZE 32

enum host_codex_state {
    HOST_CODEX_UNKNOWN,
    HOST_CODEX_IDLE,
    HOST_CODEX_RUNNING,
    HOST_CODEX_APPROVAL,
    HOST_CODEX_COMPLETED,
    HOST_CODEX_INTERRUPTED,
    HOST_CODEX_TOOL_ERROR,
    HOST_CODEX_RUNNING_QUIET,
};

struct host_quota_window {
    bool available;
    uint8_t remaining;
    uint32_t resets_at;
};

struct host_status {
    bool configured;
    bool online;
    uint8_t cpu;
    uint8_t memory;
    uint8_t disk;
    enum host_codex_state codex;
    struct host_quota_window five_hour;
    struct host_quota_window weekly;
};

bool host_status_decode(const uint8_t *payload, size_t size, uint64_t now_ms,
                        uint64_t *last_timestamp, struct host_status *status);
void indicator_host_link_init(void);

#endif
