#ifndef STATION_INDOOR_SENSOR_H
#define STATION_INDOOR_SENSOR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum sensor_data_type {
    SENSOR_DATA_CO2,
    SENSOR_DATA_TVOC,
    SENSOR_DATA_TEMP,
    SENSOR_DATA_HUMIDITY,
    SENSOR_DATA_COUNT,
};

struct indoor_sample {
    enum sensor_data_type type;
    float value;
    int64_t received_us;
};

struct indoor_stream {
    uint8_t encoded[6];
    size_t length;
    bool discarding;
};

enum indoor_reading_state {
    INDOOR_WAITING,
    INDOOR_WARMING,
    INDOOR_LIVE,
    INDOOR_STALE,
};

// Supply every UART byte in order, retaining the stream between reads.
bool indoor_stream_push(struct indoor_stream *stream, uint8_t byte, struct indoor_sample *sample);
enum indoor_reading_state indoor_sample_state(const struct indoor_sample *sample, int64_t now_us);

#endif
