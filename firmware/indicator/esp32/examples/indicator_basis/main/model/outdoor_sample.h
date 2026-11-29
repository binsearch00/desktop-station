#ifndef STATION_OUTDOOR_SAMPLE_H
#define STATION_OUTDOOR_SAMPLE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct outdoor_sample {
    uint16_t sequence;
    int16_t temperature_centi_c;
    uint16_t humidity_centi_rh;
    int64_t received_us;
};

bool outdoor_sample_decode(const uint8_t *advertisement, size_t size, struct outdoor_sample *sample);
bool outdoor_sample_is_fresh(const struct outdoor_sample *sample, int64_t now_us);
void indicator_outdoor_ble_init(void);

#endif
