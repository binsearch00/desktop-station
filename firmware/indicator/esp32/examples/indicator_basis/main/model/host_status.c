#include "host_status.h"

#include <string.h>

bool host_status_decode(const uint8_t payload[HOST_STATUS_PAYLOAD_SIZE], uint64_t now_ms,
                        uint64_t *last_timestamp, struct host_status *status)
{
    uint64_t timestamp = 0;
    for (int i = 4; i < 12; ++i) {
        timestamp = (timestamp << 8) | payload[i];
    }
    uint64_t skew = timestamp > now_ms ? timestamp - now_ms : now_ms - timestamp;
    if (memcmp(payload, "DSH1", 4) != 0 || timestamp <= *last_timestamp || skew > 25000 ||
        payload[12] > 100 || payload[13] > 100 || payload[14] > 100 ||
        payload[15] > HOST_CODEX_TOOL_ERROR) {
        return false;
    }

    *last_timestamp = timestamp;
    *status = (struct host_status){
        .configured = true,
        .online = true,
        .cpu = payload[12],
        .memory = payload[13],
        .disk = payload[14],
        .codex = payload[15],
    };
    return true;
}
