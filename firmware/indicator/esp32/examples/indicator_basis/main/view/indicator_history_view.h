#ifndef STATION_INDICATOR_HISTORY_VIEW_H
#define STATION_INDICATOR_HISTORY_VIEW_H

#include "indoor_sensor.h"
#include "lvgl.h"
#include "outdoor_sample.h"

void indicator_history_view_init(lv_obj_t *home, lv_obj_t *outdoor_card);
void indicator_history_view_record_indoor(const struct indoor_sample *sample);
void indicator_history_view_record_outdoor(const struct outdoor_sample *sample);

#endif
