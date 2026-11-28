#ifndef STATION_INDICATOR_INDOOR_VIEW_H
#define STATION_INDICATOR_INDOOR_VIEW_H

#include "indoor_sensor.h"
#include "lvgl/lvgl.h"

void indicator_indoor_view_init(lv_obj_t *card);
void indicator_indoor_view_update(const struct indoor_sample *sample);

#endif
