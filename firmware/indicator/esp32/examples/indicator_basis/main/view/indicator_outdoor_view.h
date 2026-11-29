#ifndef STATION_INDICATOR_OUTDOOR_VIEW_H
#define STATION_INDICATOR_OUTDOOR_VIEW_H

#include "outdoor_sample.h"
#include "lvgl/lvgl.h"

void indicator_outdoor_view_init(lv_obj_t *card);
void indicator_outdoor_view_update(const struct outdoor_sample *sample);

#endif
