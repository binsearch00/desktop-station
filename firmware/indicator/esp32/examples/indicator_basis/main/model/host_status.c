#include "host_status.h"

#include <string.h>

// 每个额度窗口用 1 字节剩余百分比和 4 字节重置时间表示。255 加零时间代表没有数据。
static bool decode_window(const uint8_t *bytes, struct host_quota_window *window)
{
    uint32_t resets_at = 0;
    for (size_t i = 1; i < 5; ++i) {
        resets_at = (resets_at << 8) | bytes[i];
    }
    if (bytes[0] == UINT8_MAX) {
        return resets_at == 0;
    }
    if (bytes[0] > 100) {
        return false;
    }
    *window = (struct host_quota_window){
        .available = true,
        .remaining = bytes[0],
        .resets_at = resets_at,
    };
    return true;
}

// DSH1 带主机指标和 Codex 状态，DSH2 再带两个额度窗口。这一层只解码，HMAC 已由外层核对。
bool host_status_decode(const uint8_t *payload, size_t size, uint64_t now_ms,
                        uint64_t *last_timestamp, struct host_status *status)
{
    bool has_quota = size == HOST_STATUS_QUOTA_PAYLOAD_SIZE;
    if ((!has_quota && size != HOST_STATUS_PAYLOAD_SIZE) ||
        memcmp(payload, has_quota ? "DSH2" : "DSH1", 4) != 0) {
        return false;
    }

    uint64_t timestamp = 0;
    for (int i = 4; i < 12; ++i) {
        timestamp = (timestamp << 8) | payload[i];
    }
    uint64_t skew = timestamp > now_ms ? timestamp - now_ms : now_ms - timestamp;
    if (timestamp <= *last_timestamp || skew > 25000 ||
        payload[12] > 100 || payload[13] > 100 || payload[14] > 100 ||
        payload[15] > HOST_CODEX_RUNNING_QUIET) {
        return false;
    }

    struct host_status decoded = {
        .configured = true,
        .online = true,
        .cpu = payload[12],
        .memory = payload[13],
        .disk = payload[14],
        .codex = payload[15],
    };
    if (has_quota && (!decode_window(payload + 16, &decoded.five_hour) ||
                      !decode_window(payload + 21, &decoded.weekly))) {
        return false;
    }
    *last_timestamp = timestamp;
    *status = decoded;
    return true;
}
