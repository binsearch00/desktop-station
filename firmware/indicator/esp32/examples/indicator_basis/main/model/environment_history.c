#include "environment_history.h"

#define MICROSECONDS_PER_MINUTE 60000000LL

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

void environment_history_read(const struct environment_history *history, enum environment_history_series series,
                              int64_t now_us, int16_t values[ENVIRONMENT_HISTORY_MINUTES])
{
    int64_t first = now_us / MICROSECONDS_PER_MINUTE - (ENVIRONMENT_HISTORY_MINUTES - 1);
    for (int i = 0; i < ENVIRONMENT_HISTORY_MINUTES; ++i) {
        values[i] = ENVIRONMENT_HISTORY_MISSING;
        int64_t minute = first + i;
        if (minute < 0) {
            continue;
        }
        const struct environment_history_slot *slot = &history->slots[minute % ENVIRONMENT_HISTORY_MINUTES];
        if (slot->minute == minute && (slot->valid & (1U << series))) {
            values[i] = slot->tenths[series];
        }
    }
}
