#ifndef STATION_INDICATOR_WEATHER_VIEW_H
#define STATION_INDICATOR_WEATHER_VIEW_H

#include "weather_forecast.h"
#include "lvgl/lvgl.h"

void indicator_weather_view_init(lv_obj_t *card);
void indicator_weather_view_update(const struct weather_view_data *weather);

#endif
