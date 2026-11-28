#ifndef STATION_HOST_STATUS_H
#define STATION_HOST_STATUS_H

#include <stdbool.h>
#include <stdint.h>

#define HOST_STATUS_PORT 44831
#define HOST_STATUS_PAYLOAD_SIZE 16
#define HOST_STATUS_MAC_SIZE 32

enum host_codex_state {
    HOST_CODEX_UNKNOWN,
    HOST_CODEX_IDLE,
    HOST_CODEX_RUNNING,
    HOST_CODEX_APPROVAL,
    HOST_CODEX_COMPLETED,
    HOST_CODEX_INTERRUPTED,
    HOST_CODEX_TOOL_ERROR,
};

struct host_status {
    bool configured;
    bool online;
    uint8_t cpu;
    uint8_t memory;
    uint8_t disk;
    enum host_codex_state codex;
};

bool host_status_decode(const uint8_t payload[HOST_STATUS_PAYLOAD_SIZE], uint64_t now_ms,
                        uint64_t *last_timestamp, struct host_status *status);
void indicator_host_link_init(void);

#endif
