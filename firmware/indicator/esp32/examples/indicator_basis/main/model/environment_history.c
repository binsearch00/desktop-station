#include "environment_history.h"

// 最近一小时数据用 60 个槽循环保存。每项指标每分钟保留该分钟最后一次有效读数。
#define SECONDS_PER_MINUTE 60
#define MICROSECONDS_PER_SECOND 1000000LL
#define MICROSECONDS_PER_MINUTE 60000000LL
#define SNAPSHOT_VERSION 2
#define SNAPSHOT_V1_BYTES 496
#define MIN_VALID_EPOCH 1577836800LL // 2020-01-01, also used by the clock model

_Static_assert(offsetof(struct environment_history_snapshot, values[HISTORY_CO2]) == SNAPSHOT_V1_BYTES,
               "NVS history v1 must be a prefix of v2");
_Static_assert(sizeof(struct environment_history_snapshot) == 736, "NVS history format v2");

// 采样按开机时间分分钟，避免校时跳变导致漏槽。写入或对齐快照时，再把分钟边界换成绝对时间。
static int64_t current_minute_epoch(int64_t now_us, int64_t epoch)
{
    return epoch - (now_us / MICROSECONDS_PER_SECOND) % SECONDS_PER_MINUTE;
}

void environment_history_record(struct environment_history *history, enum environment_history_series series,
                                int64_t received_us, int16_t value)
{
    uint32_t minute = received_us / MICROSECONDS_PER_MINUTE;
    struct environment_history_slot *slot = &history->slots[minute % ENVIRONMENT_HISTORY_MINUTES];
    if (slot->minute != minute) {
        *slot = (struct environment_history_slot){.minute = minute};
    }
    slot->values[series] = value;
    slot->valid |= 1U << series;
}

static bool snapshot_valid(const struct environment_history_snapshot *snapshot)
{
    return snapshot->version == SNAPSHOT_VERSION && snapshot->reserved == 0 &&
           snapshot->end_epoch >= MIN_VALID_EPOCH;
}

bool environment_history_decode_snapshot(struct environment_history_snapshot *snapshot, size_t length)
{
    if (length == sizeof(*snapshot)) {
        return snapshot_valid(snapshot);
    }
    if (length != SNAPSHOT_V1_BYTES || snapshot->version != 1 || snapshot->reserved != 0 ||
        snapshot->end_epoch < MIN_VALID_EPOCH) {
        return false;
    }
    // V1 已存的温湿度位于 V2 的开头。V2 增加的 CO₂ 和 VOC 先补成缺测。
    for (int s = HISTORY_CO2; s < HISTORY_SERIES_COUNT; ++s) {
        for (int i = 0; i < ENVIRONMENT_HISTORY_MINUTES; ++i) {
            snapshot->values[s][i] = ENVIRONMENT_HISTORY_MISSING;
        }
    }
    snapshot->version = SNAPSHOT_VERSION;
    return true;
}

void environment_history_read(const struct environment_history *history,
                              const struct environment_history_snapshot *saved,
                              enum environment_history_series series, int64_t now_us, int64_t epoch,
                              int16_t values[ENVIRONMENT_HISTORY_MINUTES])
{
    int64_t first = now_us / MICROSECONDS_PER_MINUTE - (ENVIRONMENT_HISTORY_MINUTES - 1);
    int64_t offset = ENVIRONMENT_HISTORY_MINUTES;
    if (epoch >= MIN_VALID_EPOCH && snapshot_valid(saved)) {
        int64_t elapsed = current_minute_epoch(now_us, epoch) - saved->end_epoch;
        if (elapsed >= 0) {
            // The minute boundaries are relative to each boot and can be out of phase.
            offset = (elapsed + SECONDS_PER_MINUTE / 2) / SECONDS_PER_MINUTE;
        }
    }
    // 先用本次开机的读数，再用对齐后的快照填补空位。两边都没数据就保留缺测标记。
    for (int i = 0; i < ENVIRONMENT_HISTORY_MINUTES; ++i) {
        values[i] = ENVIRONMENT_HISTORY_MISSING;
        int64_t minute = first + i;
        if (minute >= 0) {
            const struct environment_history_slot *slot = &history->slots[minute % ENVIRONMENT_HISTORY_MINUTES];
            if (slot->minute == minute && (slot->valid & (1U << series))) {
                values[i] = slot->values[series];
                continue;
            }
        }
        if (offset < ENVIRONMENT_HISTORY_MINUTES - i) {
            values[i] = saved->values[series][i + offset];
        }
    }
}

bool environment_history_make_snapshot(const struct environment_history *history,
                                       const struct environment_history_snapshot *saved,
                                       int64_t now_us, int64_t epoch,
                                       struct environment_history_snapshot *snapshot)
{
    int64_t end = current_minute_epoch(now_us, epoch);
    // A backward clock step should not overwrite a checkpoint dated later than this one.
    if (end < MIN_VALID_EPOCH || (snapshot_valid(saved) && end < saved->end_epoch)) {
        return false;
    }
    snapshot->end_epoch = end;
    snapshot->version = SNAPSHOT_VERSION;
    snapshot->reserved = 0;
    bool have_data = false;
    for (int s = 0; s < HISTORY_SERIES_COUNT; ++s) {
        environment_history_read(history, saved, s, now_us, epoch, snapshot->values[s]);
        for (int i = 0; i < ENVIRONMENT_HISTORY_MINUTES; ++i) {
            have_data |= snapshot->values[s][i] != ENVIRONMENT_HISTORY_MISSING;
        }
    }
    return have_data;
}
