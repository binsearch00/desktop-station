#ifndef STATION_INDICATOR_HISTORY_H
#define STATION_INDICATOR_HISTORY_H

#include "environment_history.h"
#include "indoor_sensor.h"
#include "outdoor_sample.h"

void indicator_history_restore(void);
void indicator_history_checkpoint(void);
void indicator_history_record_indoor(const struct indoor_sample *sample);
void indicator_history_record_outdoor(const struct outdoor_sample *sample);
void indicator_history_read(enum environment_history_series series, int64_t now_us, int64_t epoch,
                            int16_t values[ENVIRONMENT_HISTORY_MINUTES]);

#endif
