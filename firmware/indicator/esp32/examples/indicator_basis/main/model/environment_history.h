#ifndef STATION_ENVIRONMENT_HISTORY_H
#define STATION_ENVIRONMENT_HISTORY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ENVIRONMENT_HISTORY_MINUTES 60
#define ENVIRONMENT_HISTORY_MISSING INT16_MIN
#define HISTORY_CO2_PPM_PER_COUNT 10

enum environment_history_series {
    HISTORY_INDOOR_TEMP,
    HISTORY_OUTDOOR_TEMP,
    HISTORY_INDOOR_HUMIDITY,
    HISTORY_OUTDOOR_HUMIDITY,
    HISTORY_CO2,
    HISTORY_VOC,
    HISTORY_SERIES_COUNT,
};

struct environment_history_slot {
    uint32_t minute;
    uint8_t valid;
    int16_t values[HISTORY_SERIES_COUNT];
};

struct environment_history {
    struct environment_history_slot slots[ENVIRONMENT_HISTORY_MINUTES];
};

struct environment_history_snapshot {
    int64_t end_epoch;
    uint32_t version;
    uint32_t reserved;
    int16_t values[HISTORY_SERIES_COUNT][ENVIRONMENT_HISTORY_MINUTES];
};

// Timestamps are monotonic microseconds since boot. Each series keeps its own last sample per minute.
void environment_history_record(struct environment_history *history, enum environment_history_series series,
                                int64_t received_us, int16_t value);
bool environment_history_decode_snapshot(struct environment_history_snapshot *snapshot, size_t length);
// Output is oldest first. A valid wall clock lets saved history fill minutes before this boot.
void environment_history_read(const struct environment_history *history,
                              const struct environment_history_snapshot *saved,
                              enum environment_history_series series, int64_t now_us, int64_t epoch,
                              int16_t values[ENVIRONMENT_HISTORY_MINUTES]);
bool environment_history_make_snapshot(const struct environment_history *history,
                                       const struct environment_history_snapshot *saved,
                                       int64_t now_us, int64_t epoch,
                                       struct environment_history_snapshot *snapshot);

#endif
