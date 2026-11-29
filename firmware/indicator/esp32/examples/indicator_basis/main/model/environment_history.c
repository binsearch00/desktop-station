#include "environment_history.h"

#define SECONDS_PER_MINUTE 60
#define MICROSECONDS_PER_SECOND 1000000LL
#define MICROSECONDS_PER_MINUTE 60000000LL
#define SNAPSHOT_VERSION 1
#define MIN_VALID_EPOCH 1577836800LL // 2020-01-01, also used by the clock model

_Static_assert(sizeof(struct environment_history_snapshot) == 496, "NVS history format v1");

static int64_t current_minute_epoch(int64_t now_us, int64_t epoch)
{
    return epoch - (now_us / MICROSECONDS_PER_SECOND) % SECONDS_PER_MINUTE;
}

void environment_history_record(struct environment_history *history, enum environment_history_series series,
                                int64_t received_us, int16_t tenths)
{
    uint32_t minute = received_us / MICROSECONDS_PER_MINUTE;
    struct environment_history_slot *slot = &history->slots[minute % ENVIRONMENT_HISTORY_MINUTES];
    if (slot->minute != minute) {
        *slot = (struct environment_history_slot){.minute = minute};
    }
    slot->tenths[series] = tenths;
    slot->valid |= 1U << series;
}

bool environment_history_snapshot_valid(const struct environment_history_snapshot *snapshot)
{
    return snapshot->version == SNAPSHOT_VERSION && snapshot->reserved == 0 &&
           snapshot->end_epoch >= MIN_VALID_EPOCH;
}

void environment_history_read(const struct environment_history *history,
                              const struct environment_history_snapshot *saved,
                              enum environment_history_series series, int64_t now_us, int64_t epoch,
                              int16_t values[ENVIRONMENT_HISTORY_MINUTES])
{
    int64_t first = now_us / MICROSECONDS_PER_MINUTE - (ENVIRONMENT_HISTORY_MINUTES - 1);
    int64_t offset = ENVIRONMENT_HISTORY_MINUTES;
    if (epoch >= MIN_VALID_EPOCH && environment_history_snapshot_valid(saved)) {
        int64_t elapsed = current_minute_epoch(now_us, epoch) - saved->end_epoch;
        if (elapsed >= 0) {
            // The minute boundaries are relative to each boot and can be out of phase.
            offset = (elapsed + SECONDS_PER_MINUTE / 2) / SECONDS_PER_MINUTE;
        }
    }
    for (int i = 0; i < ENVIRONMENT_HISTORY_MINUTES; ++i) {
        values[i] = ENVIRONMENT_HISTORY_MISSING;
        int64_t minute = first + i;
        if (minute >= 0) {
            const struct environment_history_slot *slot = &history->slots[minute % ENVIRONMENT_HISTORY_MINUTES];
            if (slot->minute == minute && (slot->valid & (1U << series))) {
                values[i] = slot->tenths[series];
                continue;
            }
        }
        if (offset < ENVIRONMENT_HISTORY_MINUTES - i) {
            values[i] = saved->tenths[series][i + offset];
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
    if (end < MIN_VALID_EPOCH || (environment_history_snapshot_valid(saved) && end < saved->end_epoch)) {
        return false;
    }
    snapshot->end_epoch = end;
    snapshot->version = SNAPSHOT_VERSION;
    snapshot->reserved = 0;
    bool have_data = false;
    for (int s = 0; s < HISTORY_SERIES_COUNT; ++s) {
        environment_history_read(history, saved, s, now_us, epoch, snapshot->tenths[s]);
        for (int i = 0; i < ENVIRONMENT_HISTORY_MINUTES; ++i) {
            have_data |= snapshot->tenths[s][i] != ENVIRONMENT_HISTORY_MISSING;
        }
    }
    return have_data;
}
