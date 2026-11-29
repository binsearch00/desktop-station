#ifndef STATION_ENVIRONMENT_HISTORY_H
#define STATION_ENVIRONMENT_HISTORY_H

#include <stdint.h>

#define ENVIRONMENT_HISTORY_MINUTES 60
#define ENVIRONMENT_HISTORY_MISSING INT16_MIN

enum environment_history_series {
    HISTORY_INDOOR_TEMP,
    HISTORY_OUTDOOR_TEMP,
    HISTORY_INDOOR_HUMIDITY,
    HISTORY_OUTDOOR_HUMIDITY,
    HISTORY_SERIES_COUNT,
};

struct environment_history_slot {
    uint32_t minute;
    uint8_t valid;
    int16_t tenths[HISTORY_SERIES_COUNT];
};

struct environment_history {
    struct environment_history_slot slots[ENVIRONMENT_HISTORY_MINUTES];
};

// Timestamps are monotonic microseconds since boot. Each series keeps its own last sample per minute.
void environment_history_record(struct environment_history *history, enum environment_history_series series,
                                int64_t received_us, int16_t tenths);
// Output is oldest first, including the current minute at the end.
void environment_history_read(const struct environment_history *history, enum environment_history_series series,
                              int64_t now_us, int16_t values[ENVIRONMENT_HISTORY_MINUTES]);

#endif
